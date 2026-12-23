"""Check outfit swap pairs offline: build each pair (re6_outfit_swap.build), pose head and neck, cast rays around the
neck and compare with the donor costume worn by its own character.

uv run -q --with numpy,pillow python tools/re6_swap_check.py <game DX9 folder> [--host build/outfit_host] [--sheets DIR]
    [--regress] [receiver donor ...]

MOD=1 in the environment: the donor in the folder is a costume mod for other characters, as with Wears= (outfit.h fromMod).
--host: each build is the ASI's own (tools/outfit_host.cpp), fitted to the receiver and compared with the donor's costume
fitted the same, the receiver's head included: its skin tucked under the
donor's body (outfit::plan_tuck_head), so a donor whose body carries a neck (Helena's) can pass.

Rays run outward from the neck axis in 32 directions at heights 128..151 (four poses: rest, head turned right and down,
turned left and down, raised). A ray is
- a hole when it leaves the neck (y >= 139) without hitting anything within 12 units,
- a clip when it first hits clothing and then skin within 3 units (a collar inside the neck, or skin through the dress).
A pair passes with at most RAY_LIMIT rays that are bad where the donor's own costume is not, and at most SKIN_THROUGH
pixels of skin where the donor's own body shows clothing (torso renders, rest and turned poses). Each pair is tried without
a neck graft, then with the receiver's neck grafted from y 136, 139.5 and 140.5; the first passing build is reported.
With --host, a pair also passes only with at most SEE_LIMIT pixels of skin or clothing seen from its inner side (a hole in
the neck, a gap between head and body) more than the donor's own costume shows: head and body in the four poses and a
deep nod, seen level from the front, both sides and the back, and from above front, back and straight down. --sheets
writes those views as one PNG per build (inner sides red). --regress checks the pairs in REGRESSION; the exit code is 1
when any pair fails.
Only skinned formats 0x14d40020 / 0x64593023 are posed; other drawn formats count in the rest pose only.
"""
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np

from re6_model import MOD_TYPE, MRL_TYPE, mod_material_hashes, mrl_materials
from re6_neck_graft import SKIN_MAPS
from re6_outfit_swap import body_path, build, head_material, read_arc, real_mrl, unpack

HOST = None  # --host: tools/outfit_host.cpp binary
SHEETS = None  # --sheets DIR: a see-through sheet per build (PNG)
# --regress: pairs that went wrong in game once (neck holes, a chest slit, a cut-scene head's skin over the collar).
# Run with --host on the pairs a change to outfits, heads or necks touches (name them); on all of them only before a release.
REGRESSION = (('uPl01HelenaUsa', 'uPl05SherryMonitor'), ('uPl01HelenaUsa', 'uPl05SherryOmake00'),
              ('uPl01HelenaUsa', 'uPl06AdaOmake00'), ('uPl01HelenaAsia', 'uPl06AdaOmake01'),
              ('uPl01HelenaOmake00', 'uPl05SherryOmake00'),
              ('uPl06AdaA', 'uPl05SherryMonitor'), ('uPl05SherryOmake00', 'uPl06AdaOmake00'))
SKIN_FORMATS = (0x14d40020, 0x64593023)
HIDDEN = 0xe6c8
CUTS = (None, 136.0, 139.5, 140.5)
HEIGHTS = np.arange(128, 152)
SECTORS = 32
# Candidate costumes. EX3 (Omake02) draws with mesh kind 0xffff and format 0xd877801b: not handled yet. Ada B's
# model has no clothes materials and no chain file.
CANDIDATES = {(1, 'Helena'): ('Usa', 'Asia', 'Omake00', 'Omake01'),
              (5, 'Sherry'): ('Europe', 'Monitor', 'Asia', 'Snow', 'Omake00', 'Omake01'),
              (6, 'Ada'): ('A', 'Carla', 'Omake00', 'Omake01')}  # Helena Debola: her body holds a monster's head


def rot(axis, deg):
    c, s = np.cos(np.radians(deg)), np.sin(np.radians(deg))
    x, y, z = axis
    return np.array([[c + x * x * (1 - c), x * y * (1 - c) - z * s, x * z * (1 - c) + y * s],
                     [y * x * (1 - c) + z * s, c + y * y * (1 - c), y * z * (1 - c) - x * s],
                     [z * x * (1 - c) - y * s, z * y * (1 - c) + x * s, c + z * z * (1 - c)]])


X, Y = (1, 0, 0), (0, 1, 0)
POSES = {'rest': {}, 'right': {3: rot(Y, 25) @ rot(X, 12), 4: rot(Y, 35) @ rot(X, 18)},
         'left': {3: rot(Y, -25) @ rot(X, 12), 4: rot(Y, -35) @ rot(X, 18)},
         'up': {3: rot(Y, 20) @ rot(X, -10), 4: rot(Y, 30) @ rot(X, -18)}}
DOWN = {3: rot(X, 25), 4: rot(X, 30)}  # a deep nod (aiming down, cutscenes): see-through only, the ray limits predate it


def skeleton(d):
    nb, at = struct.unpack_from('<H', d, 6)[0], struct.unpack_from('<I', d, 0x24)[0]
    rows = [(d[at + i * 24], d[at + i * 24 + 1], np.array(struct.unpack_from('<3f', d, at + i * 24 + 12))) for i in range(nb)]
    world, parent = {}, {}
    for bid, par, off in rows:
        parent[bid] = rows[par][0] if par != 255 else None
        world[bid] = off + (world[parent[bid]] if parent[bid] is not None else 0)
    return [r[0] for r in rows], world, parent


def transforms(ids, world, parent, pose):
    out = {}

    def get(b):
        if b not in out:
            m = get(parent[b]) if parent[b] is not None else np.eye(4)
            local = np.eye(4)
            if b in pose:
                local[:3, :3] = pose[b]
                local[:3, 3] = world[b] - pose[b] @ world[b]
            out[b] = m @ local
        return out[b]
    for b in ids:
        get(b)
    return out


def kinds(d, mrl, is_head):
    """Material index -> 'skin', 'cloth', or 'other' (head hair, eyes, props)."""
    names = mrl_materials(mrl)
    out = {}
    for i, h in enumerate(mod_material_hashes(d)):
        bm = next((t.lower().split('\\')[-1] for t in names.get(h, []) if t.lower().endswith('_bm') and 'blood' not in t.lower()), '')
        if is_head:
            out[i] = 'skin' if 'face' in bm else 'other'
        else:
            out[i] = 'skin' if any(w in bm for w in (*SKIN_MAPS, '_body_bm')) else 'cloth'  # as outfit.h tuck_cover: Sherry Monitor's
    return out


def triangles(d, mrl, is_head, pose, top=156):
    """Posed triangles near the neck (below `top`): (array M x 3 x 3, kinds list)."""
    ids, world, parent = skeleton(d)
    mats = transforms(ids, world, parent, pose)
    kind = kinds(d, mrl, is_head)
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    mesh_at, vb, ib, nb = h[14], h[15], h[16], h[2]
    lo = np.array(struct.unpack_from('<3f', d, 0x50))
    scale = struct.unpack_from('<f', d, h[11] + 88 * nb)[0] / 32767.0
    tris, tk = [], []
    for i in range(h[3]):
        o = mesh_at + i * 48
        if struct.unpack_from('<H', d, o)[0] == HIDDEN:
            continue
        word = struct.unpack_from('<I', d, o + 4)[0]
        stride = d[o + 10]
        _b, off, fmt, first, n = struct.unpack_from('<IIIII', d, o + 12)
        if not (word >> 24) & 1 or (fmt not in SKIN_FORMATS and pose):
            continue
        idx = np.array(struct.unpack_from('<%dH' % n, d, ib + first * 2), np.int64)[:n // 3 * 3]
        keys = np.unique(idx)
        pos = np.empty((len(keys), 3))
        for j, k in enumerate(keys):
            at = vb + off + k * stride
            q = struct.unpack_from('<3hH', d, at)  # signed steps (outfit_model.h position)
            p = np.append(lo + np.array(q[:3]) * scale, 1.0)
            if fmt in SKIN_FORMATS:
                w = [q[3] / 32767.0, *struct.unpack_from('<ee', d, at + 24)]
                w.append(max(0.0, 1 - sum(w)))
                v = np.zeros(4)
                for b, ww in zip(d[at + 16:at + 20], w):
                    if ww > 0 and b < len(ids):
                        v += ww * (mats[ids[b]] @ p)
                pos[j] = v[:3]
            else:
                pos[j] = p[:3]
        t = pos[np.searchsorted(keys, idx).reshape(-1, 3)]
        near = (np.abs(t[:, :, 0]).max(1) < 16) & (t[:, :, 1].min(1) < top) & (t[:, :, 1].max(1) > 124)
        tris.append(t[near])
        tk += [kind.get((word >> 12) & 0xfff, 'other')] * int(near.sum())
    return np.concatenate(tris) if tris else np.zeros((0, 3, 3)), np.array(tk)


def cast(tris, tk, pose):
    """Per ray (height, sector): 'hole', 'clip' or ''. Above y 145 the rays start on the neck axis turned with bone 3."""
    v0, e1, e2 = tris[:, 0], tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]
    out = {}
    for y in HEIGHTS:
        center = np.array([0.0, float(y), -1.0])
        if pose and y >= 145:
            r3 = POSES_AXIS[pose_key(pose)]
            center = r3[:3, :3] @ (center - BONE3) + BONE3
        for s in range(SECTORS):
            a = (s + 0.5) / SECTORS * 2 * np.pi - np.pi
            direction = np.array([np.sin(a), 0.0, np.cos(a)])
            p = np.cross(direction, e2)
            det = np.einsum('ij,ij->i', e1, p)
            ok = np.abs(det) > 1e-9
            inv = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
            tv = center - v0
            u = np.einsum('ij,ij->i', tv, p) * inv
            qv = np.cross(tv, e1)
            v = (qv @ direction) * inv
            t = np.einsum('ij,ij->i', e2, qv) * inv
            hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t > 0) & (t < 12)
            if not hit.any():
                out[(y, s)] = 'hole' if y >= 139 else ''
                continue
            order = np.argsort(t[hit])
            ts, ks = t[hit][order], tk[hit][order]
            bad = ''
            if ks[0] == 'cloth':
                skin_after = ts[(ks == 'skin')]
                if len(skin_after) and skin_after.min() - ts[0] < 3:
                    bad = 'clip'
            out[(y, s)] = bad
    return out


BONE3 = np.array([0.0, 145.0, -3.0])
POSES_AXIS = {name: transforms([0, 1, 2, 3, 4], {0: np.zeros(3), 1: np.array([0, 105.0, 0]), 2: np.array([0, 123.0, 0]),
                                                  3: BONE3, 4: np.array([0, 152.0, -0.5])},
                               {0: None, 1: 0, 2: 1, 3: 2, 4: 3}, pose)[3] for name, pose in POSES.items()}


def pose_key(pose):
    return next(k for k, v in POSES.items() if v is pose)


def model_of(entries, dx9, path=None):
    """(MOD, MRL) of an archive's model; a stub MRL (texture sets) is replaced by its first set variant."""
    mod = next(e for e in entries if e['type'] == MOD_TYPE and '\\model\\pl' in e['path'] and (path is None or e['path'] == path))
    mrl = next(e for e in entries if e['type'] == MRL_TYPE and e['path'] == mod['path'])
    if not real_mrl(mrl):
        mrl = head_material(dx9, [mod, mrl])  # the same search: plNNNN_n in uPlTexNNN0_n
    return unpack(mod), unpack(mrl)


def bad_rays(body_entries, head_entries, dx9):
    body = model_of(body_entries, dx9, body_path(body_entries))
    head = model_of(head_entries, dx9)
    out = {}
    for name, pose in POSES.items():
        tb, kb = triangles(*body, False, pose)
        th, kh = triangles(*head, True, pose)
        for key, v in cast(np.concatenate([tb, th]), np.concatenate([kb, kh]), pose).items():
            if v:
                out[(name,) + key] = v
    return out


SKIN_THROUGH = 40   # pixels (0.25 unit each) of skin where the donor's own costume shows clothing: Helena EX1 from 136
                    # shows ~hundreds, from 140.5 none (checked against in-game results 2026-11-28)
SEE_LIMIT = 200     # extra inner-side pixels (3 x 3 blocks) over 35 views: pairs fine in game 0..60; Helena EX1 under
                    # Sherry EX1 without a graft (a gap round the neck) 537, Helena's neck with a 4 x 9 hole in front 1316
RAY_LIMIT = 40      # extra bad rays: pairs fine in game had 16 and 26, pairs with a visible gap 78 and 193


def raster(tris, tk, yaw, pitch=0.0, box=(-16.0, 16.0, 110.0, 141.0), scale=4.0, bias=0.0):
    """Orthographic image turned by `yaw` and tilted by `pitch` (negative: seen from above) about (0, 140, 0):
    (kinds 0 empty, 1 skin, 2 cloth, 3 other; facing +1 outer side, -1 inner side seen; depth, -inf empty)."""
    x0, x1, y0, y1 = box
    w, h = int((x1 - x0) * scale), int((y1 - y0) * scale)
    img = np.zeros((h, w), np.uint8)
    facing = np.zeros((h, w), np.int8)
    zb = np.full((h, w), -np.inf)
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw))
    cp, sp = np.cos(np.radians(pitch)), np.sin(np.radians(pitch))
    turn = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]]) @ np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]])
    center = np.array([0.0, 140.0, 0.0])
    code = {'skin': 1, 'cloth': 2}
    for t, k in zip(tris, tk):
        p = (t - center) @ turn + center
        x, y, z = (p[:, 0] - x0) * scale, (y1 - p[:, 1]) * scale, p[:, 2]
        xa, xb = max(int(x.min()), 0), min(int(x.max()) + 2, w)
        ya, yb = max(int(y.min()), 0), min(int(y.max()) + 2, h)
        if xa >= xb or ya >= yb:
            continue
        area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if abs(area) < 1e-9:
            continue
        gx, gy = np.meshgrid(np.arange(xa, xb) + 0.5, np.arange(ya, yb) + 0.5)
        b1 = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
        b2 = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
        b0 = 1 - b1 - b2
        # an inner side wins only when it is really in front: two-sided clothing doubles each surface back to back
        zz = b0 * z[0] + b1 * z[1] + b2 * z[2] - (bias if area > 0 else 0)
        win = (b0 >= 0) & (b1 >= 0) & (b2 >= 0) & (zz > zb[ya:yb, xa:xb])
        zb[ya:yb, xa:xb][win] = zz[win]
        img[ya:yb, xa:xb][win] = code.get(k, 3)
        facing[ya:yb, xa:xb][win] = 1 if area < 0 else -1  # RE6 winds outer sides this way (checked on own costumes)
    return img, facing, zb


def kind_image(tris, tk, yaw, box=(-16.0, 16.0, 110.0, 141.0), scale=4.0):
    """Front-ish orthographic image of the torso below the neck: 0 empty, 1 skin, 2 cloth, 3 other."""
    return raster(tris, tk, yaw, 0.0, box, scale)[0]


# See-through: pixels where the inner side of a surface shows (a hole in the neck, a gap between head and body), head
# and body together, in five poses and seven views from level to straight down. Compared with the donor's own costume.
SEE_POSES = dict(POSES, down=DOWN)
SEE_VIEWS = ((0, 0), (40, 0), (-40, 0), (180, 0), (0, -50), (180, -50), (0, -85))
SEE_BOX = (-16.0, 16.0, 118.0, 158.0)


def see_images(body, head, keep=None):
    """{(pose, yaw, pitch): (kinds, facing)}. `keep` filters the head's triangles (tests)."""
    out = {}
    for name, pose in SEE_POSES.items():
        tb, kb = triangles(*body, False, pose, 175)
        th, kh = triangles(*head, True, pose, 175)
        if keep is not None:
            th, kh = th[keep(th)], kh[keep(th)]
        tris, tk = np.concatenate([tb, th]), np.concatenate([kb, kh])
        for yaw, pitch in SEE_VIEWS:
            out[(name, yaw, pitch)] = raster(tris, tk, yaw, pitch, SEE_BOX, bias=0.15)[:2]
    return out


SEE_COUNT = (-11.0, 11.0, 128.0)  # counted inside |x| < 11 above y 128: the arms and the torso are cut open outside it


def see_holes(img, facing):
    """Pixels of skin or clothing seen from the inner side (hair and props are two-sided: not counted). Counting only
    those with nothing near behind them (the game draws outer sides only) misses Helena EX1's gap under Sherry EX1
    without a graft (537 -> 58), which shows in game."""
    return (facing < 0) & ((img == 1) | (img == 2))


def see_through(images):
    """{view: hole pixels (see_holes)}."""
    x0, _x1, _y0, y1 = SEE_BOX
    cols = slice(int((SEE_COUNT[0] - x0) * 4), int((SEE_COUNT[1] - x0) * 4))
    rows = slice(0, int((y1 - SEE_COUNT[2]) * 4))
    out = {}
    for k, v in images.items():
        inner = see_holes(*v)
        core = inner[1:-1, 1:-1].copy()  # a hole, not a collar's edge peeping round a thinner neck: 3 x 3 blocks only
        for dy in (0, 1, 2):
            for dx in (0, 1, 2):
                core &= inner[dy:dy + core.shape[0], dx:dx + core.shape[1]]
        out[k] = int(np.pad(core, 1)[rows, cols].sum())
    return out


def see_sheet(images, path):
    """PNG: a row per pose, a column per view; skin tan, clothing blue, other gray, inner sides red."""
    from PIL import Image
    colors = np.array([(0, 0, 0), (225, 180, 150), (70, 110, 200), (150, 150, 150)], np.uint8)
    rows = []
    for name in SEE_POSES:
        row = []
        for view in SEE_VIEWS:
            img, f = images[(name,) + view]
            rgb = colors[img]
            rgb[see_holes(img, f)] = (230, 30, 30)
            row.append(np.pad(rgb, ((2, 2), (2, 2), (0, 0)), constant_values=40))
        rows.append(np.concatenate(row, 1))
    Image.fromarray(np.concatenate(rows, 0)).save(path)


def skin_through(body, donor_body):
    """Pixels where the body shows skin and the donor's own body shows clothing (rest and turned poses, 3 views)."""
    count = 0
    for pose in (POSES['rest'], POSES['right']):
        a, b = triangles(*body, False, pose), triangles(*donor_body, False, pose)
        for yaw in (-35, 0, 35):
            count += int(((kind_image(*a, yaw) == 1) & (kind_image(*b, yaw) == 2)).sum())
    return count


def arc_name(character, name, costume, part=''):
    return 'uPl%02d%s%s%s' % (character, part, name, costume)


FITTED = {}


def fitted_donor(dx9, recv, donor):
    """(bad rays, body, see-through counts) of the donor's costume as --host fits it to the receiver, under the donor's own
    head: what a pair is compared with (its own body unfitted counted the sleeves and edges the fit had only moved)."""
    key = recv[0], donor
    if key not in FITTED:
        with tempfile.TemporaryDirectory() as out:
            subprocess.run([HOST, dx9, arc_name(*recv) + '.arc', arc_name(*donor) + '.arc', '-', out], capture_output=True, check=True)
            entries = read_arc(os.path.join(out, arc_name(*recv) + '.arc'))
        head = read_arc('%s/%s.arc' % (dx9, arc_name(donor[0], donor[1], donor[2], 'Head')))
        body = model_of(entries, dx9, body_path(entries))
        FITTED[key] = bad_rays(entries, head, dx9), body, see_through(see_images(body, model_of(head, dx9)))
    return FITTED[key]


def check_pair(dx9, recv, donor, baseline, donor_body, donor_see=None):
    """(verdict, neck cut or None, passed). `donor_see`: the donor's own see-through counts (host builds only)."""
    head = read_arc('%s/%s.arc' % (dx9, arc_name(recv[0], recv[1], recv[2], 'Head')))
    last = ''
    for cut in CUTS:
        if HOST:
            with tempfile.TemporaryDirectory() as out:
                r = subprocess.run([HOST, dx9, arc_name(*recv) + '.arc', arc_name(*donor) + '.arc', '-' if cut is None else str(cut), out],
                                   capture_output=True, text=True)
                if r.returncode:
                    last = (last + '; ' if last else '') + 'cut %s: %s' % (cut, (r.stderr or r.stdout).strip())
                    continue
                entries = read_arc(os.path.join(out, arc_name(*recv) + '.arc'))
                head = read_arc(os.path.join(out, arc_name(recv[0], recv[1], recv[2], 'Head') + '.arc'))
                problems = []
        else:
            try:
                archives, problems, _note = build(dx9, arc_name(*recv), arc_name(*donor), cut)
            except ValueError as e:  # no neck to graft, a vertex leaving the box: the next option
                last = 'cut %s: %s' % (cut, e)
                continue
            entries = archives[arc_name(*recv)]
        if problems:
            return 'build problems: %s' % problems[:2], None, False
        bad = bad_rays(entries, head, dx9)
        extra = sum(baseline.get(k) != v for k, v in bad.items())
        through = skin_through(model_of(entries, dx9, body_path(entries)), donor_body)
        how = 'no graft' if cut is None else 'graft from %.1f' % cut
        last = (last + '; ' if last else '') + '%s: %d extra rays, %d skin-through px' % (how, extra, through)
        seen = 0
        if donor_see is not None:
            images = see_images(model_of(entries, dx9, body_path(entries)), model_of(head, dx9))
            counts = see_through(images)
            seen = sum(max(0, n - donor_see.get(k, 0)) for k, n in counts.items())
            last += ', %d see-through px' % seen
            if SHEETS:
                see_sheet(images, os.path.join(SHEETS, '%s-%s-%s.png' % (arc_name(*recv), arc_name(*donor), how.replace(' ', ''))))
        if extra <= RAY_LIMIT and through <= SKIN_THROUGH and seen <= SEE_LIMIT:
            return 'pass (%s)' % last, cut, True
    return 'fail (%s)' % last, None, False


def main(dx9, pairs=None):
    costumes = [(c, n, s) for (c, n), suffixes in CANDIDATES.items() for s in suffixes]
    baselines, bodies, results = {}, {}, []
    used = {d for r, d in pairs} if pairs else None
    for donor in costumes:
        if HOST or used is not None and arc_name(*donor) not in used:
            continue
        own = read_arc('%s/%s.arc' % (dx9, arc_name(*donor)))
        baselines[donor] = bad_rays(own, read_arc('%s/%s.arc' % (dx9, arc_name(donor[0], donor[1], donor[2], 'Head'))), dx9)
        bodies[donor] = model_of(own, dx9, body_path(own))
    for recv in costumes:
        for donor in costumes:
            if (pairs is None and recv[0] == donor[0]) or recv == donor or (pairs and (arc_name(*recv), arc_name(*donor)) not in pairs):
                continue
            try:
                base = fitted_donor(dx9, recv, donor) if HOST else (baselines[donor], bodies[donor], None)
                verdict, cut, ok = check_pair(dx9, recv, donor, *base)
            except (ValueError, KeyError, StopIteration, subprocess.CalledProcessError) as e:
                verdict, cut, ok = 'error: %s' % e, None, False
            results.append((arc_name(*recv), arc_name(*donor), ok, cut))
            print('%-20s <- %-18s %s' % (arc_name(*recv), arc_name(*donor), verdict), flush=True)
    return results


if __name__ == '__main__':
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    args = sys.argv[2:]
    while args[:1] and args[0].startswith('--'):
        if args[0] == '--host':
            HOST, args = os.path.abspath(args[1]), args[2:]
        elif args[0] == '--sheets':
            SHEETS, args = args[1], args[2:]
            os.makedirs(SHEETS, exist_ok=True)
        elif args[0] == '--regress':
            args = [a for pair in REGRESSION for a in pair] + args[1:]
        else:
            sys.exit(__doc__)
    results = main(sys.argv[1], set(zip(args[0::2], args[1::2])) if args else None)
    sys.exit(0 if all(ok for *_, ok, _cut in results) else 1)

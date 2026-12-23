"""Stocking data for RE6 Wardrobe from the game's own models: Wardrobe\\_parts\\<Character>\\<Costume>\\stockings.ini and a
coordinate map (*.coord.z) per leg skin texture, read by src/stockings.h. Each texel of a leg texture gets where it lies
on the 3D leg, as RE5 Wardrobe's tools/sheva_leg_net.py measures it: `turn` round the leg's axis (0 at the back, 0.5 at
the front: the model's +z, as the player models stand; both legs alike, mirrored in x) and `length` along the stocking (the height, less a
foot's bulge below the ankle) and `radius`, the distance from the axis. Where the legs meet (the crotch: the lowest
point of the leg meshes on the body's midline) a crotch map (*.crotch.z, same layout) holds each texel's place from it
(|x|, y, z as 32768 + 64 * units, 0 off the legs or out of reach), for a crotchless pantyhose's openings
(RE5 stocking_mid.py; [Legs] CrotchFront, CrotchBack, CrotchSize, CrotchFrontSize, CrotchBackSize). A leg map that holds
the feet gets [Legs] Foot, a footless stocking's lower edge just above the ankle. A Texture line names the color map, its
coordinate map and its specular map (_MM, at its own size), which takes the stocking's gloss over the same map. Library patterns repeat over these, cuts
(bands, garters) follow them.

coord.z: u32 size (w * h * 6), u32 width, u32 height, then a zlib stream of three planes of u16 at the texture's size:
turn (1/65536 of a turn), length (0 off the legs, else (length + 64) * 256) and radius (1/64 unit), each row coded as
differences from the texel before it. The legs' islands are grown by GUTTER texels with their nearest positions (no seam of bare skin on
lower mips and on the coarser LOD meshes).

  python3 tools/re6_stockings.py <DX9 folder> <out folder>      (out: data/Wardrobe/_parts)
Needs numpy, pillow and scipy (uv run --with numpy --with pillow --with scipy).
"""
import struct
import sys
import zlib
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).parent))
import re6_parts as P  # noqa: E402

GUTTER = 8
FOOT_ABOVE = 2.0    # a footless stocking's edge above the ankle ring (model units)
MIDLINE, SIDE, HIGH = 0.6, 4.0, 0.45   # the crotch: the lowest leg vertex this near the midline and the side plane, this
                                       # part of the legs' height up (else the legs meet lower: no crotch)
OPENINGS = dict(CrotchFront='4.2,5', CrotchBack='7.5,4', CrotchSize='1.2', CrotchFrontSize='1', CrotchBackSize='1.08')  # RE5's
REACH = 40.0        # model units from the crotch: texels farther are left out (no opening reaches them)
RING = 2.0          # model units per ring of the leg's center line
CUT_EDGE = 4.0      # the rings this near `below` hold only part of the leg
ANKLE_WINDOW = 25.0
ANKLE_MIN_HALF = 1.5
FOOT_EASE = 3.0
FRONT = np.pi / 2   # the legs' front: +z (RE5 took where the foot points; Sherry's leg map stops above the ankle, so
                    # there is no foot on it to take)
SKIN = 'data\\chara\\pl\\pl0500\\model\\pl0590_'
MONITOR = 'data\\chara\\pl\\pl0500\\model\\pl0510_21_body_BM'
GARTERS = (0.8, 0.0, 1.0, 0.6)
ADA, HELENA = 'data\\chara\\pl\\pl0600\\model\\', 'data\\chara\\pl\\pl0100\\model\\'
# (character, costume) -> the leg skin color maps and
# Hem, the height of the lowest garment edge above the legs (a thigh-high's top starts below it). Sherry's EX1 and EX2
# share the model pl0590 and its leg map: the socks reach 17.8, the shorts come down to 83.9 (mesh heights of pl0590).
COSTUMES = {
    ('Sherry', 'Omake00'): dict(textures=[SKIN + '01skin_BM'], hem=83.9, body=[SKIN + '00skin_BM']),
    ('Sherry', 'Omake01'): dict(textures=[SKIN + '01skin_BM'], hem=83.9, body=[SKIN + '00skin_BM']),
    # Sherry's Monitor: bare legs under the shirt (its lowest edge 81.9), on the one map that holds her whole body (legs
    # under 108, the tights' waist 104.5: over the briefs, whose top is at 101 in front and 103 at the back)
    ('Sherry', 'Monitor'): dict(textures=[MONITOR], hem=81.9, below=108.0, waist=104.5, body=[MONITOR]),
    # Ada's EX1 and EX2: the legs through the dress's slit, on the map that also holds her arms and torso (legs under
    # 98, the hips); high heels (the ankle above 6); the slit runs up to the hip: a thigh-high's top under 92
    # (the body above the legs on the same map: its arms, torso and hands). `spots`: maps of a garment with skin
    # painted on it (the shoe's opening over the instep): only those texels, placed on the same legs
    ('Ada', 'Omake00'): dict(shared_knees=True, spots=[ADA + 'pl0690_17_komono_BM'], textures=[ADA + 'pl0690_16_arm_BM'], hem=92.0, below=98.0, ankle_from=6.0, body=[ADA + 'pl0690_16_arm_BM']),
    ('Ada', 'Omake01'): dict(shared_knees=True, spots=[ADA + 'pl0690_17_komono_BM'], textures=[ADA + 'pl0670_16_arm_BM'], hem=92.0, below=98.0, ankle_from=6.0, body=[ADA + 'pl0670_16_arm_BM']),
    # Ada's Carla: her legs from the boots up to their top at 97 (the torso on that map starts above 112): they show
    # through the dress's slit, which starts at about 82. Not the dress's lowest edge, 56.2: a thigh-high ended under the knee
    # (the body: the torso above the legs on that map, the hands and the forearm past the gloves' cuff on another)
    ('Ada', 'Carla'): dict(textures=[ADA + 'pl0620_skin_BM'], hem=82.0, below=100.0, body=[ADA + 'pl0620_skin_BM', ADA + 'pl0620_Hand_BM']),
    # Helena's EX1 and EX2: the legs between the boots and the skirt (its lowest edge 76.6, both costumes' bodies).
    # `skip`: the part of the map (u0, v0, u1, v1) with the garter straps and clips, which keep their own look (front and
    # back share those texels, so a pattern cannot fit both); the band round the thigh is the stocking's own top: painted
    ('Helena', 'Omake00'): dict(textures=[HELENA + 'pl0190_20_skin_BM'], hem=76.6, below=82.0, skip=GARTERS),
    ('Helena', 'Omake01'): dict(textures=[HELENA + 'pl0190_20_skin_BM'], hem=76.6, below=82.0, skip=GARTERS),
}


def body_model(c):
    """The costume's body model: the one that spans the most height (feet to neck). The head and hand models (pl0593,
    pl0591) have positions of their own about their bones, placed by the skeleton in game; a detailed head may have
    more triangles than the body (Helena's EX1)."""
    low, high = {}, {}
    for groups in c.groups.values():
        for (model, _, _), tris in groups.items():
            for _, _, pos in tris:
                for q in pos:
                    low[model], high[model] = min(low.get(model, 1e9), q[1]), max(high.get(model, -1e9), q[1])
    return max(high, key=lambda m: high[m] - low[m])


def triangles(groups, below=None, model=None):
    """[(corner positions (3, 3), uv (3, 2))] of a texture's groups: of `model` only when given, and only those whose
    middle is under `below` when given (a map that also holds the arms or the torso: the legs are under the hips)."""
    return [(np.array(pos, np.float64), np.array(uv, np.float64)) for key, tris in groups.items() for uv, mid, pos in tris
            if (model is None or key[0] == model) and (below is None or mid < below)]


def in_box(uv, box):
    return box is not None and box[0] <= uv[0] <= box[2] and box[1] <= uv[1] <= box[3]


def positions(tris, w, h, margin=GUTTER):
    """Model position of every texel (h, w, 3) and the covered texels; islands grown by margin (sheva_leg_net)."""
    pos = np.zeros((h, w, 3), np.float32)
    best = np.full((h, w), -np.inf, np.float32)  # inside a triangle 0, outside its (negative) barycentric distance
    for p, uv in tris:
        px = uv * [w, h] - 0.5
        (x0, y0), (x1, y1), (x2, y2) = px
        area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
        if abs(area) < 1e-6:
            continue
        xa, xb = max(0, int(px[:, 0].min()) - margin), min(w, int(px[:, 0].max()) + margin + 2)
        ya, yb = max(0, int(px[:, 1].min()) - margin), min(h, int(px[:, 1].max()) + margin + 2)
        if xa >= xb or ya >= yb:
            continue
        gx, gy = np.meshgrid(np.arange(xa, xb), np.arange(ya, yb))
        w1 = ((gx - x0) * (y2 - y0) - (x2 - x0) * (gy - y0)) / area
        w2 = ((x1 - x0) * (gy - y0) - (gx - x0) * (y1 - y0)) / area
        w0 = 1 - w1 - w2
        low = np.minimum(np.minimum(w0, w1), w2)
        low = np.where(low >= 0, 0, low)
        take = low > best[ya:yb, xa:xb]
        best[ya:yb, xa:xb][take] = low[take]
        pos[ya:yb, xa:xb][take] = (w0[..., None] * p[0] + w1[..., None] * p[1] + w2[..., None] * p[2])[take]
    return pos, np.isfinite(best), best == 0  # covered, or within margin texels of a triangle's box (RE5's rule); inside


def shared_knees(tris, pos, inside):
    """Ada EX1/2 share UVs across asymmetric knees. A first-triangle win alternates
    between legs along triangle edges. Split the height and angle error evenly."""
    h, w = inside.shape
    band = inside & (pos[..., 1] > 36) & (pos[..., 1] < 70)
    sides = []
    for sign in (-1, 1):
        knee = [(p, uv) for p, uv in tris if sign * p[:, 0].mean() > 0 and p[:, 1].min() < 72 and p[:, 1].max() > 34]
        points, _, valid = positions(knee, w, h, margin=0)
        sides.append((points[band], valid[band]))
        del points
    (left, a), (right, b) = sides
    left[:, 0] *= -1
    mid = (left + right) * .5
    common = a & b & (np.linalg.norm(left - right, axis=1) < 2)
    y = mid[:, 1]
    t = np.clip(np.minimum(y - 37, 69 - y) / 6, 0, 1)
    weight = (common * t * t * (3 - 2 * t))[:, None]
    old = pos[band]
    mid[:, 0] = np.copysign(mid[:, 0], old[:, 0])
    return band, old + weight * (mid - old)


def leg_frame(pos, inside, ankle_from=None, below=None):
    """The legs' center line (ys, cx, cz of |x| and z per ring, smoothed) and the ankle ring: the narrowest within
    ANKLE_WINDOW of the lowest ring (of the rings above `ankle_from` when given: a high-heeled foot's rings are
    narrower than its ankle). Only from the texels inside the triangles: the margin's positions run on past the leg (on
    Sherry's Monitor, a map of the whole body, the axis left the shin by 4 to 11 units and the stripes met there); and
    not from the rings the cut at `below` left in part, whose middle is off."""
    x, y, z = np.abs(pos[..., 0]), pos[..., 1], pos[..., 2]
    ys, cx, cz, half = [], [], [], []
    for a in np.arange(y[inside].min(), y[inside].max() if below is None else below - CUT_EDGE, RING):
        ring = inside & (y >= a) & (y < a + RING)
        if ring.sum() >= 50:
            ys.append(a + RING / 2), cx.append((x[ring].min() + x[ring].max()) / 2), cz.append((z[ring].min() + z[ring].max()) / 2)
            half.append((x[ring].max() - x[ring].min()) / 2)

    def smooth(v):
        return np.convolve(np.pad(v, 2, mode='edge'), np.ones(5) / 5, mode='valid')

    cx, cz = smooth(cx), smooth(cz)
    first = ys[0] if ankle_from is None else max(ys[0], ankle_from)
    low = [i for i, v in enumerate(ys) if first <= v < first + ANKLE_WINDOW and half[i] >= ANKLE_MIN_HALF]
    ankle = min(low, key=lambda i: half[i])
    return dict(ys=np.array(ys), cx=cx, cz=cz, ankle_y=ys[ankle], ankle_cx=cx[ankle], ankle_cz=cz[ankle], ankle_half=half[ankle],
                front=FRONT)


def leg_at(f, pos):
    """(turn, length, radius) of positions on the legs of frame f (sheva_leg_net.leg_at)."""
    x, y, z = np.abs(pos[..., 0]), pos[..., 1], pos[..., 2]
    dx, dz = x - np.interp(y, f['ys'], f['cx']), z - np.interp(y, f['ys'], f['cz'])
    out = np.maximum(np.hypot(x - f['ankle_cx'], z - f['ankle_cz']) - f['ankle_half'], 0)
    length = y - out * np.clip((f['ankle_y'] - y) / FOOT_EASE, 0, 1)
    turn = (np.arctan2(dz, dx) - f['front']) / (2 * np.pi) + 0.5
    return turn % 1.0, length, np.maximum(np.hypot(dx, dz), 1.0)


def encode(turn, length, radius, covered):
    t = np.where(covered, np.round(turn * 65536) % 65536, 0).astype(np.uint16)
    v = np.where(covered, np.clip(np.round((length + 64) * 256), 1, 65535), 0).astype(np.uint16)
    r = np.where(covered, np.clip(np.round(radius * 64), 0, 65535), 0).astype(np.uint16)
    delta = lambda a: np.diff(a.astype(np.int64), axis=1, prepend=0).astype(np.uint16)  # noqa: E731
    return delta(t).tobytes() + delta(v).tobytes() + delta(r).tobytes()


def crotch_of(tris):
    """The crotch: the lowest vertex near the body's midline between front and back, high enough up; None when the leg
    meshes do not meet there (separate legs)."""
    verts = np.concatenate([p for p, _ in tris])
    mid = verts[(np.abs(verts[:, 0]) < MIDLINE) & (np.abs(verts[:, 2]) < SIDE)]
    if not len(mid) or mid[:, 1].min() < HIGH * verts[:, 1].max():
        return None
    return mid[mid[:, 1].argmin()]


def crotch_planes(pos, covered, crotch):
    """Each texel's (|x|, y, z) from the crotch, 0 off the legs or beyond REACH, as the coordinate map's planes."""
    rel = np.stack((np.abs(pos[..., 0]), pos[..., 1] - crotch[1], pos[..., 2] - crotch[2]), -1)
    near = covered & (np.linalg.norm(rel, axis=-1) < REACH)
    places = np.where(near[..., None], np.clip(np.round(rel * 64) + 32768, 1, 65535), 0).astype(np.int64)
    delta = lambda a: np.diff(a, axis=1, prepend=0).astype(np.uint16)  # noqa: E731
    return b''.join(delta(places[..., k]).tobytes() for k in range(3)), near.mean()


def texel_size(length, covered):
    """Model units per texel along the legs (the median step down a column)."""
    step = np.abs(np.diff(length, axis=0))[covered[1:] & covered[:-1]]
    return float(np.median(step[step > 0]))


def build(c, character, costume, spec, out):
    folder = out / character / costume
    folder.mkdir(parents=True, exist_ok=True)
    lines = ['; RE6 Wardrobe stocking data (tools/re6_stockings.py). Texture=<game path> <coordinate map> <specular> <normal map> [<crotch map>]; Hem: the lowest',
             '; garment edge above the legs; Texel: model units per texel along the legs', '[Legs]', 'Hem=%.1f' % spec['hem']]
    if spec.get('shared_knees'):
        lines.insert(2, '; Shared knee coordinates v1')  # stockings.ini identifies cached paints
    rows, legs = [], []
    for path in spec['textures']:
        if path not in c.groups or path not in c.textures:
            raise SystemExit(f'{character}.{costume}: {path} is not drawn by its models')
        w, h = c.size(path)
        tris = [t for t in triangles(c.groups[path], spec.get('below'), body_model(c)) if not in_box(t[1].mean(0), spec.get('skip'))]
        pos, covered, inside = positions(tris, w, h)
        frame = leg_frame(pos, inside, spec.get('ankle_from'), spec.get('below'))
        if spec.get('waist'):  # the map ends at the waist (the body's map goes on from there): no texel above it is
            covered &= pos[..., 1] < spec['waist'] + 0.3  # repainted, or its normals showed the triangles' steps
        turn, length, radius = leg_at(frame, pos)
        texel = texel_size(length, covered)  # preserve the fabric scale and the body reference radius
        if spec.get('shared_knees'):
            band, knees = shared_knees(tris, pos, inside)
            turn[band], length[band], _ = leg_at(frame, knees)
        stem = path.split('\\')[-1]
        name = stem + '.coord.z'
        raw = encode(turn, length, radius, covered)
        (folder / name).write_bytes(struct.pack('<3I', w * h * 6, w, h) + zlib.compress(raw, 9))
        shine, normal = path[:-3] + '_MM', path[:-3] + '_NM'  # the leg's specular and normal maps: the gloss and relief
        maps = [m if m in c.textures else '-' for m in (shine, normal)]
        crotch, note = crotch_of(tris), 'no crotch'
        (folder / (stem + '.crotch.z')).unlink(missing_ok=True)
        if crotch is not None:
            planes, share = crotch_planes(pos, covered, crotch)
            (folder / (stem + '.crotch.z')).write_bytes(struct.pack('<3I', w * h * 6, w, h) + zlib.compress(planes, 9))
            maps.append(stem + '.crotch.z')
            legs += [f'{k}={v}' for k, v in OPENINGS.items() if f'{k}=' not in ''.join(legs)]
            note = f'crotch at y {crotch[1]:.1f} z {crotch[2]:.1f}'
        if length[covered].min() < frame['ankle_y'] - 3 and not any(l.startswith('Foot=') for l in legs):
            legs.append('Foot=%.1f' % (frame['ankle_y'] + FOOT_ABOVE))  # the map holds the feet: a footless one may stop
        if spec.get('waist'):  # tights end at this height: the length (leg coordinates) its texels have there
            at = covered & (np.abs(pos[..., 1] - spec['waist']) < 0.5)
            legs.append('Waist=%.1f' % float(np.median(length[at])))
        rows.append(f'Texture={path} {name} ' + ' '.join(maps))
        print(f'{character}.{costume}: {name} {w}x{h}, length {length[covered].min():.1f}..{length[covered].max():.1f}, '
              f'ankle {frame["ankle_y"]:.1f}, texel {texel:.4f}, {covered.mean() * 100:.1f}% of the texels, {note}')
    for path in spec.get('spots', ()):
        w, h = c.size(path)
        spot, drawn, _ = positions(triangles(c.groups[path], None, body_model(c)), w, h)
        shown = drawn & P.skin_spot(np.asarray(P.tex_image(P.m.arc_data(c.textures[path]))))
        place = leg_at(frame, spot)
        stem = path.split('\\')[-1]
        (folder / (stem + '.coord.z')).write_bytes(struct.pack('<3I', w * h * 6, w, h) + zlib.compress(encode(*place, shown), 9))
        rows.append(' '.join([f'Texture={path} {stem}.coord.z'] + [m if m in c.textures else '-' for m in (path[:-3] + '_MM', path[:-3] + '_NM')]))
        print(f'{character}.{costume}: {stem} skin spot {w}x{h}, {shown.sum()} texels, length {place[1][shown].min():.1f}..{place[1][shown].max():.1f}, '
              f'turn {place[0][shown].min():.2f}..{place[0][shown].max():.2f}')
    lines += ['Texel=%.5f' % texel] + legs + rows
    for old in folder.glob('*.body.z'):
        old.unlink()
    if spec.get('body'):  # the torso, arms and hands' maps: body stockings and gloves (re6_stocking_body.py)
        import re6_stocking_body as B
        lines += B.build(c, spec['body'], body_model(c), float(np.median(radius[covered])), folder,
                         spec['waist'] - 8 if spec.get('waist') else spec.get('below'))  # well under the waist (a big triangle across it): the legs' paint wins there
    (folder / 'stockings.ini').write_text('\r\n'.join(lines) + '\r\n')


def main():
    dx9, out = sys.argv[1], Path(sys.argv[2])
    files, table = P.files_of(dx9), P.costumes()
    for (character, costume), spec in COSTUMES.items():
        for old in (out / character / costume).glob('*.legs.z'):
            old.unlink()
        build(P.Costume(files, table[(character, costume)]), character, costume, spec, out)


if __name__ == '__main__':
    main()

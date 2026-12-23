"""Textured orthographic renders of RE6 player models in their rest pose (host previews, no game), after RE5 Wardrobe's
outfit_preview.py.

uv run -q --with numpy,pillow python tools/re6_preview.py OUT_PREFIX [--box x0,x1,y0,y1] [--scale N] ARC [ARC ...]

Every archive's player model (data\\chara\\pl\\...\\model\\plNNNN) is drawn with the diffuse (_BM) map its MRL names,
looked up in all given archives. Meshes without UVs (position-only shadow proxies) are skipped. Writes
OUT_PREFIX_front.png, _back.png, _side.png and _three.png (front turned 35 degrees).
"""
import io
import re
import struct
import sys

import numpy as np
from PIL import Image

from re6_model import MOD_TYPE, MRL_TYPE, TEX_TYPE, UV_AT, arc_data, arc_entries, mod_material_hashes, mrl_materials

VIEWS = {'front': 0.0, 'three': 35.0, 'side': 90.0, 'back': 180.0}
PROXY_TAG = 0xe6c8  # mesh rows starting with this draw nothing visible (full-body/head shells: Sherry EX1 pants, Ada EX1 komono)
LIGHT = np.array([0.3, 0.5, 0.8]) / np.linalg.norm([0.3, 0.5, 0.8])


def texture_image(t):
    """RGBA float array of a TEX 0x9a's top level (DXT1/DXT5)."""
    _, b, c = struct.unpack_from('<III', t, 4)
    w, h, fmt = (b >> 6) & 0x1fff, (b >> 19) & 0x1fff, (c >> 8) & 0xff
    if fmt not in (0x14, 0x18):
        return None
    off = struct.unpack_from('<I', t, 16)[0]
    four = b'DXT1' if fmt == 0x14 else b'DXT5'
    size = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * (8 if fmt == 0x14 else 16)
    dds = struct.pack('<4sIIIIIII44xII4s20xI16x', b'DDS ', 124, 0x81007, h, w, size, 0, 1, 32, 4, four, 0x1000) + t[off:off + size]
    return np.asarray(Image.open(io.BytesIO(dds)).convert('RGBA'), np.float32) / 255


def position_scale(d):
    """Model units per position step: the first bone's inverse bind matrix scales by s * 32767 (checked: Ada EX1 body
    229.938 / 32767 maps the s16 positions exactly onto the model box)."""
    nb, bones_at = struct.unpack_from('<H', d, 6)[0], struct.unpack_from('<I', d, 0x24)[0]
    return struct.unpack_from('<f', d, bones_at + 24 * nb + 64 * nb)[0] / 32767.0


def model_meshes(d):
    """LOD0 meshes with UVs: (material, positions Nx3, uvs Nx2, triangles Mx3). Indices are triangle lists counted from
    the mesh's vertex buffer offset; positions are box min + s16 q * position_scale."""
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    count, mesh_at, vb, ib = h[3], h[14], h[15], h[16]
    lo, s = np.array(struct.unpack_from('<3f', d, 0x50)), position_scale(d)
    out = []
    for i in range(count):
        o = mesh_at + i * 48
        word = struct.unpack_from('<I', d, o + 4)[0]
        stride = d[o + 10]
        _base, off, fmt, first, n = struct.unpack_from('<IIIII', d, o + 12)
        if not (word >> 24) & 1 or fmt not in UV_AT or struct.unpack_from('<H', d, o)[0] == PROXY_TAG:
            continue
        idx = np.array(struct.unpack_from('<%dH' % n, d, ib + first * 2), np.int64)[:n // 3 * 3]
        keys = np.unique(idx)
        q = np.array([struct.unpack_from('<3h', d, vb + off + k * stride) for k in keys], np.float64)
        uv = np.array([struct.unpack_from('<ee', d, vb + off + k * stride + UV_AT[fmt]) for k in keys], np.float64)
        tris = np.searchsorted(keys, idx).reshape(-1, 3)
        tris = tris[(tris[:, 0] != tris[:, 1]) & (tris[:, 1] != tris[:, 2]) & (tris[:, 0] != tris[:, 2])]
        out.append(((word >> 12) & 0xfff, lo + q * s, uv, tris))
    return out


def load(paths):
    """Models of the archives as (meshes, material -> texture name), and every texture by lower-case name. A model's
    MRL is the one of its path in any of the archives; a stub (costumes with texture sets) gives way to the first set
    variant (plNNNN_n, from a uPlTex archive among `paths`)."""
    textures, models, mrls, mods = {}, [], {}, []
    for p in paths:
        entries = arc_entries(p)
        for e in entries:
            if e[1] == TEX_TYPE:
                textures.setdefault(e[0].lower(), e)
            elif e[1] == MRL_TYPE:
                d = arc_data(e)
                if len(d) > 0x20 and mrl_materials(d):
                    mrls.setdefault(e[0].lower(), d)
            elif e[1] == MOD_TYPE and ('\\model\\pl' in e[0] or re.search(r'\\event\\face\\pl\d{4}\\cs_pl\d{2}00$', e[0].lower())):  # a cutscene face: pass its accessory head archive
                mods.append(e)
    for e in mods:
        d = arc_data(e)
        path = e[0].lower()
        mrl = mrls.get(path) or next((v for k, v in sorted(mrls.items()) if k.startswith(path + '_') and k[len(path) + 1:].isdigit()), None)
        names = mrl_materials(mrl) if mrl else {}
        maps = {}
        for i, hsh in enumerate(mod_material_hashes(d)):
            bm = [t for t in names.get(hsh, []) if t.lower().endswith('_bm') and 'blood' not in t.lower()]
            if any('earlight' in t.lower() for t in names.get(hsh, [])):
                bm = ['']  # the rim light copy of the face: drawn additively in game, skipped here
            maps[i] = bm[0].lower() if bm else None
        models.append((model_meshes(d), maps))
    cache = {}

    def texture(name):
        if name not in cache:
            cache[name] = texture_image(arc_data(textures[name])) if name in textures else None
        return cache[name]
    return models, texture


def render(models, texture, yaw, box, scale):
    x0, x1, y0, y1 = box
    w, h = int((x1 - x0) * scale), int((y1 - y0) * scale)
    img = np.full((h, w, 3), 0.12, np.float32)
    zbuf = np.full((h, w), -np.inf, np.float32)
    c, s = np.cos(np.radians(yaw)), np.sin(np.radians(yaw))
    turn = np.array([[c, 0, -s], [0, 1, 0], [s, 0, c]])
    for meshes, maps in models:
        for m, pos, uv, tris in meshes:
            if not len(tris):
                continue
            p = pos @ turn
            x, y, z = (p[:, 0] - x0) * scale, (y1 - p[:, 1]) * scale, p[:, 2]
            n = np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]])
            n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
            shade = 0.35 + 0.65 * np.abs(n @ LIGHT)
            if maps.get(m) == '':
                continue
            tex = texture(maps.get(m)) if maps.get(m) else None
            for t, sh in zip(tris, shade):
                _raster(img, zbuf, x[t], y[t], z[t], uv[t], tex, sh)
    return Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))


def _raster(img, zbuf, x, y, z, uv, tex, shade):
    h, w = zbuf.shape
    x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 2, w)
    y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 2, h)
    if x0 >= x1 or y0 >= y1:
        return
    area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
    if abs(area) < 1e-9:
        return
    gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
    b1 = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
    b2 = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
    b0 = 1 - b1 - b2
    inside = (b0 >= 0) & (b1 >= 0) & (b2 >= 0)
    if not inside.any():
        return
    zz = b0 * z[0] + b1 * z[1] + b2 * z[2]
    win = inside & (zz > zbuf[y0:y1, x0:x1])
    if not win.any():
        return
    if tex is None:
        color = np.array([[1.0, 0.0, 1.0]], np.float32).repeat(win.sum(), 0)  # magenta: no texture found
    else:
        th, tw = tex.shape[:2]
        u = (b0 * uv[0, 0] + b1 * uv[1, 0] + b2 * uv[2, 0])[win] % 1
        v = (b0 * uv[0, 1] + b1 * uv[1, 1] + b2 * uv[2, 1])[win] % 1
        texel = tex[(v * th).astype(int).clip(0, th - 1), (u * tw).astype(int).clip(0, tw - 1)]
        keep = texel[:, 3] >= 0.5  # alpha test, as the cut-out materials (lace, hair, trims) draw
        sub = win.copy()
        sub[win] = keep
        win, color = sub, texel[keep, :3]
        if not win.any():
            return
    zbuf[y0:y1, x0:x1][win] = zz[win]
    img[y0:y1, x0:x1][win] = color * shade


def main(argv):
    prefix, box, scale, arcs = argv[0], (-40.0, 40.0, 90.0, 175.0), 6.0, []
    it = iter(argv[1:])
    for a in it:
        if a == '--box':
            box = tuple(float(v) for v in next(it).split(','))
        elif a == '--scale':
            scale = float(next(it))
        else:
            arcs.append(a)
    models, texture = load(arcs)
    for name, yaw in VIEWS.items():
        render(models, texture, yaw, box, scale).save('%s_%s.png' % (prefix, name))
        print('%s_%s.png' % (prefix, name))


if __name__ == '__main__':
    main(sys.argv[1:])

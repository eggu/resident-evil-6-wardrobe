"""Part data for RE6 Wardrobe from the game's own models: Wardrobe\\_parts\\<Character>\\<Costume>\\parts.ini and label
masks (*.z), the format of RE5 Wardrobe's _parts folders (src/part_data.h reads them).

Every costume color map (_BM, plNNNN, src/parts.h part_key) its models draw with becomes a part named after the
texture; a map in CURATED is split into named parts by mesh groups (model, material, mesh id of the LOD0 meshes, read
by re6_model.py): each label is its groups' triangles in UV space, then a gutter of MARGIN texels, then (fill) the
rest of the map by nearest label, as RE5's tools/re5_costume_parts.py does. Default= is the part's median color.

  python3 tools/re6_parts.py build <DX9 folder> <out folder> [character ...]
  python3 tools/re6_parts.py review <DX9 folder> <out folder> <Character> <Costume>   group overlays to name the parts
Needs numpy, pillow and scipy (uv run --with numpy --with pillow --with scipy).
"""
import collections
import io
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage

sys.path.insert(0, str(Path(__file__).parent))
import re6_model as m  # noqa: E402
from re6_curated import CURATED, GARMENTS, GROUPS, SKIN_SPOT  # noqa: E402

MARGIN = 2
MASK_MAX = 512  # masks are sampled by UV: this resolution serves every size of the texture


# Parts the panel can hide (Hide=1: their meshes taken off the model). Each checked in renders: what is under them is
# modeled whole (no hole), and the part is on the body archive's model.
HIDEABLE = {
    ('Ada', 'A'): {'accessories'},
    ('Ada', 'Carla'): {'stole', 'dress under'},
    ('Chris', 'Asia'): {'knife'},
    ('Chris', 'Europe'): {'knife'},
    ('Chris', 'Omake00'): {'cloth', 'katana', 'sandal'},
    ('Chris', 'Omake01'): {'cloth', 'katana', 'sandal'},
    ('Helena', 'Omake00'): {'gear'},
    ('Helena', 'Omake01'): {'gear'},
    ('Jake', 'Asia'): {'leather'},
    ('Jake', 'Omake00'): {'hooded'},
    ('Jake', 'Omake01'): {'hooded'},
    ('Leon', 'Asia'): {'leather'},
    ('Leon', 'Omake00'): {'crow', 'sword'},
    ('Leon', 'Omake01'): {'crow', 'sword'},
    ('Sherry', 'Asia'): {'stole'},
    ('Sherry', 'Monitor'): {'shirts'},
    ('Sherry', 'Omake00'): {'pants', 'holster'},
    ('Sherry', 'Omake01'): {'pants', 'holster'},
}
# What a costume has on the head, on the head archives' models: 'head', whole hair and face under it; 'face', the same, and worn with a hat too
# (glasses, an eye patch), so no outfit's hat takes it off; 'cover', not whole (Leon's forelock is
# cut off under his hat), so only another hat takes its place. Piers's goggles are on the map of his helmet: neither.
ON_HEAD = {
    ('Ada', 'Omake00'): {'flower': 'head'},
    ('Ada', 'Omake01'): {'flower': 'head'},
    ('Helena', 'Omake00'): {'cap': 'head'},
    ('Helena', 'Omake01'): {'cap': 'head'},
    ('Jake', 'Omake00'): {'sunglasses': 'face', 'glass': 'face', 'glassblend': 'face'},
    ('Jake', 'Omake01'): {'sunglasses': 'face', 'glass': 'face', 'glassblend': 'face'},
    ('Leon', 'Omake00'): {'hat': 'cover', 'eye patch': 'face'},
    ('Leon', 'Omake01'): {'hat': 'cover', 'eye patch': 'face'},
    ('Sherry', 'Omake00'): {'headband': 'head'},
    ('Sherry', 'Omake01'): {'headband': 'head'},
}


def part_key(path):
    """src/parts.h part_key, run through build/parts_host so the data and the ASI share one rule."""
    out = subprocess.run([str(ROOT / 'build' / 'parts_host'), 'key', path], capture_output=True, text=True).stdout.strip()
    return out


ROOT = Path(__file__).resolve().parent.parent


def files_of(dx9):
    files = {f.lower(): os.path.join(dx9, f) for f in os.listdir(dx9)}
    dlc = os.path.join(dx9, '../../../nativePC_dlc/arc/DX9')
    if os.path.isdir(dlc):
        files.update({f.lower(): os.path.join(dlc, f) for f in os.listdir(dlc)})
    return files


def costumes():
    rows = collections.OrderedDict()
    out = subprocess.run([str(ROOT / 'build' / 'parts_host'), 'archives'], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        k, s, f, b = line.split()
        rows.setdefault((k, s), []).append((f, b == '1'))
    return rows


def tex_image(t):
    """RGB image of a TEX 0x9a's top level (DXT1/DXT5)."""
    _, b, c = struct.unpack_from('<III', t, 4)
    w, h, fmt = (b >> 6) & 0x1fff, (b >> 19) & 0x1fff, (c >> 8) & 0xff
    off = struct.unpack_from('<I', t, 16)[0]
    four = b'DXT1' if fmt == 0x14 else b'DXT5'
    size = max(1, (w + 3) // 4) * max(1, (h + 3) // 4) * (8 if fmt == 0x14 else 16)
    dds = struct.pack('<4sIIIIIII44xII4s20xI16x', b'DDS ', 124, 0x81007, h, w, size, 0, 1, 32, 4, four, 0x1000) + t[off:off + size]
    return Image.open(io.BytesIO(dds)).convert('RGB')


class Costume:
    """A costume's models, materials and textures as the game files hold them."""

    def __init__(self, files, arcs):
        self.textures, self.models, mrls = {}, [], {}
        self.borrowed = set()
        for f, borrowed in arcs:
            if f not in files:
                continue
            for e in m.arc_entries(files[f]):
                if e[1] == m.MOD_TYPE and '\\chara\\' in e[0]:
                    self.models.append((e[0].split('\\')[-1], m.arc_data(e)))
                elif e[1] == m.MRL_TYPE:  # pl0520_0 (texture set 0), pl0520 (body archive): the model pl0520's
                    stem = e[0].split('\\')[-1].split('_')[0]
                    for k, v in m.mrl_materials(m.arc_data(e)).items():  # every set's: the damaged maps too
                        known = mrls.setdefault(stem, {}).setdefault(k, [])
                        known += [t for t in v if t not in known]
                elif e[1] == m.TEX_TYPE and e[0] not in self.textures:
                    self.textures[e[0]] = e
                    if borrowed:
                        self.borrowed.add(e[0])
        # texture path -> {(model, material, id): [(uv triangle, mean height, corner positions)]} (re6_stockings.py: the positions)
        self.groups = collections.defaultdict(lambda: collections.defaultdict(list))
        for name, mod in self.models:
            hashes = m.mod_material_hashes(mod)
            own = mrls.get(name, {})  # material names repeat across models: only the model's own materials
            for mesh in m.mod_meshes(mod):
                heights = [sum(q[1] for q in P) / 3 for P in mesh.positions]
                for t in own.get(hashes[mesh.material], []):
                    self.groups[t][(name, mesh.material, mesh.id)].extend(zip(mesh.triangles, heights, mesh.positions))

    def size(self, path):
        _, b, _ = struct.unpack_from('<III', m.arc_data(self.textures[path]), 4)
        return (b >> 6) & 0x1fff, (b >> 19) & 0x1fff


def coverage(triangles, size):
    w, h = size
    im = Image.new('L', size, 0)
    dr = ImageDraw.Draw(im)
    for tri in triangles:
        pts = [(u * w, v * h) for u, v in tri[0]]
        dr.polygon(pts, fill=255, outline=255)
    return np.asarray(im) > 0


def grow(mask, margin):
    return ndimage.binary_dilation(mask, iterations=margin) if margin else mask


def label_mask(groups, members, size, fill):
    """Labels 1.. for members = [(name, [(uv triangle, height)])]: each member's triangles, earlier wins, a gutter,
    then the rest by nearest label (fill)."""
    labels = np.zeros(size[::-1], np.uint8)
    cover = [coverage(tris, size) for _, tris in members]
    for i, c in enumerate(cover):
        labels[c & (labels == 0)] = i + 1
    for _ in range(MARGIN):
        grown = ndimage.grey_dilation(labels, size=3)
        labels = np.where(labels == 0, grown, labels)
    if fill and labels.any():
        _, (iy, ix) = ndimage.distance_transform_edt(labels == 0, return_indices=True)
        labels = labels[iy, ix]
    return labels


def skin_spot(rgb):
    """The largest patch of skin color on a garment's map (h, w bool), out to its outline."""
    a = rgb.astype(np.float32) / 255
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    smooth = np.stack([ndimage.uniform_filter(a[..., k], 5) for k in range(3)], -1)
    flat = np.abs(a - smooth).max(-1) < 0.05
    warm = (r > g) & (g > b * 0.98) & (r - g > 0.6 * (r - b)) & (r - b > 0.15 * r)
    labels, n = ndimage.label(ndimage.binary_opening(warm & flat & (r > 0.3) & (r - b < 0.5 * r), iterations=2))
    core = labels == 1 + np.argmax(ndimage.sum(labels > 0, labels, range(1, n + 1)))
    return ndimage.binary_fill_holes(ndimage.binary_dilation(core, iterations=6, mask=warm))


def write_mask(path, labels):
    h, w = labels.shape
    data = labels.tobytes()
    path.write_bytes(struct.pack('<3I', len(data), w, h) + zlib.compress(data, 9))


def readable(key):
    return key.replace('_', ' ')


def mask_size(size):
    w, h = size
    k = max(w, h) / MASK_MAX
    return (max(1, int(w / k)), max(1, int(h / k))) if k > 1 else size


def build_costume(c, character, costume, out):
    folder = out / character / costume
    lines = ['; RE6 Wardrobe part data (tools/re6_parts.py). Texture=<game path> [<mask> [<label>]]']
    parts = collections.OrderedDict()  # name -> {'group', 'alias', 'where': [(rgb, texels)], 'textures': [lines]}
    group_alias = {}

    def part(name, group, alias):
        return parts.setdefault(name, {'group': group, 'alias': alias, 'where': [], 'textures': []})

    for path in sorted(c.textures):
        key = part_key(path)
        if not key or (path in c.borrowed and key not in ('face', 'hair', 'eyes', 'eyelash', 'eyecov')):
            continue
        if path not in c.groups:  # not drawn by this costume's models
            continue
        base = path.split('\\')[-1]
        old = key.replace('_', ' ').capitalize()  # the 0.2.0 Parts tab's name
        rgb = np.asarray(tex_image(m.arc_data(c.textures[path])))
        size = (rgb.shape[1], rgb.shape[0])
        # a damaged map (_d1, _d2) has its clean map's layout: the clean map's split serves it
        split = next((v for (ch, co, b), v in CURATED.items() if ch == character and co == costume and part_key(b) == key), None)
        if not split:
            group, name = GROUPS.get(key, (None, readable(key)))
            garment = GARMENTS.get((character, costume, key)) or GARMENTS.get((character, costume, base))
            group, name = (None, garment) if garment else (group, name)
            p = part(name, group, old if name != old.lower() else '')
            if name != old.lower() and all(' ' in t for t in p['textures']):  # a split map's member made it first
                p['alias'] = old
            p['textures'].append(path)
            p['where'].append((rgb, np.ones(rgb.shape[:2], bool)))
            continue
        members, group = split['members'], split.get('group')
        if group:
            group_alias[group] = old
        keyed = [(mem[0], []) for mem in members]
        spot = next((i for i, mem in enumerate(members) if mem[1] == SKIN_SPOT), None)
        for k, tris in c.groups[path].items():
            for tri in tris:
                for i, mem in enumerate(members):
                    if i != spot and (mem[1](*np.mean(tri[0], axis=0)) if getattr(mem[1], 'by_place', False) else mem[1](k, tri[1])):
                        keyed[i][1].append(tri)
                        break
        drawn = [mem for mem, (_, tris) in zip(members, keyed) if tris]
        if spot is None and split.get('fill', True) and len(drawn) == 1:  # one garment's after all: its whole map
            name = drawn[0][0]
            p = part(name, drawn[0][2] if len(drawn[0]) > 2 else group, old if name == GROUPS.get(key, ('', ''))[1] else '')
            p['textures'].append(path)
            p['where'].append((rgb, np.ones(rgb.shape[:2], bool)))
            continue
        labels = label_mask(None, keyed, mask_size(size) if spot is None else size, split.get('fill', True))
        if spot is not None:  # at the map's own size: it is small
            labels[skin_spot(rgb)] = spot + 1
        folder.mkdir(parents=True, exist_ok=True)
        mask_file = base + '.z'
        write_mask(folder / mask_file, labels)
        full = np.asarray(Image.fromarray(labels).resize(size, Image.NEAREST))
        for i, mem in enumerate(members):
            if not keyed[i][1] and i != spot:
                print(f'  {base}: {mem[0]} has no triangles')
                continue
            p = part(mem[0], mem[2] if len(mem) > 2 else group, old if mem[0] == GROUPS.get(key, ('', ''))[1] else '')
            p['textures'].append(f'{path} {mask_file} {i + 1}')
            p['where'].append((rgb, full == i + 1))
    if not parts:
        return []
    folder.mkdir(parents=True, exist_ok=True)
    written, on_head = set(), ON_HEAD.get((character, costume), {})
    for name, p in parts.items():
        g = p['group']
        if g and g not in written and g not in parts:
            written.add(g)
            lines += [f'[{g}]', '; a group: its color goes to every member without a row of its own', 'Default=128,128,128']
            if group_alias.get(g):
                lines.append(f'Alias={group_alias[g]}')
            if g in on_head:
                lines.append(f'Hide={on_head[g]}')
        px = np.concatenate([r[w] for r, w in p['where']])
        color = tuple(int(v) for v in np.median(px, axis=0)) if len(px) else (128, 128, 128)
        lines.append(f'[{name}]')
        if g:
            lines.append(f'Group={g}')
        if p['alias']:
            lines.append(f'Alias={p["alias"]}')
        lines.append('Default=%d,%d,%d' % color)
        if name in HIDEABLE.get((character, costume), ()):
            lines.append('Hide=1')
        elif name in on_head:
            lines.append(f'Hide={on_head[name]}')
        lines += [f'Texture={t}' for t in p['textures']]
    (folder / 'parts.ini').write_text('\r\n'.join(lines) + '\r\n')
    return [n for n in parts]


def review(c, out, character, costume):
    """One PNG per map drawn by several mesh groups: each group's triangles in its own color, numbered."""
    out.mkdir(parents=True, exist_ok=True)
    for path, groups in sorted(c.groups.items()):
        if path not in c.textures or not part_key(path) or len(groups) < 2:
            continue
        img = tex_image(m.arc_data(c.textures[path]))
        img.thumbnail((1024, 1024))
        w, h = img.size
        layer = Image.new('RGBA', img.size)
        dr = ImageDraw.Draw(layer)
        legend = []
        by = collections.defaultdict(list)  # by material: (model, material)
        for (mo, ma, _), tris in groups.items():
            by[(mo, ma)].extend(t[0] for t in tris)
        if len(by) < 2:
            continue
        for i, (k, tris) in enumerate(sorted(by.items())):
            col = [(255, 40, 40), (40, 220, 40), (60, 80, 255), (255, 220, 0), (255, 0, 255), (0, 230, 230), (255, 140, 0)][i % 7]
            for tri in tris:
                dr.polygon([(u * w, v * h) for u, v in tri], fill=col + (110,), outline=col + (255,))
            cu = np.mean([p[0] for t in tris for p in t]) * w
            cv = np.mean([p[1] for t in tris for p in t]) * h
            dr.text((cu, cv), str(i), fill=(255, 255, 255, 255))
            legend.append(f'{i}: {k} {len(tris)} tris')
        base = path.split('\\')[-1]
        Image.alpha_composite(img.convert('RGBA'), layer).save(out / f'{character}_{costume}_{base}.png')
        (out / f'{character}_{costume}_{base}.txt').write_text('\n'.join(legend) + '\n')
        print(base, len(groups), 'groups')


def main():
    mode, dx9, out = sys.argv[1], sys.argv[2], Path(sys.argv[3])
    files = files_of(dx9)
    table = costumes()
    if mode == 'review':
        character, costume = sys.argv[4], sys.argv[5]
        review(Costume(files, table[(character, costume)]), out, character, costume)
        return
    wanted = sys.argv[4:]
    for (character, costume), arcs in table.items():
        if wanted and character not in wanted:
            continue
        names = build_costume(Costume(files, arcs), character, costume, out)
        print(f'{character}.{costume}: {", ".join(names)}')


if __name__ == '__main__':
    main()

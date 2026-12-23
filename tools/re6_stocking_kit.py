"""RE6 Wardrobe stocking kit (RE5 Wardrobe's tools/wardrobe_kit.py for RE6): add your own fabrics and patterns to the
stocking library, and stocking data for another costume (docs/stocking-kit.en.md).

  re6_stocking_kit.py add-base NAME --maps DIR [--repeat AROUND HEIGHT] [--relief R] [--denier D] [--gloss G] --lib LIB
  re6_stocking_kit.py add-pattern NAME --maps DIR [...same options] --lib LIB
  re6_stocking_kit.py remove NAME --lib LIB
  re6_stocking_kit.py inspect CHARACTER COSTUME --game GAME
  re6_stocking_kit.py add-costume CHARACTER COSTUME --texture MAP --hem H [--below Y] --game GAME --out PARTS

add-base / add-pattern put DIR's opacity.png, height.png and gloss.png (8-bit grayscale, square, a power of two from 256
to 4096) into the library LIB (the game's Wardrobe\\_stockings_lib) as a tile of its own at every size the game picks
from, and a section of patterns.ini; a pattern's ground (its sheer fabric) is taken out of its opacity first, as the
library's own patterns have it. remove takes one of yours out again. inspect lists a costume's skin maps with the
heights its models draw on them; add-costume writes the stocking data (tools/re6_stockings.py) for a costume's leg map
into PARTS (Wardrobe\\_parts). Needs numpy, pillow and scipy (uv run --with numpy --with pillow --with scipy).
"""
import argparse
import configparser
import re
import struct
import sys
import zlib
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).parent))
GROUND_MARGIN = 0.10  # RE5 sheva_motif_tile.py: how far above the ground's density a motif starts
USER = 'user-'        # the tile folders and the names this kit owns


def fail(msg):
    raise SystemExit(f'error: {msg}')


def write_map(path, img):
    data = np.ascontiguousarray(img, np.uint8)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(struct.pack('<III', data.size, data.shape[1], data.shape[0]) + zlib.compress(data.tobytes(), 9))


def grayscale(path):
    if not path.is_file():
        fail(f'{path}: missing (a base or pattern is opacity.png, height.png and gloss.png)')
    img = Image.open(path)
    if img.mode != 'L':
        c = np.asarray(img.convert('RGB')).astype(int)
        if (c.max(axis=2) - c.min(axis=2)).max() > 2:
            fail(f'{path}: not grayscale (red, green and blue differ); save it as 8-bit grayscale')
    w, h = img.size
    if w != h or w & (w - 1) or not 256 <= w <= 4096:
        fail(f'{path}: {w}x{h}; maps are square, a power of two from 256 to 4096 (1024 recommended)')
    return img.convert('L')


def motif(opacity):
    """A pattern's own mask, 0 on its ground (RE5 stocking_lib.py motif)."""
    o = opacity.astype(np.float32) / 255
    low, top = np.percentile(o, 2), np.percentile(o, 99.5)
    ground = 0.0 if low < 0.03 else low + GROUND_MARGIN
    return (np.clip((o - ground) / max(top - ground, 1e-3), 0, 1) * 255 + 0.5).astype(np.uint8)


def library(lib):
    lib = Path(lib)
    if not (lib / 'patterns.ini').is_file():
        fail(f'{lib}: no patterns.ini (the game\'s Wardrobe\\_stockings_lib)')
    c = configparser.ConfigParser(strict=False, interpolation=None)
    c.optionxform = str
    c.read(lib / 'patterns.ini', encoding='utf-8')
    return lib, c


def save_library(lib, c):
    # [Patterns] last, as the library writes it
    order = [s for s in c.sections() if s != 'Patterns'] + (['Patterns'] if c.has_section('Patterns') else [])
    lines = []
    for s in order:
        lines.append(f'[{s}]')
        lines += [f'{k}={v}' for k, v in c[s].items()]
    (lib / 'patterns.ini').write_text('\n'.join(lines) + '\n', encoding='utf-8')


def tile_of(name):
    return USER + re.sub(r'[^a-z0-9]+', '-', name.lower()).strip('-')


def add_tile(a, kind):
    if not re.fullmatch(r'[A-Za-z0-9][A-Za-z0-9 _-]{0,31}', a.name):
        fail('NAME: letters, digits, space, - and _, up to 32 characters')
    lib, c = library(a.lib)
    if c.has_section(a.name) and not c[a.name].get('Tile', '').startswith(USER):
        fail(f'{a.name!r} is a built-in name; pick another')
    maps = {k: grayscale(Path(a.maps) / f'{k}.png') for k in ('opacity', 'height', 'gloss')}
    if len({m.size for m in maps.values()}) > 1:
        fail(f'{a.maps}: the three maps differ in size')
    o = np.asarray(maps['opacity']).astype(int)
    if abs(o[0] - o[-1]).max() > 8 or abs(o[:, 0] - o[:, -1]).max() > 8:
        print(f'warning: {a.maps}/opacity.png: the first and last rows or columns differ; seams will show', file=sys.stderr)
    tile = tile_of(a.name) + ('' if kind == 'material' else '@motif')
    if kind == 'pattern':
        maps['opacity'] = Image.fromarray(motif(np.asarray(maps['opacity'])))
    for k, img in maps.items():
        for n in (2 ** i for i in range(3, 11)):
            write_map(lib / 'tiles' / tile / f'{k}_{n}.z', np.asarray(img.resize((n, n), Image.LANCZOS)))
    section = {'Kind': kind, 'Tile': tile, 'Around': str(a.repeat[0]), 'Height': str(float(a.repeat[1])), 'Shade': '0.25',
               'Relief': str(a.relief)}
    if kind == 'material':
        section.update(Denier=str(a.denier), Gloss=str(a.gloss))
    if c.has_section(a.name):
        c.remove_section(a.name)
    c[a.name] = section
    save_library(lib, c)
    print(f'{kind} {a.name!r} in {lib} (tile {tile}); choose it in the Stockings panel after the game starts again')


def remove(a):
    lib, c = library(a.lib)
    if not c.has_section(a.name):
        fail(f'{a.name!r} is not in {lib}')
    tile = c[a.name].get('Tile', '')
    if not tile.startswith(USER):
        fail(f'{a.name!r} is a built-in one; only yours (added with this kit) can be removed')
    c.remove_section(a.name)
    save_library(lib, c)
    folder = lib / 'tiles' / tile
    for f in folder.glob('*.z'):
        f.unlink()
    if folder.is_dir():
        folder.rmdir()
    print(f'removed {a.name!r}')


def costume_of(a):
    import re6_parts as P
    dx9 = Path(a.game) / 'nativePC' / 'arc' / 'DX9'
    if not dx9.is_dir():
        fail(f'{a.game}: no nativePC\\arc\\DX9 (the Resident Evil 6 folder)')
    table = P.costumes()
    if (a.character, a.costume) not in table:
        fail(f'{a.character} {a.costume}: no such costume (names as the Wardrobe tab and Wardrobe\\_parts have them)')
    return P.Costume(P.files_of(str(dx9)), table[(a.character, a.costume)])


def inspect(a):
    c = costume_of(a)
    print(f'{a.character} {a.costume}: skin maps (map, size, heights its models draw on it; the legs run up from 0)')
    for path in sorted(c.groups):
        base = path.split('\\')[-1].lower()
        if path not in c.textures or not base.endswith('_bm') or not any(w in base for w in ('skin', 'leg', 'arm', 'body')):
            continue
        ys = [q[1] for tris in c.groups[path].values() for _, _, pos in tris for q in pos]
        w, h = c.size(path)
        print(f'  {path}  {w}x{h}  heights {min(ys):.1f}..{max(ys):.1f}')
    print('Garments and their lowest heights (a thigh-high\'s top goes under the lowest garment above the legs: --hem):')
    for path in sorted(c.groups):
        base = path.split('\\')[-1].lower()
        if path in c.textures and base.endswith('_bm') and not any(w in base for w in ('skin', 'leg', 'arm', 'body', 'face', 'hair', 'eye')):
            ys = [q[1] for tris in c.groups[path].values() for _, _, pos in tris for q in pos]
            print(f'  {path.split(chr(92))[-1]}  {min(ys):.1f}..{max(ys):.1f}')


def add_costume(a):
    import re6_stockings as S
    c = costume_of(a)
    if a.texture not in c.groups or a.texture not in c.textures:
        fail(f'{a.texture}: not a map this costume\'s models draw (see inspect)')
    S.build(c, a.character, a.costume, dict(textures=[a.texture], hem=a.hem, below=a.below, ankle_from=a.ankle_from), Path(a.out))


def args():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    sub = p.add_subparsers(dest='cmd', required=True)
    for cmd, kind in (('add-base', 'material'), ('add-pattern', 'pattern')):
        s = sub.add_parser(cmd, help=f'add your maps as a {"fabric" if kind == "material" else "pattern"} to the library')
        s.add_argument('name')
        s.add_argument('--maps', required=True, help='folder with opacity.png, height.png, gloss.png')
        s.add_argument('--repeat', type=float, nargs=2, default=(6, 6.0), metavar=('AROUND', 'HEIGHT'),
                       help='tiles round the leg (a whole number) and the height of one tile in model units, about cm (default 6 6)')
        s.add_argument('--relief', type=float, default=0.02, help='height of the raised parts in model units (default 0.02)')
        s.add_argument('--denier', type=int, default=20, help='a fabric\'s usual denier (default 20)')
        s.add_argument('--gloss', type=float, default=1.0, help='a fabric\'s usual gloss, 0..2 (default 1)')
        s.add_argument('--lib', required=True, help='the library folder: the game\'s Wardrobe\\_stockings_lib')
        s.set_defaults(run=lambda a, kind=kind: add_tile(a, kind))
    s = sub.add_parser('remove', help='take one of your fabrics or patterns out of the library')
    s.add_argument('name')
    s.add_argument('--lib', required=True)
    s.set_defaults(run=remove)
    for cmd, run in (('inspect', inspect), ('add-costume', add_costume)):
        s = sub.add_parser(cmd, help='list a costume\'s skin maps' if cmd == 'inspect' else 'write stocking data for a costume\'s leg map')
        s.add_argument('character')
        s.add_argument('costume')
        s.add_argument('--game', required=True, help='the Resident Evil 6 folder')
        if cmd == 'add-costume':
            s.add_argument('--texture', required=True, help='the leg skin map, as inspect lists it')
            s.add_argument('--hem', type=float, required=True, help='the lowest garment edge above the legs (model units)')
            s.add_argument('--below', type=float, help='a map that also holds the arms or torso: the legs are under this height')
            s.add_argument('--ankle-from', type=float, help='look for the ankle above this height (high-heeled shoes)')
            s.add_argument('--out', required=True, help='the part data folder: Wardrobe\\_parts')
        s.set_defaults(run=run)
    a = p.parse_args()
    if getattr(a, 'repeat', None):
        if a.repeat[0] != int(a.repeat[0]) or a.repeat[0] < 1 or a.repeat[1] <= 0:
            p.error('--repeat: AROUND is a whole number of tiles, HEIGHT above 0')
        a.repeat = (int(a.repeat[0]), a.repeat[1])
    if getattr(a, 'gloss', None) is not None and not 0 <= a.gloss <= 2:
        p.error('--gloss: 0..2')
    if getattr(a, 'denier', None) is not None and not 5 <= a.denier <= 200:
        p.error('--denier: 5..200')
    return a


if __name__ == '__main__':
    a = args()
    a.run(a)

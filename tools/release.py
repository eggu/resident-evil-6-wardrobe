#!/usr/bin/env python3
"""Builds the release zips into dist/, each laid out from the game folder (unzip into the folder holding BH6.exe):

  RE6.Wardrobe-<version>.zip              the mod with its stockings: the ASI, the INI and Wardrobe\\, with the stocking
                                          maps the separately released outfits share (Wardrobe\\_skins)
  RE6.Wardrobe.NoStockings-<version>.zip  the mod alone (RE5 Wardrobe's NoStockings): without the stocking library
                                          (Wardrobe\\_stockings_lib), the costumes' stocking data (stockings.ini and its
                                          .coord/.crotch/.body maps, _skins' too) and the stocking sample
                                          presets (Wardrobe\\_presets\\*.samples.ini). The Stockings section then does
                                          not show (src/stockings_panel.cpp: no stocking data).

python3 build.py && python3 tools/release.py
Both zips hold only the mod's files (RE6.Wardrobe.asi, .ini and Wardrobe\\), not the rest of dist/, and no development
build (build.py --dev). They carry the READMEs and THIRD_PARTY_LICENSES.txt. The NoStockings zip is checked to hold no stocking file.
"""
import json
import re
import zipfile
from pathlib import Path

root = Path(__file__).resolve().parent.parent
dist = root / 'dist'
DOCS = ('README.md', 'README.ko.md', 'THIRD_PARTY_LICENSES.txt')


def stocking_file(rel: str) -> bool:
    low = rel.lower()
    return (low.startswith('wardrobe/_stockings_lib/') or low.endswith('/stockings.ini') or low.endswith('.samples.ini')
            or re.search(r'\.(coord|crotch|body)\.z$', low) is not None)


def files():
    for path in [dist / 'RE6.Wardrobe.asi', dist / 'RE6.Wardrobe.ini', *sorted((dist / 'Wardrobe').rglob('*'))]:
        rel = path.relative_to(dist).as_posix()
        if path.is_file() and '.DS_Store' not in rel:
            yield rel, path
    for name in DOCS:
        yield name, root / name


def write(name: str, keep) -> Path:
    out = dist / name
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
        for rel, path in files():
            if keep(rel):
                z.write(path, rel)
    return out


def main() -> None:
    version = re.search(r'kVersion = "RE6 Wardrobe ([^"]+)"', (root / 'src/main.cpp').read_text()).group(1)
    if not (dist / 'RE6.Wardrobe.asi').exists():
        raise SystemExit('dist/RE6.Wardrobe.asi is missing: run build.py first')
    if json.loads((root / 'build/build-report.json').read_text())['dev'] or b'DeveloperMode' in (dist / 'RE6.Wardrobe.ini').read_bytes():
        raise SystemExit('a development build: run build.py without --dev')
    full = write(f'RE6.Wardrobe-{version}.zip', lambda rel: True)
    lite = write(f'RE6.Wardrobe.NoStockings-{version}.zip', lambda rel: not stocking_file(rel))
    with zipfile.ZipFile(full) as z:  # the stocking maps the outfits share: their own zips leave them to this one
        for kind in ('coord', 'crotch', 'body'):
            assert any(re.fullmatch(rf'Wardrobe/_skins/[0-9a-f]{{8}}\.{kind}\.z', n) for n in z.namelist()), f'no shared {kind} map'
    with zipfile.ZipFile(lite) as z:
        left = [n for n in z.namelist() if stocking_file(n)]
        assert not left, left
        assert 'RE6.Wardrobe.asi' in z.namelist()
    for p in (full, lite):
        print(f'{p.name}: {p.stat().st_size / 1e6:.1f} MB, {len(zipfile.ZipFile(p).namelist())} files')


if __name__ == '__main__':
    main()

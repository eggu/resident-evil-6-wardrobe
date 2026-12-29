#!/usr/bin/env python3
"""Build dist/RE6.Wardrobe.asi (i686 MinGW) with the bundled MinHook and Dear ImGui, and run the host tests.

  python3 build.py [--dev]    --dev: with the Developer tab and the detailed log, never for a release (tools/release.py)
"""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import hashlib
import json
import shutil
import subprocess
import sys

root = Path(__file__).resolve().parent
dev = ['-DWARDROBE_DEV'] if '--dev' in sys.argv else []
prefix = '-ffile-prefix-map=' + str(root) + '=.'  # reproducible builds without the local checkout path
build = root / 'build'
build.mkdir(exist_ok=True)
dist = root / 'dist'
dist.mkdir(exist_ok=True)
def host_test(test):
    subprocess.run(['c++', '-std=c++17', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                    str(root / 'tests' / (test + '.cpp')), '-o', str(build / test)], check=True)
    subprocess.run([str(build / test)], check=True)


# independent of each other and of the ASI's objects: all in one pool, waited for before the link
pool = ThreadPoolExecutor(6)
checks = [pool.submit(host_test, t) for t in (['test_costumes', 'test_keys', 'test_arc', 'test_arc_link', 'test_parts', 'test_dxt', 'test_part_data', 'test_live', 'test_shader_pack', 'test_shader_merge', 'test_shader_key', 'test_shader_join', 'test_fallback_tone', 'test_outfit', 'test_stockings', 'test_wear', 'test_scene_cloth', 'test_wet', 'test_figure', 'test_fit', 'test_briefs', 'test_figures'])]
# the addresses, checked on the game's executables where there are any (src/resolve.h)
games = [Path.home() / 'Games/SteamLibrary/steamapps/common/Resident Evil 6/BH6.exe', *sorted((Path.home() / 'Downloads/DepotDownloader').glob('re6-*/BH6.exe'))]
def resolve_test():
    subprocess.run(['c++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', str(root / 'tests/test_resolve.cpp'), '-o', str(build / 'test_resolve')], check=True)
    subprocess.run([str(build / 'test_resolve'), *[str(g) for g in games if g.exists()]], check=True)


def host_tool(name):
    subprocess.run(['c++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-Werror', str(root / 'tools' / (name + '.cpp')), '-o', str(build / name)], check=True)


checks.append(pool.submit(resolve_test))
# the host tool (tools/parts_host.cpp) runs the same recolor on real archives
# and tools/outfit_host.cpp the outfit compose (compare with tools/re6_outfit_swap.py on the game's archives)
checks += [pool.submit(host_tool, t) for t in ('parts_host', 'outfit_host', 'figures_host')]
mini, imgui = root / 'vendor/minhook', root / 'vendor/imgui'
objects = []
for source in [mini / 'src/buffer.c', mini / 'src/hook.c', mini / 'src/trampoline.c', mini / 'src/hde/hde32.c']:
    out = build / (source.stem + '.o')
    subprocess.run(['i686-w64-mingw32-gcc', '-O2', prefix, '-c', '-I' + str(mini / 'include'), str(source), '-o', str(out)], check=True)
    objects.append(str(out))
sources = [root / 'src' / n for n in ['main.cpp', 'game.cpp', 'mods.cpp', 'parts.cpp', 'cache.cpp', 'linked.cpp', 'panel.cpp', 'wardrobe_tab.cpp', 'parts_panel.cpp', 'presets_panel.cpp', 'live.cpp', 'shader_synth.cpp', 'fallback_tone.cpp', 'outfit.cpp', 'wear.cpp', 'scene_cloth.cpp', 'tied_cloth.cpp', 'wet.cpp', 'figures.cpp', 'stockings_panel.cpp']] + [imgui / n for n in [
    'imgui.cpp', 'imgui_draw.cpp', 'imgui_tables.cpp', 'imgui_widgets.cpp', 'backends/imgui_impl_dx9.cpp', 'backends/imgui_impl_win32.cpp']]
asi = dist / 'RE6.Wardrobe.asi'
flags = ['-std=c++17', '-O2', prefix, *dev, '-Wall', '-Wextra', '-mstackrealign', '-msse2', '-mfpmath=sse',
         '-I' + str(imgui), '-I' + str(imgui / 'backends'), '-I' + str(mini / 'include')]


def compile_one(source):
    out = build / (source.stem + '.cpp.o')
    subprocess.run(['i686-w64-mingw32-g++', *flags, '-c', str(source), '-o', str(out)], check=True)
    return str(out)


compiled = list(pool.map(compile_one, sources))
for check in checks:
    check.result()  # a failed test stops here, before there is an ASI
subprocess.run(['i686-w64-mingw32-g++', '-shared', '-static', '-Wl,--no-insert-timestamp', '-Wl,--image-base,0x64e00000', *compiled, *objects,
                '-ld3d9', '-ldinput8', '-ldxguid', '-ldwmapi', '-limm32', '-lgdi32', '-o', str(asi)], check=True)
shutil.copy2(root / 'RE6.Wardrobe.ini', dist / 'RE6.Wardrobe.ini')
# the part data (tools/re6_parts.py output) and the women's own chests (tools/re6_skins.py's), shipped as Wardrobe\_parts and _skins beside the ASI
shutil.rmtree(dist / 'Wardrobe', ignore_errors=True)
shutil.copytree(root / 'data' / 'Wardrobe', dist / 'Wardrobe')
(build / 'build-report.json').write_text(json.dumps({'asi_sha256': hashlib.sha256(asi.read_bytes()).hexdigest(), 'dev': bool(dev)}, indent=2) + '\n')
print(asi)

"""Are the combinations the panel offers (kOutfitPairs in src/outfit.h) made byte for byte as at an earlier commit, the last release's?

nice uv run -q --no-project --with numpy,pillow python tools/re6_swap_same.py <game DX9 folder> <commit>    (after build.py; about 15 seconds)

What tools/re6_swap_check.py said of a pair then holds for one that is the same. Give it only those listed here as different.
The exit code is 1 when there are any."""
import hashlib, re, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import re6_swap_check as c
if len(sys.argv) != 3:
    sys.exit(__doc__)
dx9, commit = sys.argv[1:]
SHORT = {1: ('Usa', 'Asia'), 5: ('Europe', 'Monitor', 'Asia', 'Snow'), 6: ('A', 'B', 'Carla')}
NAME = {1: 'Helena', 5: 'Sherry', 6: 'Ada'}
name = lambda ch, i: c.arc_name(int(ch), NAME[int(ch)], {16: 'Omake00', 17: 'Omake01'}.get(int(i, 16)) or SHORT[int(ch)][int(i, 16)])
table = Path('src/outfit.h').read_text().split('kOutfitPairs[] = {')[1].split('};')[0]
pairs = [(name(a, b), name(d, e), '-' if cut.startswith('-') else cut) for a, b, d, e, cut in re.findall(r'\{(\d), (0x\w\w), (\d), (0x\w\w), (-?[\d.]+)f', table)]
def built(host, pair):
    with tempfile.TemporaryDirectory() as out:
        r = subprocess.run([host, dx9, pair[0] + '.arc', pair[1] + '.arc', pair[2], out], capture_output=True, text=True, stdin=subprocess.DEVNULL)
        assert not r.returncode, (pair, r.stderr[-200:])
        return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in sorted(Path(out).iterdir())}
with tempfile.TemporaryDirectory() as old, ThreadPoolExecutor(8) as pool:
    subprocess.run(f"git archive {commit} src tools | tar -x -C '{old}'", shell=True, check=True)
    subprocess.run(['c++', '-std=c++17', '-O2', f'{old}/tools/outfit_host.cpp', '-o', f'{old}/host'], check=True)
    was = list(pool.map(lambda p: built(f'{old}/host', p), pairs))
    now = list(pool.map(lambda p: built('build/outfit_host', p), pairs))
other = [(p[:2], [k for k in w.keys() | n.keys() if w.get(k) != n.get(k)]) for p, w, n in zip(pairs, was, now) if w != n]
print(len(pairs), 'pairs,', sum(map(len, now)), 'files,', len(pairs) - len(other), 'the same as', commit)
for (recv, donor), files in other:
    print(recv, donor, *files)
sys.exit(bool(other))

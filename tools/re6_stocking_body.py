"""Body stocking data for RE6 Wardrobe (RE5 Wardrobe's tools/stocking_body.py and stocking_hands.py for RE6): where each
texel of the skin map that holds the torso, the arms and the hands lies, for a stocking over the body (sleeveless or
with sleeves, a neckline) and gloves. Written beside the legs' data by tools/re6_stockings.py.

<map>.body.z: as the legs' coordinate map (u32 size, width, height, zlib of u16 planes, each row as differences) with
five planes: turn (1/65536 of a turn), length ((length + 64) * 256, 0 off the body), radius (1/64 unit), zone (0 the
arms and hands, 65535 the torso) and along (|x| less the armhole's, (along + 32) * 256).
  - turn: round the torso's vertical axis on the torso (0.5 at the front), round the arm's axis on the arms and hands
    (0.5 on top); the arm's axis a straight line fitted through its rings' middles (the model's T pose).
  - length: the height on the torso, and on the arms the armhole ring's height less the way out along the arm (RE5
    took the way over the surface from the neck's edge on the shoulders: RE6's body skin is in parts not joined to the
    neck, and a sleeve's arm is skin only past it).
  - along: the hands are past ArmLength (the wrist).
[Body] in stockings.ini: ArmX (the armhole's |x|), ArmLength (armhole to wrist), Pit (the armpit's length), Neck (the
neck's base at the front), Top (the neck's edge), NeckEdge (the neck opening's height,radius in 32 turns from the back), Navel, TorsoAround and ArmAround (their mean radius over the legs':
a pattern's repeats round them), and a Body=<map> <body map> <specular> <normal map> line.
"""
import numpy as np
from scipy import ndimage

NECK_X = 9.0       # the neck's edge: the body's top this near the middle
ARM_JOIN = 6.0     # the arm's length eases from the armhole's lengths to straight over this far out
RIM = 0.8          # the armhole's ring: texels this near it
NAVEL_BELOW_PIT = 24.0  # RE5's navel by default
PIT_BELOW_NECK = 6.0    # the armpit at least this far under the neck's base (Sherry and Ada: 6 to 8)
NECK_FRONT_X = 5.0      # RE5 kNeckX: the neck's base where the front is this far out
ARM_REACH = 2.5         # arm radii under the arm's axis: lower texels past ArmX are the torso's (hips, waist)
EDGE_BINS = 32          # NeckEdge: the neck opening's edge in this many bins round the torso


def rings(values, keys, step, lo, hi):
    """Mean of `values` per bin of `keys` (step wide) from lo to hi, smoothed; NaN where empty."""
    n = int(np.ceil((hi - lo) / step)) + 1
    b = np.clip(((keys - lo) / step).astype(int), 0, n - 1)
    total, count = np.bincount(b, values, n), np.bincount(b, None, n)
    mean = np.where(count > 0, total / np.maximum(count, 1), np.nan)
    good = ~np.isnan(mean)
    if good.sum() >= 2:
        mean = np.interp(np.arange(n), np.flatnonzero(good), mean[good])
    return lo + np.arange(n) * step, ndimage.uniform_filter1d(mean, 5, mode='nearest')


def landmarks(corners):
    """From the mesh's vertices: ArmX (where the body's cross-section in y grows past twice an arm's), the arm's axis
    (a line fitted through the middles of its rings) and the wrist (the arm's thinnest ring out past its middle). An
    arm may be skin only in part (a sleeve over the upper arm): its rings are where it is."""
    ax, y, z = np.abs(corners[:, 0]), corners[:, 1], corners[:, 2]
    top = ax.max()
    slices = np.arange(2.0, top, 0.5)
    rows = [(s, (ax >= s) & (ax < s + 0.5)) for s in slices]
    extent = np.array([np.ptp(y[m]) if m.sum() > 8 else np.nan for s, m in rows])
    arm = np.nanmedian(extent[slices > top * 0.45])
    shoulder = [s for s, e in zip(slices, extent) if s < top * 0.4 and not np.isnan(e) and e > 1.8 * arm]
    arm_x = max(shoulder) + 0.5 if shoulder else top * 0.2
    middles = [(s + 0.25, np.mean(y[m]), np.mean(z[m])) for s, m in rows if s > arm_x + 4 and m.sum() > 8]
    mx, my, mz = map(np.array, zip(*middles))
    cy, cz = np.polyfit(mx, my, 1), np.polyfit(mx, mz, 1)
    r = np.hypot(y - np.polyval(cy, ax), z - np.polyval(cz, ax))
    ring = [(s, np.median(r[m])) for s, m in rows if s > (arm_x + top) / 2 and s < top - 3 and m.sum() > 8]
    wrist = min(ring, key=lambda t: t[1])[0] + 0.25
    return arm_x, wrist, cy, cz


def neck_edge(corners, ys, tz, neck):
    """The neck opening (the body's open edge at the top, the head's mesh over it): its height and radius per turn
    (EDGE_BINS from the back), the highest point of the mesh's open edges near the middle in each bin, sampled along
    them (a halter's band keeps its distance from it all round, as RE5's neck_hem)."""
    tri = np.round(corners.reshape(-1, 3, 3) * 100).astype(np.int64)
    count = {}
    for t in tri:
        for a, b in ((0, 1), (1, 2), (2, 0)):
            k = (tuple(t[a]), tuple(t[b])) if tuple(t[a]) < tuple(t[b]) else (tuple(t[b]), tuple(t[a]))
            count[k] = count.get(k, 0) + 1
    ends = np.array([k for k, c in count.items() if c == 1], np.float64) / 100  # (n, 2, 3)
    f = np.linspace(0, 1, 9)[None, :, None]
    pts = (ends[:, :1] * (1 - f) + ends[:, 1:] * f).reshape(-1, 3)
    x, y, z = pts[:, 0], pts[:, 1], pts[:, 2]
    keep = (np.abs(x) < NECK_X + 3) & (y > neck - 8)
    x, y, z = x[keep], y[keep], z[keep]
    zc = z - np.interp(y, ys, tz)
    turn = ((np.arctan2(zc, x) - np.pi / 2) / (2 * np.pi) + 0.5) % 1.0
    bins = np.clip((turn * EDGE_BINS).astype(int), 0, EDGE_BINS - 1)
    edge = np.full((EDGE_BINS, 2), np.nan)
    for k in range(EDGE_BINS):
        m = bins == k
        if m.any():
            i = np.flatnonzero(m)[np.argmax(y[m])]
            edge[k] = y[i], np.hypot(x[i], zc[i])
    good = ~np.isnan(edge[:, 0])
    for col in (0, 1):
        edge[:, col] = np.interp(np.arange(EDGE_BINS), np.flatnonzero(good), edge[good, col], period=EDGE_BINS)
    return edge


def body_frame(corners):
    """Everything the coordinates need, from the body maps' mesh vertices together (the torso may be on one map and
    the arms or hands on another): the landmarks, the torso's axis (middle z per 2-unit ring), the arm's axis, the
    armhole ring's heights round it (16 bins of the arm's turn), the armpit, the neck's base, the radii."""
    arm_x, wrist, cy, cz = landmarks(corners)
    ax, y, z = np.abs(corners[:, 0]), corners[:, 1], corners[:, 2]
    torso, arm = ax <= arm_x, ax > arm_x
    ys, tz = rings(z[torso], y[torso], 2.0, y[torso].min(), y[torso].max())
    ay, az = np.polyval(cy, ax), np.polyval(cz, ax)
    arm_turn = (np.arctan2(z - az, y - ay) / (2 * np.pi) + 0.5) % 1.0
    rim = (ax > arm_x - RIM * 2) & (ax <= arm_x)
    bins = np.clip((arm_turn[rim] * 16).astype(int), 0, 15)
    profile = np.array([np.median(y[rim][bins == k]) if (bins == k).any() else np.nan for k in range(16)])
    good = ~np.isnan(profile)
    profile = np.interp(np.arange(16), np.flatnonzero(good), profile[good], period=16) if good.any() else np.full(16, y[torso].max())
    arm_r = float(np.median(np.hypot(y - ay, z - az)[(ax > arm_x + 4) & (ax < wrist - 1)]))  # past the shoulder (hips reach the armhole's |x|)
    pit = float(np.polyval(cy, arm_x) - 1.5 * arm_r)  # under the arm's axis at the armhole (a sleeve's arm has no ring)
    turn = ((np.arctan2(z - np.interp(y, ys, tz), corners[:, 0]) - np.pi / 2) / (2 * np.pi) + 0.5) % 1.0
    front = torso & (ax < NECK_FRONT_X + 0.4) & (np.abs(turn - 0.5) * 2 < 0.2)
    top = y[ax < NECK_X].max()
    neck = float(np.percentile(y[front], 99)) if front.any() else top - 4
    pit = min(pit, neck - PIT_BELOW_NECK)  # an arm skin only at the hand (Carla's) fits an axis too high at the shoulder
    edge = neck_edge(corners, ys, tz, neck)
    torso_r = float(np.median(np.hypot(corners[:, 0], z - np.interp(y, ys, tz))[torso & (y < pit) & (y > pit - 30)]))
    return dict(arm_x=arm_x, wrist=wrist, cy=cy, cz=cz, ys=ys, tz=tz, profile=profile, arm_r=arm_r, pit=pit, top=top, neck=neck,
                torso_r=torso_r, edge=edge)


def coordinates(f, pos):
    """turn, length, radius, torso (bool) and along of texel positions (h, w, 3) in frame f."""
    x, y, z = pos[..., 0], pos[..., 1], pos[..., 2]
    ax = np.abs(x)
    tzy = np.interp(y, f['ys'], f['tz'])
    ay, az = np.polyval(f['cy'], ax), np.polyval(f['cz'], ax)
    # out past the armhole and no lower than the armpit: the hips and the waist's sides reach past ArmX too
    arm = (ax > f['arm_x']) & (y > np.minimum(f['pit'], ay - ARM_REACH * f['arm_r']))
    arm_turn = (np.arctan2(z - az, y - ay) / (2 * np.pi) + 0.5) % 1.0
    turn = np.where(arm, arm_turn, ((np.arctan2(z - tzy, x) - np.pi / 2) / (2 * np.pi) + 0.5) % 1.0)
    radius = np.maximum(np.where(arm, np.hypot(y - ay, z - az), np.hypot(x, z - tzy)), 1.0)
    along = ax - f['arm_x']
    inside, base = f['profile'][np.clip((arm_turn * 16).astype(int), 0, 15)], f['profile'][0]
    length = np.where(arm, base - along + (inside - base) * np.clip(1 - along / ARM_JOIN, 0, 1), y)
    return turn, length, radius, ~arm, along


def build(c, paths, model, legs_radius, folder, above=None):
    """The body maps for skin maps `paths` of the body model (their triangles above `above` when given: a map that
    also holds the legs); returns the [Body] lines and a Body= line per map."""
    import struct
    import zlib
    import re6_stockings as S
    tris = {p: [t for t in S.triangles(c.groups[p], None, model) if above is None or t[0][:, 1].mean() > above] for p in paths}
    f = body_frame(np.concatenate([q for p in paths for q, _ in tris[p]]))
    rows, texel = [], 0.0
    for path in paths:
        w, h = c.size(path)
        pos, on, _ = S.positions(tris[path], w, h)
        turn, length, radius, torso, along = coordinates(f, pos)
        if not texel and (on & torso).sum() > 100:
            texel = S.texel_size(length, on & torso)
        t = np.where(on, np.round(turn * 65536) % 65536, 0).astype(np.uint16)
        v = np.where(on, np.clip(np.round((length + 64) * 256), 1, 65535), 0).astype(np.uint16)
        r = np.where(on, np.clip(np.round(radius * 64), 0, 65535), 0).astype(np.uint16)
        zone = np.where(on & torso, 65535, 0).astype(np.uint16)
        a = np.where(on, np.clip(np.round((along + 32) * 256), 1, 65535), 0).astype(np.uint16)
        delta = lambda q: np.diff(q.astype(np.int64), axis=1, prepend=0).astype(np.uint16)  # noqa: E731
        name = path.split('\\')[-1] + '.body.z'
        (folder / name).write_bytes(struct.pack('<3I', w * h * 10, w, h) + zlib.compress(b''.join(delta(q).tobytes() for q in (t, v, r, zone, a)), 9))
        maps = [m if m in c.textures else '-' for m in (path[:-3] + '_MM', path[:-3] + '_NM')]
        rows.append(f'Body={path} {name} ' + ' '.join(maps))
        print(f'  body: {name} {w}x{h}, {on.mean() * 100:.1f}% of the texels')
    print(f'  body: armhole |x| {f["arm_x"]:.1f}, wrist {f["wrist"]:.1f}, armpit y {f["pit"]:.1f}, neck {f["neck"]:.1f}, '
          f'torso radius {f["torso_r"]:.1f}, arm {f["arm_r"]:.1f}')
    return ['[Body]', 'ArmX=%.2f' % f['arm_x'], 'ArmLength=%.2f' % (f['wrist'] - f['arm_x']), 'Pit=%.2f' % f['pit'], 'Neck=%.2f' % f['neck'],
            'Top=%.2f' % f['top'], 'Navel=%.2f' % (f['pit'] - NAVEL_BELOW_PIT), 'TorsoAround=%.3f' % (f['torso_r'] / legs_radius),
            'ArmAround=%.3f' % (f['arm_r'] / legs_radius), 'BodyTexel=%.5f' % (texel or 0.04),
            'NeckEdge=' + ';'.join('%.2f,%.2f' % (h, r) for h, r in f['edge'])] + rows

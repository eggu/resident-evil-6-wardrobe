"""Reading RE6 archives, models (MOD 0xd3) and materials (MRL 0x21) for the part data tools.

MOD 0xd3: header u16 version, bones, meshes, materials; u32 vertices, indices, ...; offsets at 0x24.. (bones, groups,
material name hashes, meshes, vertex buffer, index buffer). A mesh row is 48 bytes: u16 vertex count at +2; u32 at +4
= lod mask << 24 | material << 12 | id; stride byte at +10; u32 base vertex, vertex buffer offset, format, first index,
index count at +12. Indices are u16 triangle lists counted from the vertex buffer offset. UVs are half2 at a per-format
offset (UV_AT). Positions are u16 x3 from the model's box corner (0x50) at one scale for all three axes: the largest
value on each axis reaches the box's far corner (0x60), so the scale is the box over those values (about 0.0069 units a
step on the player bodies; reading 32767 as the far corner made the bodies flat in z and short). MRL 0x21: u32 material count, texture count, offsets; 76-byte texture rows (type, path at +12), 60-byte
material rows (name hash at +4, parameter offset at +0x34); parameters are 12 bytes, kind 3 = a texture (1-based).
"""
import struct
import zlib

TEX_TYPE, MOD_TYPE, MRL_TYPE = 0x241f5deb, 0x58a15856, 0x2749c8a8
# vertex format -> byte offset of the first half2 UV (found from the data: every value in 0..1 over the whole mesh)
UV_AT = {0xc31f201c: 16, 0x14d40020: 20, 0x64593023: 20, 0xa8fab018: 16, 0xd877801b: 16}


def arc_entries(path):
    d = open(path, 'rb').read()
    if d[:4] != b'ARC\0':
        return []
    n = struct.unpack_from('<H', d, 6)[0]
    out = []
    for i in range(n):
        o = 8 + i * 80
        name = d[o:o + 64].split(b'\0')[0].decode('latin1')
        t, packed, size, off = struct.unpack_from('<IIII', d, o + 64)
        out.append((name, t, d, off, packed, size & 0x1fffffff))
    return out


def arc_data(e):
    return zlib.decompress(e[2][e[3]:e[3] + e[4]])


class Mesh:
    pass


def position_scale(d):
    """Model units per position step: the box over the largest value on each axis (the middle of the three, which
    agree) of the meshes with UVs."""
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    count, mesh_at, vb = h[3], h[14], h[15]
    top = [1, 1, 1]
    for i in range(count):
        o = mesh_at + i * 48
        nv, stride = struct.unpack_from('<H', d, o + 2)[0], d[o + 10]
        off, fmt = struct.unpack_from('<II', d, o + 16)
        if fmt in UV_AT:
            for k in range(nv):
                q = struct.unpack_from('<3h', d, vb + off + k * stride)
                top = [max(top[a], q[a]) for a in range(3)]
    lo, hi = struct.unpack_from('<3f', d, 0x50), struct.unpack_from('<3f', d, 0x60)
    return sorted((hi[a] - lo[a]) / top[a] for a in range(3))[1]


def mod_meshes(d):
    """LOD0 meshes with UVs: material index, id, triangles as (uv, uv, uv)."""
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    if h[0] != b'MOD\0' or h[1] != 0xd3:
        raise ValueError('not MOD 0xd3')
    count, mesh_at, vb, ib = h[3], h[14], h[15], h[16]
    lo, scale = struct.unpack_from('<3f', d, 0x50), position_scale(d)
    out = []
    for i in range(count):
        o = mesh_at + i * 48
        nv = struct.unpack_from('<H', d, o + 2)[0]
        word = struct.unpack_from('<I', d, o + 4)[0]
        stride = d[o + 10]
        base, off, fmt, first, n = struct.unpack_from('<IIIII', d, o + 12)
        if not (word >> 24) & 1 or fmt not in UV_AT:
            continue
        m = Mesh()
        m.index, m.material, m.id, m.fmt = i, (word >> 12) & 0xfff, word & 0xfff, fmt
        idx = struct.unpack_from('<%dH' % n, d, ib + first * 2)
        at = vb + off + UV_AT[fmt]
        uv, pos = {}, {}
        for k in set(idx):
            uv[k] = struct.unpack_from('<ee', d, at + k * stride)
            q = struct.unpack_from('<3h', d, vb + off + k * stride)
            pos[k] = tuple(lo[a] + q[a] * scale for a in range(3))
        m.triangles = [(uv[idx[t]], uv[idx[t + 1]], uv[idx[t + 2]]) for t in range(0, n - 2, 3)]
        m.positions = [(pos[idx[t]], pos[idx[t + 1]], pos[idx[t + 2]]) for t in range(0, n - 2, 3)]
        out.append(m)
    return out


def mod_material_hashes(d):
    h = struct.unpack_from('<4sHHHHIIIIIIIIIIII', d, 0)
    return list(struct.unpack_from('<%dI' % h[4], d, h[13]))


def mrl_materials(d):
    """name hash -> texture paths the material uses (in parameter order)."""
    if d[:4] != b'MRL\0':
        return {}
    mats, texs, _, tex_at, mat_at = struct.unpack_from('<IIIII', d, 8)
    paths = [d[tex_at + i * 76 + 12:tex_at + i * 76 + 76].split(b'\0')[0].decode('latin1') for i in range(texs)]
    rows = [struct.unpack_from('<15I', d, mat_at + i * 60) for i in range(mats)]
    starts = sorted(r[13] for r in rows)
    out = {}
    for r in rows:
        start = r[13]
        end = next((s for s in starts if s > start), len(d))
        used = []
        for p in range(start, end - 11, 12):
            info, value, _ = struct.unpack_from('<III', d, p)
            if (info >> 8) & 0xff != 0xcd:  # past the parameter rows (constant data follows)
                break
            if info & 0xf == 3 and 0 < value <= texs:
                used.append(paths[value - 1])
        out[r[1]] = used
    return out

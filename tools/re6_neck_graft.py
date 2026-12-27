"""Graft the receiver body's neck skin into the donor body, for a swapped body whose costume kept its lower neck in the
head (Ada EX1) worn under a head whose lower neck belongs to its own body (Sherry EX1, Helena EX1).

All female bodies share one skeleton, so the receiver's neck triangles keep their skin weights: positions are
re-quantized into the donor model's box, bone indices are mapped by bone id. The neck gets its own copy of the
receiver's skin material under a new name hash (the stock skin materials of different characters share a name hash),
with the texture rows it needs; the material and texture tables move to the end of the MRL so every existing
parameter block and animation block keeps its offset.

MOD 0xd3 layout used here (BH6.exe 1.0.6 player models): header u16 meshes +8, materials +10; u32 vertices +0xc,
indices +0x10, triangles +0x14, vertex bytes +0x18; offsets +0x24 bones, +0x28 groups, +0x2c material hashes, +0x30
mesh rows (48 bytes), +0x34 vertex buffer, +0x38 index buffer, +0x3c end of the index buffer (after padding to 4 bytes; 4 zero bytes follow).
After the mesh rows: u32 box count and 144-byte boxes (u32 bone index first), handed out to the meshes in order, row
byte +37 each: one per bone the mesh's vertices weight, in bone order. Row: u16 kind +0 (0xfdf7 drawn, 0xe6c8 hidden shell), vertex count +2, lod mask << 24 | material << 12
| group id +4 (an id of the group table at +0x28), stride +10, base +12, vertex offset +16, format +20, first index +24, index count +28, box count +37, u16 serial +38 (1..meshes), index min/max +40/+42.
Indices are triangle lists counted from the vertex offset. Position u16 x3 at +0 scaled by the first inverse bind
matrix's diagonal / 32767 from the box minimum; skin vertices (0x14d40020, 0x64593023) hold weight 0 in pos.w, bone
indices at +16, weights 1-2 as halfs at +24/+26.
"""
import math
import struct
import zlib

SKIN_FORMATS = (0x14d40020, 0x64593023)
DRAWN = 0xfdf7
NECK_AXIS = (0.0, -1.0)  # x, z
ROW, BOX = 48, 144


class Mod:
    def __init__(self, d):
        self.d = d
        (self.meshes, self.materials) = struct.unpack_from('<HH', d, 8)
        (self.nverts, self.nidx, self.ntris, self.vbsize) = struct.unpack_from('<4I', d, 0xc)
        (self.bones_at, self.groups_at, self.mats_at, self.rows_at, self.vb, self.ib, self.ib_end) = struct.unpack_from('<7I', d, 0x24)
        nb = struct.unpack_from('<H', d, 6)[0]
        self.bone_ids = [d[self.bones_at + i * 24] for i in range(nb)]
        self.lo = struct.unpack_from('<3f', d, 0x50)
        self.scale = struct.unpack_from('<f', d, self.bones_at + 88 * nb)[0] / 32767.0
        self.boxes_at = self.rows_at + self.meshes * ROW
        self.box_count = struct.unpack_from('<I', d, self.boxes_at)[0]
        if self.boxes_at + 4 + self.box_count * BOX != self.vb or (self.ib + self.nidx * 2 + 3) & ~3 != self.ib_end:
            raise ValueError('unexpected MOD layout')

    def row(self, i):
        return self.d[self.rows_at + i * ROW:self.rows_at + (i + 1) * ROW]

    def boxes_of(self, i):
        start = sum(self.d[self.rows_at + j * ROW + 37] for j in range(i))
        n = self.d[self.rows_at + i * ROW + 37]
        at = self.boxes_at + 4 + start * BOX
        return [self.d[at + k * BOX:at + (k + 1) * BOX] for k in range(n)]

    def material_hashes(self):
        return list(struct.unpack_from('<%dI' % self.materials, self.d, self.mats_at))

    def build(self, new_hashes=(), new_meshes=()):
        """The model with materials (name hashes) and meshes appended: (row bytes, boxes, vertex bytes, u16 indices)
        each, the row's offsets and counts filled in here. Nothing appended gives the same bytes."""
        d = self.d
        hashes = d[self.mats_at:self.rows_at] + b''.join(struct.pack('<I', h) for h in new_hashes)
        rows = bytearray(d[self.rows_at:self.boxes_at])
        boxes = bytearray(d[self.boxes_at + 4:self.vb])
        vb = bytearray(d[self.vb:self.ib])
        ib = bytearray(d[self.ib:self.ib + self.nidx * 2])
        nverts, nidx = self.nverts, self.nidx
        for row, mesh_boxes, verts, indices in new_meshes:
            r = bytearray(row)
            stride = r[10]
            count = len(verts) // stride
            if count > 65535:
                raise ValueError(f'{count} vertices in a mesh, {count - 65535} too many')
            struct.pack_into('<H', r, 2, count)
            struct.pack_into('<IIII', r, 12, 0, len(vb), struct.unpack_from('<I', r, 20)[0], len(ib) // 2)
            struct.pack_into('<I', r, 28, len(indices))
            struct.pack_into('<HH', r, 40, min(indices), max(indices))
            r[37] = len(mesh_boxes)
            struct.pack_into('<H', r, 38, len(rows) // ROW + 1)  # every row's serial number, 1-based and unique
            struct.pack_into('<I', r, 4, struct.unpack_from('<I', r, 4)[0] & ~0xfff)  # group 0: every model has it
            rows += r
            boxes += b''.join(mesh_boxes)
            vb += verts
            ib += struct.pack('<%dH' % len(indices), *indices)
            nverts, nidx = nverts + count, nidx + len(indices)
        head = bytearray(d[:self.mats_at])
        mats_at = self.mats_at
        rows_at = mats_at + len(hashes)
        boxes_at = rows_at + len(rows)
        vb_at = boxes_at + 4 + len(boxes)
        ib_at = vb_at + len(vb)
        ib += b'\0' * (-len(ib) % 4)  # the index buffer ends on 4 bytes
        struct.pack_into('<HH', head, 8, len(rows) // ROW, len(hashes) // 4)
        struct.pack_into('<4I', head, 0xc, nverts, nidx, self.ntris + (nidx - self.nidx) // 3, len(vb))
        struct.pack_into('<5I', head, 0x2c, mats_at, rows_at, vb_at, ib_at, ib_at + len(ib))
        tail = d[self.ib_end:]
        return bytes(head + hashes + rows + struct.pack('<I', len(boxes) // BOX) + boxes + vb + ib + tail)


MRL_NUMBERS = 0x7b2c214c  # the row of a material that says where its numbers are: how strong its detail map is and how often repeated [8:10], its specular color and power [36:40]


def mrl_rows(block):
    """(where it is, what it is, its kind, its value) of each row of a material's parameters."""
    for p in range(0, len(block) - 11, 12):
        info, value, what = struct.unpack_from('<III', block, p)
        if (info >> 8) & 0xff != 0xcd:
            return
        yield p, what, info & 0xf, value


def mrl_add_material(d, row, block, textures, name_hash):
    """The MRL with one material appended: `row` (60 bytes) and its parameter `block` from another MRL, its texture
    references (1-based, kind 3 rows) remapped onto this MRL's texture paths (`textures`: old 1-based index -> 76-byte
    texture row), new rows appended to the texture table. Tables move to the end of the file."""
    mats, texs = struct.unpack_from('<II', d, 8)
    tex_at, mat_at = struct.unpack_from('<II', d, 20)
    tex_rows = [d[tex_at + i * 76:tex_at + (i + 1) * 76] for i in range(texs)]
    paths = [r[12:].split(b'\0')[0].lower() for r in tex_rows]
    block = bytearray(block)
    p = 0
    while p + 12 <= len(block):
        info, value = struct.unpack_from('<II', block, p)
        if (info >> 8) & 0xff != 0xcd:
            break
        if info & 0xf == 3 and value:
            src = textures[value]
            path = src[12:].split(b'\0')[0].lower()
            if path not in paths:
                tex_rows.append(src)
                paths.append(path)
            struct.pack_into('<I', block, p + 4, paths.index(path) + 1)
        p += 12
    out = bytearray(d)
    out += b'\0' * (-len(out) % 16)
    block_at = len(out)
    out += block
    out += b'\0' * (-len(out) % 16)
    new_tex_at = len(out)
    out += b''.join(tex_rows)
    new_mat_at = len(out)
    out += d[mat_at:mat_at + mats * 60]
    r = bytearray(row)
    struct.pack_into('<I', r, 4, name_hash)
    struct.pack_into('<III', r, 48, 0, block_at, 0)  # no animation block
    out += r
    struct.pack_into('<II', out, 8, mats + 1, len(tex_rows))
    struct.pack_into('<II', out, 20, new_tex_at, new_mat_at)
    return bytes(out)


def mrl_material(d, name_hash):
    """(row, parameter block, texture rows by 1-based index) of the material with this name hash."""
    mats, texs = struct.unpack_from('<II', d, 8)
    tex_at, mat_at = struct.unpack_from('<II', d, 20)
    for i in range(mats):
        row = d[mat_at + i * 60:mat_at + (i + 1) * 60]
        if struct.unpack_from('<I', row, 4)[0] == name_hash:
            size, at = struct.unpack_from('<I', row, 8)[0], struct.unpack_from('<I', row, 52)[0]
            return row, d[at:at + size], {k + 1: d[tex_at + k * 76:tex_at + (k + 1) * 76] for k in range(texs)}
    raise KeyError('material %08x' % name_hash)


def mrl_set_material(d, name_hash, block, textures):
    """The MRL with these parameters for that material, no longer than they were; `textures` as mrl_material gives them, new ones after the others."""
    texs, (tex_at,) = struct.unpack_from('<I', d, 12)[0], struct.unpack_from('<I', d, 20)
    row, old, _ = mrl_material(d, name_hash)
    if len(block) != len(old):
        raise ValueError(f'{len(block)} bytes of parameters for {len(old)}')
    at, more = struct.unpack_from('<I', row, 52)[0], [textures[k] for k in range(texs + 1, len(textures) + 1)]
    out = bytearray(d)
    out[at:at + len(block)] = block
    if more:  # the table moves to the end of the file, where it can grow
        out += b'\0' * (-len(out) % 16)
        struct.pack_into('<I', out, 12, texs + len(more))
        struct.pack_into('<I', out, 20, len(out))
        out += d[tex_at:tex_at + texs * 76] + b''.join(more)
    return bytes(out)


def neck_meshes(src, donor, skin_materials, y_min, radius):
    """The receiver's drawn skin-format meshes of these materials cut to whole triangles inside the neck column
    (every corner at y >= y_min and within `radius` of the neck axis), rebuilt for the donor model: (material, row, boxes,
    vertex bytes, indices) after the receiver's material index."""
    d = src.d
    id_to_donor = {b: i for i, b in enumerate(donor.bone_ids)}
    out = []
    for i in range(src.meshes):
        row = src.row(i)
        kind = struct.unpack_from('<H', row, 0)[0]
        word = struct.unpack_from('<I', row, 4)[0]
        stride = row[10]
        _base, off, fmt, first, n = struct.unpack_from('<IIIII', row, 12)
        if kind != DRAWN or not (word >> 24) & 1 or fmt not in SKIN_FORMATS or (word >> 12) & 0xfff not in skin_materials:
            continue
        idx = struct.unpack_from('<%dH' % n, d, src.ib + first * 2)

        def pos(k):
            q = struct.unpack_from('<3H', d, src.vb + off + k * stride)
            return [src.lo[a] + q[a] * src.scale for a in range(3)]
        keep = []
        for t in range(0, n - 2, 3):
            tri = idx[t:t + 3]
            ps = [pos(k) for k in tri]
            if all(p[1] >= y_min and math.hypot(p[0] - NECK_AXIS[0], p[2] - NECK_AXIS[1]) < radius for p in ps):
                keep.append(tri)
        if not keep:
            continue
        order = sorted({k for tri in keep for k in tri})
        local = {k: j for j, k in enumerate(order)}
        verts = bytearray()
        used = set()  # source bone indices with weight
        for k in order:
            v = bytearray(d[src.vb + off + k * stride:src.vb + off + (k + 1) * stride])
            p = pos(k)
            for a in range(3):
                q = round((p[a] - donor.lo[a]) / donor.scale)
                if not 0 <= q <= 0xffff:
                    raise ValueError('neck vertex outside the donor box')
                struct.pack_into('<H', v, a * 2, q)
            w = [struct.unpack_from('<H', v, 6)[0] / 32767.0, *struct.unpack_from('<ee', v, 24)]
            w.append(1 - sum(w))
            for j in range(4):
                bone = src.bone_ids[v[16 + j]]
                if w[j] > 0.001:
                    if bone not in id_to_donor:
                        raise ValueError('bone %d missing in the donor' % bone)
                    used.add(v[16 + j])
                v[16 + j] = id_to_donor.get(bone, id_to_donor[2])  # weightless slots: any bone the donor has
            verts += v
        # a mesh's boxes are the bones its vertices use, in bone order (checked on every body mesh read here)
        source_boxes = {struct.unpack_from('<I', b, 0)[0]: b for b in src.boxes_of(i)}
        boxes = []
        for b in sorted(used, key=lambda b: id_to_donor[src.bone_ids[b]]):
            box = bytearray(source_boxes[b])
            struct.pack_into('<I', box, 0, id_to_donor[src.bone_ids[b]])
            boxes.append(bytes(box))
        out.append(((word >> 12) & 0xfff, bytes(row), boxes, bytes(verts), [local[k] for tri in keep for k in tri]))
    return out


def graft(donor_mod, donor_mrls, recv_mod, recv_mrl, skin_word='skin', y_min=136.0, radius=8.5, skin_mrl=None):
    """(donor MOD with the receiver's neck, the donor MRLs (name -> bytes) each with the neck materials, triangles
    grafted, the skin material indices of the result: the neck's and the donor's own skin by color map). The neck is drawn at every LOD."""
    from re6_model import mrl_materials
    donor, src = Mod(donor_mod), Mod(recv_mod)
    names = mrl_materials(recv_mrl)
    hashes = src.material_hashes()
    skin = {i for i, h in enumerate(hashes) if skin_word in main_map_of(names, h)}
    meshes = neck_meshes(src, donor, skin, y_min, radius)
    if not meshes:
        raise ValueError('no neck skin found')
    used = sorted({m for m, *_ in meshes})
    new_hash = {m: zlib.crc32(b'wardrobe_neck_%08x' % hashes[m]) & 0xffffffff for m in used}
    index_of = {m: donor.materials + k for k, m in enumerate(used)}
    rows = []
    for m, row, boxes, verts, indices in meshes:
        r = bytearray(row)
        word = struct.unpack_from('<I', r, 4)[0]
        struct.pack_into('<I', r, 4, 0xff << 24 | index_of[m] << 12 | (word & 0xfff))
        rows.append((bytes(r), boxes, verts, indices))
    mod = donor.build([new_hash[m] for m in used], rows)
    mrls = {}
    for name, d in donor_mrls.items():
        for m in used:
            row, block, textures = mrl_material(recv_mrl, hashes[m])
            d = mrl_add_material(d, row, block, textures, new_hash[m])
        mrls[name] = d
    dnames = mrl_materials(skin_mrl if skin_mrl is not None else next(iter(donor_mrls.values())))  # the donor's skin by color map
    keep = set(index_of.values()) | {i for i, h in enumerate(donor.material_hashes())
                                     if any(w in main_map_of(dnames, h) for w in SKIN_MAPS)}
    return mod, mrls, sum(len(i) // 3 for *_, i in rows), keep


SKIN_MAPS = ('skin', '_arm', '_hand')  # color map names of the donor's own skin, which the collar push leaves alone


def main_map_of(names, h):
    """The first color map of a material that is not the shared blood overlay (file name, lower case)."""
    return next((t.lower().split('\\')[-1] for t in names.get(h, []) if t.lower().endswith('_bm') and 'blood' not in t.lower()), '')
SECTORS, Y_STEP = 32, 1.0


def positions(m, materials=None):
    """{vertex byte address: (material, x, y, z)} of every mesh (each vertex once), optionally only some materials."""
    out = {}
    for i in range(m.meshes):
        row = m.row(i)
        material = (struct.unpack_from('<I', row, 4)[0] >> 12) & 0xfff
        if materials is not None and material not in materials:
            continue
        stride = row[10]
        _b, off, _f, first, n = struct.unpack_from('<IIIII', row, 12)
        for k in set(struct.unpack_from('<%dH' % n, m.d, m.ib + first * 2)):
            at = m.vb + off + k * stride
            if at not in out:
                q = struct.unpack_from('<3H', m.d, at)
                out[at] = (material,) + tuple(m.lo[a] + q[a] * m.scale for a in range(3))
    return out


def _bin(x, y, z):
    a = math.atan2(x - NECK_AXIS[0], z - NECK_AXIS[1])
    return int((a + math.pi) / (2 * math.pi) * SECTORS) % SECTORS, int(math.floor(y / Y_STEP))


def clear_collar(mod_bytes, neck, keep, margin=0.8, y_range=(138.0, 156.0), reach=12.0, layer=1.5):
    """The model with everything but the `keep` materials pushed away from the neck axis where the receiver's neck
    (`neck`: points) would come within `margin` of it, so a collar made for a slimmer neck sits around this one. Per
    direction and height, clothing within `layer` of the innermost surface (the collar's own thickness) moves out by the
    shortfall; anything further out (shoulders, the dress front) stays. Returns (bytes, largest move)."""
    m = Mod(mod_bytes)
    need, inner = {}, {}
    for x, y, z in neck:
        r = math.hypot(x - NECK_AXIS[0], z - NECK_AXIS[1])
        if y_range[0] <= y <= y_range[1] and r < reach:
            b = _bin(x, y, z)
            need[b] = max(need.get(b, 0.0), r + margin)
    cloth = {at: p for at, p in positions(m).items()
             if p[0] not in keep and y_range[0] <= p[2] <= y_range[1] and math.hypot(p[1] - NECK_AXIS[0], p[3] - NECK_AXIS[1]) < reach}
    for at, (_m, x, y, z) in cloth.items():
        b = _bin(x, y, z)
        inner[b] = min(inner.get(b, 1e9), math.hypot(x - NECK_AXIS[0], z - NECK_AXIS[1]))
    raw = {b: max(0.0, need[b] - inner[b]) for b in inner if b in need}
    # spread each push to the neighboring directions and heights so the collar bends instead of tearing
    push = {}
    for (sec, yb) in inner:
        near = [raw.get(((sec + ds) % SECTORS, yb + dy), 0.0) for ds in (-1, 0, 1) for dy in (-2, -1, 0, 1, 2)]
        push[(sec, yb)] = max(near)
    d = bytearray(mod_bytes)
    moved = 0.0
    for at, (_m, x, y, z) in cloth.items():
        b = _bin(x, y, z)
        delta = push.get(b, 0.0)
        r = math.hypot(x - NECK_AXIS[0], z - NECK_AXIS[1])
        if not delta or r - inner[b] > layer:
            continue
        f = (r + delta) / r
        nx, nz = NECK_AXIS[0] + (x - NECK_AXIS[0]) * f, NECK_AXIS[1] + (z - NECK_AXIS[1]) * f
        for a, v in ((0, nx), (2, nz)):
            q = round((v - m.lo[a]) / m.scale)
            if not 0 <= q <= 0xffff:
                raise ValueError('collar pushed outside the model box')
            struct.pack_into('<H', d, at + a * 2, q)
        moved = max(moved, delta)
    return bytes(d), moved


def neck_points(head_mod, head_mrl, body_mod, body_materials):
    """Bind-pose points of the receiver's neck: its head's face skin and the grafted neck in the body."""
    from re6_model import mrl_materials
    head = Mod(head_mod)
    names = mrl_materials(head_mrl)
    face = {i for i, h in enumerate(head.material_hashes())
            if any(t.lower().endswith('_bm') and 'face' in t.lower().split('\\')[-1] for t in names.get(h, []))}
    pts = [p[1:] for p in positions(head, face).values()]
    pts += [p[1:] for p in positions(Mod(body_mod), body_materials).values()]
    return pts


def self_check(mod_bytes):
    """Rebuilding a model with nothing appended gives the same bytes."""
    assert Mod(mod_bytes).build() == mod_bytes


if __name__ == '__main__':
    # Self-check: every player model in a DX9 folder rebuilds to the same bytes.
    import os
    import sys
    from re6_model import MOD_TYPE, arc_data, arc_entries
    if len(sys.argv) != 2:
        sys.exit('python3 tools/re6_neck_graft.py <game nativePC\\arc\\DX9 folder>')
    count = 0
    for f in sorted(os.listdir(sys.argv[1])):
        if f.lower().startswith('upl0') and f.lower().endswith('.arc'):
            for e in arc_entries(os.path.join(sys.argv[1], f)):
                if e[1] == MOD_TYPE and '\\model\\pl' in e[0]:
                    self_check(arc_data(e))
                    count += 1
    print('%d models rebuild byte for byte' % count)

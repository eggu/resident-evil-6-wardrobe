// Wardrobe garment ARC: one WGR1 record set, never a redirect target. Each record
// references a vertex of the equipped mesh for the weights and supplies new geometry.
#pragma once
#include "arc.h"
#include "outfit_model.h"

namespace garment {
using Bytes = std::vector<uint8_t>;
inline uint32_t checksum(const Bytes &d) {
    uint32_t a = 1, b = 0;
    for (uint8_t v : d) {
        a = (a + v) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}
inline bool apply(Bytes &body, const Bytes &arc) {
    using namespace outfit;
    auto entries = arc_entries(arc.data(), arc.size());
    if (entries.size() != 1)
        return false;
    const auto &e = entries.front();
    Bytes d;
    if (e.path != "wardrobe\\garment" || e.type != 0x31524757 || e.offset < 88 || e.packed < 6 ||
        e.size < 16 || e.size > 4 * 1024 * 1024 || !zlib_inflate(arc.data() + e.offset, e.packed, e.size, d) ||
        d.size() != e.size || memcmp(d.data(), "WGR1", 4) || rd<uint32_t>(d, 4) != checksum(body))
        return false;
    uint32_t sum = checksum(d);
    for (int j = 0; j < 4; ++j)
        if (arc[e.offset + e.packed - 1 - j] != uint8_t(sum >> (8 * j)))
            return false;
    uint32_t mesh = rd<uint16_t>(d, 8), nv = rd<uint16_t>(d, 10), ni = rd<uint32_t>(d, 12);
    Model m;
    if (!nv || !ni || ni % 3 || 16 + 20ull * nv + 2ull * ni != d.size() ||
        !m.parse(body) || mesh >= m.meshes || m.meshes >= 65535 || m.matsAt > m.rowsAt || m.rowsAt > m.vb)
        return false;
    size_t r = m.row(mesh);
    if (rd<uint16_t>(body, r) != kDrawn || body[r + 10] != 28 || rd<uint32_t>(body, r + 20) != 0x14d40020 ||
        !body[r + 37] || !body[r + 7] || ((rd<uint32_t>(body, r + 4) >> 12) & 4095) >= m.materials)
        return false;
    size_t boxes = 0;
    for (uint32_t i = 0; i < m.meshes; ++i)
        boxes += body[m.row(i) + 37];
    if (boxes != m.boxCount)
        return false;
    NewMesh add;
    add.row.assign(body.begin() + r, body.begin() + r + kRow);
    add.boxes = m.boxes_of(mesh);
    size_t first = rd<uint32_t>(body, r + 24), count = rd<uint32_t>(body, r + 28);
    std::set<uint16_t> used;
    for (size_t i = 0; i < count; ++i)
        used.insert(rd<uint16_t>(body, m.ib + 2 * (first + i)));
    size_t p = 16;
    for (uint32_t i = 0; i < nv; ++i, p += 20) {
        uint16_t ref = rd<uint16_t>(d, p);
        if (!used.count(ref) || !std::isfinite(half(rd<uint16_t>(d, p+16))) || !std::isfinite(half(rd<uint16_t>(d, p+18))))
            return false;
        size_t at = m.vb + rd<uint32_t>(body, r + 16) + ref * 28, to = add.verts.size();
        if (at + 28 > m.ib)
            return false;
        for (int a = 0; a < 3; ++a) {
            int q = rd<int16_t>(d, p + 2 + a * 2);
            if (q < 0 || m.lo[a] + q * m.scale > rd<float>(body, 0x60 + a * 4) + m.scale)
                return false;
        }
        add.verts.insert(add.verts.end(), body.begin() + at, body.begin() + at + 28);
        memcpy(add.verts.data() + to, d.data() + p + 2, 6);
        memcpy(add.verts.data() + to + 8, d.data() + p + 8, 8);
        memcpy(add.verts.data() + to + 20, d.data() + p + 16, 4);
    }
    for (; p < d.size(); p += 2) {
        uint16_t k = rd<uint16_t>(d, p);
        if (k >= nv)
            return false;
        add.indices.push_back(k);
    }
    Model check;
    if (!check.parse(build(m, {}, {add})) || check.meshes != m.meshes + 1 || check.nverts != m.nverts + nv)
        return false;
    body.swap(check.d);
    return true;
}
} // namespace garment

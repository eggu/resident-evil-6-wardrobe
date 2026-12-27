// Two shader packages (SPK, the one entry of nativePC\sa\DX9\S####.arc) as one: the second's rows are added after the first's, and the first
// answers a key both have. Pure code; tests/test_shader_merge.cpp. A package is a head of 64 bytes, 4096 slots (the first entry of the keys that
// end in the slot's 12 bits; 0: none), the rows (36 bytes), seven tables, the vertex shaders and the pixel shaders. The tables: the rows'
// registers, their resources, the vertex layouts, the vertex shaders, the pixel shaders, an empty one, and the keys (key, its second word, the
// next entry of the slot, row). The head: at 10 the counts of rows, vertex and pixel shaders (u16), at 18 of layouts, at 20 of keys and resources
// (u32), at 28 the size of the shaders and where they begin, at 36 where the tables begin, less 36.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace spk {
typedef std::vector<uint8_t> Bytes;
static const uint8_t kMagic[10] = {'S', 'P', 'K', 0, 0x19, 0x6a, 0x22, 0x54, 0x22, 0};
static const size_t kHead = 64, kSlots = 4096 * 4, kRow = 36;
enum Table { kRegisters, kResources, kLayouts, kVertex, kPixel, kNone, kKeys, kTables };
static const size_t kUnit[kTables] = {4, 4, 24, 12, 12, 1, 16}; // bytes of an entry
struct Package {
    Bytes slots, rows, tables[kTables], vertex, pixel; // the pixel shaders' offsets from where the pixel shaders begin
    size_t count(Table t) const { return tables[t].size() / kUnit[t]; }
};
inline uint32_t word(const Bytes &b, size_t at) {
    uint32_t v;
    return memcpy(&v, &b[at], 4), v;
}
inline void put(Bytes &b, size_t at, uint32_t v) { memcpy(&b[at], &v, 4); }
inline void put16(Bytes &b, size_t at, size_t v) { b[at] = (uint8_t)v, b[at + 1] = (uint8_t)(v >> 8); }
inline void append(Bytes &to, const Bytes &from) { to.insert(to.end(), from.begin(), from.end()); }
// Every place a row, a shader or a key names is looked at here: what splits can be joined and read by the game.
inline bool split(const Bytes &d, Package &out) {
    if (d.size() < kHead + kSlots || memcmp(d.data(), kMagic, sizeof kMagic))
        return false;
    const size_t code = word(d, 32), rows = d[10] | d[11] << 8;
    if (code > d.size() || d.size() - code != word(d, 28))
        return false;
    out.slots.assign(d.begin() + kHead, d.begin() + kHead + kSlots);
    size_t at = kHead + kSlots + rows * kRow;
    for (int t = 0; t < kTables; t++) {
        const size_t begin = (size_t)word(d, 36 + 4 * t) + 36, end = t + 1 < kTables ? (size_t)word(d, 40 + 4 * t) + 36 : code;
        if (begin != at || end < begin || end > code || (end - begin) % kUnit[t])
            return false;
        out.tables[t].assign(d.begin() + begin, d.begin() + end), at = end;
    }
    out.rows.assign(d.begin() + kHead + kSlots, d.begin() + kHead + kSlots + rows * kRow);
    if (!out.tables[kNone].empty() || out.tables[kPixel].empty() || out.tables[kKeys].empty())
        return false;
    const size_t vertexSize = word(out.tables[kPixel], 8), codeSize = d.size() - code; // the first pixel shader follows the last vertex shader
    for (size_t o = 0; o < out.tables[kVertex].size(); o += kUnit[kVertex])
        if (word(out.tables[kVertex], o + 8) >= vertexSize)
            return false;
    for (size_t o = 0; o < out.tables[kPixel].size(); o += kUnit[kPixel]) {
        const uint32_t from = word(out.tables[kPixel], o + 8);
        if (from < vertexSize || from >= codeSize)
            return false;
        put(out.tables[kPixel], o + 8, (uint32_t)(from - vertexSize));
    }
    for (size_t o = 0; o < out.rows.size(); o += kRow) {
        const uint64_t registers = (uint64_t)word(out.rows, o + 4) + out.rows[o + 8] + out.rows[o + 12], resources = (uint64_t)word(out.rows, o + 28) + word(out.rows, o + 32);
        if (registers > out.count(kRegisters) || resources > out.count(kResources) || word(out.rows, o + 16) >= out.count(kVertex) ||
            word(out.rows, o + 20) >= out.count(kPixel) || word(out.rows, o + 24) >= out.count(kLayouts))
            return false;
    }
    const size_t keys = out.count(kKeys);
    for (size_t i = 1; i < keys; i++) // the first is not used
        if (word(out.tables[kKeys], i * 16 + 8) >= keys || word(out.tables[kKeys], i * 16 + 12) >= rows)
            return false;
    for (size_t o = 0; o < kSlots; o += 4)
        if (word(out.slots, o) >= keys)
            return false;
    out.vertex.assign(d.begin() + code, d.begin() + code + vertexSize), out.pixel.assign(d.begin() + code + vertexSize, d.end());
    return true;
}
inline Bytes joined(const Package &p) { // the file of a package; empty: too many rows or shaders for it
    const size_t rows = p.rows.size() / kRow;
    if (rows > 0xffff || p.count(kVertex) > 0xffff || p.count(kPixel) > 0xffff || p.count(kLayouts) > 0xffff)
        return {};
    Bytes out(kHead, 0);
    memcpy(out.data(), kMagic, sizeof kMagic);
    put16(out, 10, rows), put16(out, 12, p.count(kVertex)), put16(out, 14, p.count(kPixel)), put16(out, 18, p.count(kLayouts));
    put(out, 20, (uint32_t)p.count(kKeys)), put(out, 24, (uint32_t)p.count(kResources));
    append(out, p.slots), append(out, p.rows);
    for (int t = 0; t < kTables; t++) {
        put(out, 36 + 4 * t, (uint32_t)(out.size() - 36));
        const size_t begin = out.size();
        append(out, p.tables[t]);
        for (size_t o = begin; t == kPixel && o < out.size(); o += kUnit[kPixel])
            put(out, o + 8, word(out, o + 8) + (uint32_t)p.vertex.size());
    }
    put(out, 28, (uint32_t)(p.vertex.size() + p.pixel.size())), put(out, 32, (uint32_t)out.size());
    append(out, p.vertex), append(out, p.pixel);
    return out;
}
// `first` with the rows of `second` after its own; empty when either is not as described above.
inline Bytes merged(const Bytes &first, const Bytes &second) {
    Package a, b;
    if (!split(first, a) || !split(second, b))
        return {};
    const size_t rows = a.rows.size() / kRow, keys = a.count(kKeys);
    auto shift = [](Bytes &in, size_t at, size_t by) { put(in, at, word(in, at) + (uint32_t)by); };
    for (size_t o = 0; o < b.rows.size(); o += kRow)
        shift(b.rows, o + 4, a.count(kRegisters)), shift(b.rows, o + 16, a.count(kVertex)), shift(b.rows, o + 20, a.count(kPixel)),
            shift(b.rows, o + 24, a.count(kLayouts)), shift(b.rows, o + 28, a.count(kResources));
    for (size_t o = 0; o < b.tables[kVertex].size(); o += kUnit[kVertex])
        shift(b.tables[kVertex], o + 8, a.vertex.size());
    for (size_t o = 0; o < b.tables[kPixel].size(); o += kUnit[kPixel])
        shift(b.tables[kPixel], o + 8, a.pixel.size());
    for (size_t o = 0; o < b.tables[kKeys].size(); o += kUnit[kKeys]) {
        shift(b.tables[kKeys], o + 12, rows);
        if (word(b.tables[kKeys], o + 8))
            shift(b.tables[kKeys], o + 8, keys);
    }
    for (size_t o = 0; o < kSlots; o += 4) { // a slot both use: the second's entries after the last of the first's
        uint32_t last = word(a.slots, o);
        const uint32_t next = word(b.slots, o);
        if (!next)
            continue;
        if (!last) {
            put(a.slots, o, next + (uint32_t)keys);
            continue;
        }
        size_t steps = 0;
        while (const uint32_t after = word(a.tables[kKeys], (size_t)last * 16 + 8)) {
            if (after >= keys || ++steps > keys) // a loop
                return {};
            last = after;
        }
        put(a.tables[kKeys], (size_t)last * 16 + 8, next + (uint32_t)keys);
    }
    append(a.rows, b.rows), append(a.vertex, b.vertex), append(a.pixel, b.pixel);
    for (int t = 0; t < kTables; t++)
        append(a.tables[t], b.tables[t]);
    return joined(a);
}
} // namespace spk

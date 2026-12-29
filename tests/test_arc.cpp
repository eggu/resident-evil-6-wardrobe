// Host checks of src/arc.h: zlib, ARC read/rebuild, TEX 0x9a.
#include <cassert>
#include <cstdio>
#include "../src/arc.h"
#include "arc_vectors.h"

static unsigned fnv(const std::vector<uint8_t> &v) {
    unsigned h = 2166136261u;
    for (uint8_t c : v)
        h = (h ^ c) * 16777619u;
    return h;
}
// A TEX 0x9a file: w x h, all mips, DXT1 or DXT5, the blocks filled with `fill`.
static std::vector<uint8_t> make_tex(int w, int h, int mips, uint8_t format, uint8_t fill) {
    std::vector<uint8_t> t(16 + mips * 4, 0);
    memcpy(t.data(), "TEX\0", 4);
    uint32_t v[3] = {0x2000009a, (uint32_t)mips | (uint32_t)w << 6 | (uint32_t)h << 19, 1u | (uint32_t)format << 8 | 1u << 16};
    memcpy(t.data() + 4, v, sizeof v);
    for (int i = 0; i < mips; i++) {
        uint32_t at = (uint32_t)t.size();
        memcpy(t.data() + 16 + i * 4, &at, 4);
        t.resize(t.size() + tex_level_size(format, w >> i, h >> i), fill);
    }
    return t;
}

int main() {
    std::vector<uint8_t> out;
    assert(zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize, out) && fnv(out) == kPlainHash);
    assert(zlib_inflate(kStored, sizeof kStored, kPlainSize, out) && fnv(out) == kPlainHash);
    assert(!zlib_inflate(kLevel9, sizeof kLevel9, kPlainSize - 1, out)); // wrong size
    // stored zlib of our own reads back, across several 64 KB blocks, and is not the input with a bad checksum
    std::vector<uint8_t> big(200000);
    for (size_t i = 0; i < big.size(); i++)
        big[i] = (uint8_t)(i * 7 + i / 300);
    std::vector<uint8_t> z = zlib_stored(big.data(), big.size());
    assert(zlib_inflate(z.data(), z.size(), big.size(), out) && out == big);
    // the inflater does not check Adler-32, so the trailer is checked here
    uint32_t s1 = 1, s2 = 0;
    for (uint8_t b : big)
        s1 = (s1 + b) % 65521, s2 = (s2 + s1) % 65521;
    assert(z[z.size() - 4] == (uint8_t)(s2 >> 8) && z[z.size() - 1] == (uint8_t)s1);
    const std::vector<uint8_t> top(70000, 0xff); // the largest sums there are
    z = zlib_stored(top.data(), top.size()), s1 = 1, s2 = 0;
    for (uint8_t b : top)
        s1 = (s1 + b) % 65521, s2 = (s2 + s1) % 65521;
    for (int i = 0; i < 4; i++)
        assert(z[z.size() - 4 + i] == (uint8_t)((s2 << 16 | s1) >> (24 - 8 * i)));
    std::vector<uint8_t> empty = zlib_stored(nullptr, 0);
    assert(zlib_inflate(empty.data(), empty.size(), 0, out) && out.empty());

    // ARC: read, rebuild with one entry replaced; the others stay byte for byte, data from 0x8000, back to back
    std::vector<ArcEntry> e = arc_entries(kArc, sizeof kArc);
    assert(e.size() == 2 && e[0].type == kTexType && e[1].type == kModelType && e[1].size == 11);
    assert(arc_entries(kArc, 40).empty() && arc_entries(kArc, sizeof kArc - 1).empty());
    auto read = [&](size_t offset, size_t n, std::vector<uint8_t> &b) { return b.assign(kArc + offset, kArc + offset + n), true; };
    std::vector<uint8_t> file;
    auto write = [&](const uint8_t *p, size_t n) { return file.insert(file.end(), p, p + n), true; };
    std::map<size_t, ArcReplacement> rep;
    std::vector<uint8_t> fresh(1000, 0xab);
    rep[0] = ArcReplacement{zlib_stored(fresh.data(), fresh.size()), fresh.size()};
    assert(arc_rebuild(e, rep, read, write));
    std::vector<ArcEntry> again = arc_entries(file.data(), file.size());
    assert(again.size() == 2 && again[0].path == e[0].path && again[0].offset == kArcDataStart);
    assert(again[1].offset == again[0].offset + again[0].packed && again[1].offset + again[1].packed == file.size());
    assert(again[0].size == 1000 && (again[0].sizeField >> 29) == (e[0].sizeField >> 29) && again[1].sizeField == e[1].sizeField);
    assert(!memcmp(file.data() + again[1].offset, kArc + e[1].offset, e[1].packed));
    assert(zlib_inflate(file.data() + again[0].offset, again[0].packed, again[0].size, out) && out == fresh);
    // a failing read or write fails the rebuild; a replacement index out of range too
    assert(!arc_rebuild(e, {}, [](size_t, size_t, std::vector<uint8_t> &) { return false; }, write));
    // the same with the data in a file of its own: the same table, and the file named where the data was
    file.clear();
    assert(arc_rebuild(e, rep, read, write));
    const std::vector<uint8_t> packed = zlib_stored(fresh.data(), fresh.size()), plain = file;
    ArcReplacement kept{{}, fresh.size(), "data.bin", packed.size()};
    file.clear();
    assert(!arc_rebuild(e, {{0, kept}}, read, write, [](const std::string &, size_t) { return false; }));
    file.clear();
    assert(arc_rebuild(e, {{0, kept}}, read, write, [&](const std::string &name, size_t n) {
        return name == "data.bin" && n == packed.size() && write(packed.data(), n);
    }) && file == plain);
    assert(!arc_rebuild(e, {{5, ArcReplacement{}}}, read, write));

    // TEX 0x9a: header fields, mip places, cut-short and wrong-version files refused
    std::vector<uint8_t> t = make_tex(64, 32, 7, kTexDxt1, 0);
    TexInfo info;
    assert(tex_parse(t.data(), t.size(), info) && info.width == 64 && info.height == 32 && info.mips == 7 && info.format == kTexDxt1);
    assert(info.offsets[0] == 16 + 7 * 4 && info.sizes[0] == 16 * 8 * 8 && info.sizes[6] == 8);
    assert(info.offsets[6] + info.sizes[6] == t.size()); // the levels fill the file
    assert(!tex_parse(t.data(), info.offsets[4], info)); // the 8x4 level cut off
    assert(!tex_parse(t.data(), 30, info));
    std::vector<uint8_t> bad = t;
    bad[4] = 0x70; // RE5's version
    assert(!tex_parse(bad.data(), bad.size(), info));
    bad = t;
    bad[12] = 6; // a cube map
    assert(!tex_parse(bad.data(), bad.size(), info));
    std::vector<uint8_t> t5 = make_tex(8, 8, 4, kTexDxt5, 0);
    assert(tex_parse(t5.data(), t5.size(), info) && info.sizes[0] == 64 && info.sizes[3] == 16);
    assert(tex_level_size(kTexSpecular, 8, 8) == 32 && tex_level_size(kTexNormal, 8, 8) == 64 && tex_level_size(0x1e, 8, 8) == 0);
    // the game's layout: the 2x2 level holds 2 bytes, the 1x1 level 8 and 6 bytes of padding
    std::vector<uint8_t> g = make_tex(8, 8, 4, kTexDxt1, 0);
    g.resize(16 + 16 + 32 + 8 + 2 + 14);
    uint32_t go[4] = {32, 64, 72, 74};
    memcpy(g.data() + 16, go, sizeof go);
    assert(tex_parse(g.data(), g.size(), info) && info.sizes[1] == 8 && info.sizes[2] == 2 && info.sizes[3] == 8);
    go[1] = 60; // a level of whole blocks cut short
    memcpy(g.data() + 16, go, sizeof go);
    assert(!tex_parse(g.data(), g.size(), info));
    go[1] = 64, go[3] = 70; // levels out of order
    memcpy(g.data() + 16, go, sizeof go);
    assert(!tex_parse(g.data(), g.size(), info));
    puts("test_arc: ok");
}

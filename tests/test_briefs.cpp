// Host tests of src/briefs.h: the INI value, the steps' file, and the briefs' bytes changed in every level of detail and nowhere else.
#include <cassert>
#include <cstdio>
#include "../src/briefs.h"

template <typename T> static void put(std::vector<uint8_t> &d, size_t at, T v) {
    if (d.size() < at + sizeof v)
        d.resize(at + sizeof v);
    memcpy(d.data() + at, &v, sizeof v);
}
int main() {
    using briefs::Look;
    Look l;
    assert(briefs::parse("4,2", l) && l == (Look{4, 2}) && briefs::format(l) == "4,2");
    for (const char *bad : {"", "4", "0,1", "4,2,1", "4,-1", "100,1", "a,b"})
        assert(!briefs::parse(bad, l) && l == (Look{4, 2}));

    const size_t block = 28 * 3;
    std::vector<uint8_t> raw;
    for (int k = 0; k < 6; k++)
        for (size_t i = 0; i < block; i++)
            raw.push_back((uint8_t)(10 + k * 40 + i % 7));
    std::vector<uint8_t> file = {'W', 'D', 'B', 'R', 2, 3, 1, 2}, packed = zlib_stored(raw.data(), raw.size());
    put<uint32_t>(file, 8, (uint32_t)block), put<uint32_t>(file, 12, (uint32_t)raw.size());
    file.insert(file.end(), packed.begin(), packed.end());
    briefs::Steps s;
    assert(s.parse(file) && s.heights == 2 && s.straps == 3 && s.own == (Look{1, 2}) && s.open());
    assert(s.within({}) == s.own && s.within({9, 9}) == (Look{2, 3}) && s.at({2, 3})[0] == 10 + 5 * 40);
    for (size_t at : {0, 4, 6, 8, 12}) { // a damaged head
        std::vector<uint8_t> bad = file;
        bad[at] = 0xee;
        assert(!briefs::Steps().parse(bad));
    }

    // two meshes that share a buffer: skin, the briefs, more, the briefs again
    std::vector<uint8_t> d(0x80, 0), vb(28 * 9, 1);
    std::copy_n(s.at(s.own), block, vb.begin() + 28), std::copy_n(s.at(s.own), block, vb.begin() + 28 * 5);
    uint32_t bones = 0x80, groups = bones + 152 + 256, mats = groups + 32, rows = mats + 4, at = rows + 48 + 4;
    d.resize(at, 0);
    memcpy(d.data(), "MOD\0", 4);
    put<uint16_t>(d, 4, 0xd3), put<uint16_t>(d, 6, 1), put<uint16_t>(d, 8, 1), put<uint16_t>(d, 10, 1);
    put<uint32_t>(d, 0xc, 9), put<uint32_t>(d, 0x10, 4), put<uint32_t>(d, 0x14, 1), put<uint32_t>(d, 0x18, (uint32_t)vb.size());
    put<float>(d, bones + 88, 32.767f);
    d[rows + 10] = 28, put<uint32_t>(d, rows + 28, 3);
    const uint32_t offsets[7] = {bones, groups, mats, rows, at, at + (uint32_t)vb.size(), at + (uint32_t)vb.size() + 8};
    for (int i = 0; i < 7; i++)
        put<uint32_t>(d, 0x24 + (size_t)i * 4, offsets[i]);
    d.insert(d.end(), vb.begin(), vb.end());
    d.resize(d.size() + 8, 0);
    std::vector<uint8_t> model = d;
    assert(briefs::wear(model, s, {2, 1}) == 2 && model.size() == d.size());
    for (size_t i = 0; i < d.size(); i++) {
        size_t v = i < at ? 99 : (i - at) / 28;
        bool ours = (v >= 1 && v < 4) || (v >= 5 && v < 8);
        assert(ours ? model[i] == s.at({2, 1})[(i - at - (v < 4 ? 28 : 28 * 5))] : model[i] == d[i]);
    }
    assert(briefs::wear(model, s, {2, 3}) == 0); // not the mod's own any more: nothing to change
    puts("test_briefs: ok");
}

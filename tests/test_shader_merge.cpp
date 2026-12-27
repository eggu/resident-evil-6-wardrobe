// Host test of src/shader_merge.h: two small packages joined, looked up as the game does (0x10f8620: the slot of the key's low 12 bits, then the
// entries one after another), and what is no package or a damaged one refused.
#include "../src/shader_merge.h"
#include <cassert>
#include <cstdio>
#include <string>
#include <utility>

using namespace spk;
struct Row { // what a row leads to: a row of one register, one resource, a layout and two shaders
    uint32_t key;
    char name;
};
static void push(Bytes &b, std::initializer_list<uint32_t> words) {
    for (uint32_t w : words)
        b.resize(b.size() + 4), put(b, b.size() - 4, w);
}
static Bytes package(const std::vector<Row> &rows) {
    Package p;
    p.slots.resize(kSlots);
    push(p.tables[kKeys], {0, 0, 0, 0}); // the first is not used
    for (uint32_t i = 0; i < rows.size(); i++) {
        const uint32_t c = (uint32_t)rows[i].name * 0x01010101u, key = rows[i].key;
        push(p.rows, {c, i, 0, 1, i, i, i, i, 1});
        push(p.tables[kRegisters], {c}), push(p.tables[kResources], {c}), push(p.tables[kLayouts], {c, c, c, c, c, c});
        push(p.tables[kVertex], {c, c, (uint32_t)p.vertex.size()}), push(p.tables[kPixel], {c, c, (uint32_t)p.pixel.size()});
        push(p.vertex, {c, c}), push(p.pixel, {c, c, c});
        const size_t slot = (key & 0xfff) * 4;
        push(p.tables[kKeys], {key, ~key, word(p.slots, slot), i}); // before the slot's earlier ones
        put(p.slots, slot, i + 1);
    }
    return joined(p);
}
static char find(const Bytes &file, uint32_t key) { // the name of the row the game gets for the key, all of it being that row's; 0: none
    Package p;
    assert(split(file, p));
    for (uint32_t e = word(p.slots, (key & 0xfff) * 4); e; e = word(p.tables[kKeys], e * 16 + 8)) {
        if (word(p.tables[kKeys], e * 16) != key)
            continue;
        assert(word(p.tables[kKeys], e * 16 + 4) == ~key);
        const size_t r = word(p.tables[kKeys], e * 16 + 12) * kRow;
        const uint32_t c = word(p.rows, r);
        assert(word(p.tables[kRegisters], word(p.rows, r + 4) * 4) == c && word(p.tables[kResources], word(p.rows, r + 28) * 4) == c);
        assert(word(p.tables[kLayouts], word(p.rows, r + 24) * 24) == c);
        assert(word(p.vertex, word(p.tables[kVertex], word(p.rows, r + 16) * 12 + 8)) == c && word(p.pixel, word(p.tables[kPixel], word(p.rows, r + 20) * 12 + 8)) == c);
        return (char)(c & 0xff);
    }
    return 0;
}
int main() {
    const Bytes a = package({{0x1005, 'a'}, {0x2005, 'b'}, {0x1007, 'c'}}), b = package({{0x2005, 'x'}, {0x3005, 'y'}, {0x1009, 'z'}, {0x5007, 'w'}});
    const Bytes m = merged(a, b);
    for (const Row &r : {Row{0x1005, 'a'}, {0x2005, 'b'}, {0x1007, 'c'}, {0x3005, 'y'}, {0x1009, 'z'}, {0x5007, 'w'}, {0x4005, 0}, {0x1008, 0}})
        assert(find(m, r.key) == r.name); // the first's own stay, the second's are found after them
    Package p;
    assert(split(a, p) && joined(p) == a && split(m, p) && joined(p) == m);
    assert(m.size() - a.size() == b.size() - kHead - kSlots);
    assert(find(merged(b, a), 0x2005) == 'x');

    // no package, or one cut short or with a wrong number in it: refused, never read past
    Bytes bad = a;
    bad[4] ^= 1;
    assert(merged(bad, b).empty() && merged(a, bad).empty() && merged({}, b).empty() && merged(a, {}).empty());
    for (size_t n = kHead + kSlots; n < a.size(); n++)
        assert(!split(Bytes(a.begin(), a.begin() + n), p));
    unsigned refused = 0;
    for (size_t at = 0; at < a.size(); at += at == kHead ? kSlots : 4) {
        bad = a, put(bad, at, 0x7fffffff);
        const Bytes out = merged(bad, b);
        refused += out.empty();
        assert(out.empty() || out.size() == m.size());
    }
    assert(refused > 40);
    assert(split(a, p));
    put(p.tables[kKeys], 1 * 16 + 8, 2); // the slot of 'a' and 'b' goes round
    assert(merged(joined(p), b).empty());
    puts("test_shader_merge: ok");
}

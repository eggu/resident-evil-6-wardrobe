// Host tests of src/arc_link.h: an archive kept as a list reads byte for byte as the one written whole.
#include <cassert>
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include "../src/arc.h"
#include "../src/arc_link.h"
using Bytes = std::vector<uint8_t>;

static std::map<std::string, Bytes> files;
static Bytes noise(size_t n, unsigned seed) {
    std::mt19937 r(seed);
    Bytes b(n);
    for (uint8_t &c : b)
        c = (uint8_t)r();
    return b;
}
static bool read(const arclink::Index &x, uint64_t at, size_t n, uint8_t *out) {
    return x.read(at, n, out, [&](size_t s, uint64_t from, size_t len, uint8_t *to) {
        const Bytes &f = files.at(x.sources[s].path);
        assert(from + len <= f.size() && x.sources[s].size == f.size());
        memcpy(to, f.data() + from, len);
        return true;
    });
}
// The archive `from` with some entries new, whole and as a list, as linked.cpp's writer makes them.
static Bytes rebuild(const std::string &name, const Bytes &whole, const std::map<size_t, ArcReplacement> &fresh, arclink::Index &list) {
    const std::vector<ArcEntry> entries = arc_entries(whole.data(), whole.size(), whole.size());
    assert(!entries.empty());
    Bytes out;
    assert(arc_rebuild(entries, fresh, [&](size_t at, size_t n, Bytes &b) { return b.assign(whole.begin() + (long)at, whole.begin() + (long)(at + n)), true; },
                       [&](const uint8_t *p, size_t n) { return out.insert(out.end(), p, p + n), true; }));
    size_t from = 0, len = 0;
    assert(arc_rebuild(entries, fresh, [&](size_t at, size_t n, Bytes &b) { return from = at, len = n, b.clear(), true; },
                       [&](const uint8_t *p, size_t n) {
                           if (len)
                               list.add_link({name, whole.size(), 7}, from, len), len = 0;
                           else if (n >= arclink::kBlob) {
                               const std::string blob = arclink::blob_name(p, n);
                               files[blob].assign(p, p + n), list.add_link({blob, n, 0}, 0, n);
                           } else
                               list.add_own(p, n);
                           return true;
                       }));
    return out;
}
int main() {
    std::vector<ArcEntry> entries;
    std::vector<Bytes> datas;
    for (size_t i = 0; i < 9; i++) {
        datas.push_back(noise(3000 + i * 17001, (unsigned)i));
        ArcEntry e{};
        e.path = "data\\e" + std::to_string(i), e.type = 1, e.size = e.packed = datas[i].size(), e.sizeField = 0x40000000u | (uint32_t)e.size;
        entries.push_back(e);
    }
    Bytes game = arc_header(entries);
    for (const Bytes &b : datas)
        game.insert(game.end(), b.begin(), b.end());
    files["game.arc"] = game;
    const Bytes big = noise(200001, 50), tiny = noise(12, 51);
    arclink::Index list, back;
    const Bytes whole = rebuild("game.arc", game, {{2, {big, big.size()}}, {5, {tiny, tiny.size()}}, {8, {big, big.size()}}}, list);
    assert(back.parse(list.bytes()) && back.total == whole.size() && list.total == whole.size());
    assert(back.sources.size() == 2 && files.size() == 2); // the new data twice in it: one file
    assert(list.bytes().size() < 40000);                   // the head and the tiny entry
    Bytes got(whole.size());
    assert(read(back, 0, got.size(), got.data()) && got == whole);
    // as the game reads: 2048 at a time, and any piece across the seams; never past the end
    std::mt19937 r(1);
    for (int i = 0; i < 4000; i++) {
        size_t at = r() % whole.size(), n = std::min<size_t>(r() % 70000, whole.size() - at);
        if (i & 1)
            at &= ~(size_t)2047, n = std::min<size_t>(2048, whole.size() - at);
        Bytes piece(n + 1, 0xcc);
        assert(read(back, at, n, piece.data()) && piece[n] == 0xcc && std::equal(piece.begin(), piece.end() - 1, whole.begin() + (long)at));
    }
    assert(read(back, whole.size(), 0, got.data()) && !read(back, whole.size(), 1, got.data()) && !read(back, whole.size() - 1, 2, got.data()) && !back.find(whole.size()));
    // damaged lists are refused, not read past their end
    const Bytes good = list.bytes();
    for (size_t n = 0; n < good.size(); n += n < 2000 ? 1 : 997)
        assert(!back.parse(Bytes(good.begin(), good.begin() + (long)n)));
    for (size_t i = 0; i < 400; i++) {
        Bytes bad = good;
        bad[8 + r() % 500] ^= (uint8_t)(1 + r() % 255);
        arclink::Index x;
        if (x.parse(bad))
            for (const arclink::Extent &e : x.extents)
                assert(e.from + e.size <= (e.source ? x.sources[e.source - 1].size : x.own.size()));
    }
    assert(!back.parse(game));
    assert(arclink::blob_name(big.data(), big.size()) != arclink::blob_name(big.data() + 1, big.size() - 1));
    std::set<std::string> names; // of data one byte apart, wherever it is, or one longer
    for (size_t i = 0; i < 100; i++) {
        Bytes one(100, 3);
        one[i] = 4, names.insert(arclink::blob_name(one.data(), 100)), names.insert(arclink::blob_name(one.data(), i));
    }
    assert(names.size() == 200);
    puts("test_arc_link: ok");
}

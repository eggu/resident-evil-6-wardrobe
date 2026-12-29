// A composed archive kept as a list of where its bytes lie (Wardrobe\_cache\*.arc): most of them are entries of the game's
// and the mods' own archives, copied packed as they are, so the file only says from which file and where. New data
// (models, materials, painted textures) of kBlob bytes and more lies in files of its own named after its content, once
// however many archives hold it; the rest is in the list's file. Pure code; linked.cpp reads the files and answers the
// game's reads. tests/test_arc_link.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace arclink {
static const char kMagic[8] = {'W', 'D', 'L', 'I', 'N', 'K', '0', '1'};
static const size_t kBlob = 64 << 10; // new data from here on in a file of its own
static const size_t kLink = 4 << 10;  // smaller copies lie in the list's file: a read of many tiny pieces is slow

struct Source {
    std::string path; // UTF-8
    uint64_t size = 0, time = 0; // as it was when linked; time 0: named after its content, only the size counts
};
struct Extent {
    uint64_t at = 0, size = 0, from = 0;
    uint32_t source = 0; // 0: `own`, else sources[source - 1]
};
struct Index {
    uint64_t total = 0;
    std::vector<Source> sources;
    std::vector<Extent> extents; // in order, without gaps
    std::vector<uint8_t> own;

    void add_own(const uint8_t *p, size_t n) {
        add(0, own.size(), n);
        own.insert(own.end(), p, p + n);
    }
    void add_link(const Source &s, uint64_t from, uint64_t n) {
        size_t i = 0;
        while (i < sources.size() && sources[i].path != s.path)
            i++;
        if (i == sources.size())
            sources.push_back(s);
        add((uint32_t)i + 1, from, n);
    }
    const Extent *find(uint64_t at) const {
        auto it = std::upper_bound(extents.begin(), extents.end(), at, [](uint64_t v, const Extent &e) { return v < e.at; });
        return at >= total || it == extents.begin() ? nullptr : &*(it - 1);
    }
    // [at, at + n) into `out`, all of it within the archive; `fetch(source, from, n, out)` reads sources[source].
    template <typename Fetch> bool read(uint64_t at, size_t n, uint8_t *out, Fetch fetch) const {
        if (at > total || n > total - at)
            return false;
        while (n) {
            const Extent *e = find(at);
            const uint64_t skip = at - e->at;
            const size_t part = (size_t)std::min<uint64_t>(n, e->size - skip);
            if (!e->source)
                memcpy(out, own.data() + e->from + skip, part);
            else if (!fetch((size_t)e->source - 1, e->from + skip, part, out))
                return false;
            at += part, out += part, n -= part;
        }
        return true;
    }
    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> out(kMagic, kMagic + 8);
        put(out, total), put(out, sources.size()), put(out, extents.size()), put(out, own.size());
        for (const Source &s : sources) {
            put(out, s.path.size()), put(out, s.size), put(out, s.time);
            out.insert(out.end(), s.path.begin(), s.path.end());
        }
        for (const Extent &e : extents)
            put(out, e.size), put(out, e.from), put(out, e.source);
        out.insert(out.end(), own.begin(), own.end());
        return out;
    }
    bool parse(const std::vector<uint8_t> &in) { // false: no list, or a damaged one
        *this = Index();
        size_t at = 8;
        uint64_t count = 0, pieces = 0, mine = 0, all = 0;
        if (in.size() < 8 || memcmp(in.data(), kMagic, 8) || !get(in, at, all) || !get(in, at, count) || !get(in, at, pieces) || !get(in, at, mine) ||
            count > in.size() / 24 || pieces > in.size() / 24 || mine > in.size())
            return false;
        for (uint64_t i = 0; i < count; i++) {
            Source s;
            uint64_t len = 0;
            if (!get(in, at, len) || !get(in, at, s.size) || !get(in, at, s.time) || len > in.size() - at)
                return false;
            s.path.assign((const char *)in.data() + at, (size_t)len), at += (size_t)len;
            sources.push_back(s);
        }
        for (uint64_t i = 0; i < pieces; i++) {
            Extent e;
            uint64_t source = 0;
            if (!get(in, at, e.size) || !get(in, at, e.from) || !get(in, at, source) || source > count || !e.size)
                return false;
            const uint64_t held = source ? sources[(size_t)source - 1].size : mine;
            if (e.size > held || e.from > held - e.size)
                return false;
            e.source = (uint32_t)source, e.at = total, total += e.size;
            extents.push_back(e);
        }
        own.assign(in.begin() + (std::ptrdiff_t)at, in.end());
        return total == all && own.size() == mine;
    }

  private:
    void add(uint32_t source, uint64_t from, uint64_t n) {
        if (!n)
            return;
        if (!extents.empty() && extents.back().source == source && extents.back().from + extents.back().size == from)
            extents.back().size += n;
        else
            extents.push_back(Extent{total, n, from, source});
        total += n;
    }
    static void put(std::vector<uint8_t> &out, uint64_t v) {
        for (int i = 0; i < 8; i++)
            out.push_back((uint8_t)(v >> 8 * i));
    }
    static bool get(const std::vector<uint8_t> &in, size_t &at, uint64_t &v) {
        if (in.size() - at < 8)
            return false;
        v = 0;
        for (int i = 0; i < 8; i++)
            v |= (uint64_t)in[at++] << 8 * i;
        return true;
    }
};
// The name of new data's own file: "data.<two hashes of it>.<size>.bin".
inline std::string blob_name(const uint8_t *p, size_t n) {
    uint64_t a = 14695981039346656037ull, b = 0x9e3779b97f4a7c15ull;
    for (size_t i = 0; i < n; i += 8) { // eight bytes at once: a texture is 11 MB
        uint64_t v = 0;
        memcpy(&v, p + i, n - i < 8 ? n - i : 8);
        a = (a ^ v) * 1099511628211ull, a ^= a >> 32;
        b = (b + v) * 0xd6e8feb86659fd93ull, b ^= b >> 32;
    }
    char name[80];
    snprintf(name, sizeof name, "data.%016llx%016llx.%llu.bin", (unsigned long long)a, (unsigned long long)b, (unsigned long long)n);
    return name;
}
inline bool is_blob(const std::string &name) { return name.compare(0, 5, "data.") == 0; }
} // namespace arclink

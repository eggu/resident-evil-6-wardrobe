// Briefs whose height and side straps a slider sets: a costume mod brings its briefs' vertices for every step
// (briefs.z beside its body archive, tools/re6_briefs.py). The model holds the default step's, once per level of
// detail; another step's take their place, byte for byte. Pure: tests/test_briefs.cpp.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "arc.h"
#include "outfit_model.h"

namespace briefs {
static const wchar_t *const kFile = L"briefs.z";
static const size_t kHead = 16, kMaxFile = 4 << 20, kMaxRaw = 32 << 20;
struct Look {
    int height = 0, strap = 0; // steps from 1; 0: the mod's own
    bool plain() const { return height == 0 && strap == 0; }
    bool operator==(const Look &o) const { return height == o.height && strap == o.strap; }
};
// "WDBR", the heights, the straps, the default step of each, then the bytes of one step and of all, then these deflated.
struct Steps {
    int heights = 0, straps = 0;
    Look own;
    size_t block = 0;
    std::vector<uint8_t> packed, blocks;
    bool parse(const std::vector<uint8_t> &file) { // the head: what the panel needs
        if (file.size() <= kHead || file.size() > kMaxFile || memcmp(file.data(), "WDBR", 4))
            return false;
        heights = file[4], straps = file[5], own = {file[6], file[7]}, block = outfit::rd<uint32_t>(file, 8);
        size_t raw = outfit::rd<uint32_t>(file, 12);
        packed.assign(file.begin() + (long)kHead, file.end());
        return heights && straps && own.height >= 1 && own.height <= heights && own.strap >= 1 && own.strap <= straps && block && block % 28 == 0 &&
               raw <= kMaxRaw && block <= kMaxRaw && raw == block * (size_t)(heights * straps);
    }
    bool open() { return zlib_inflate(packed.data(), packed.size(), block * (size_t)(heights * straps), blocks) && blocks.size() == block * (size_t)(heights * straps); }
    Look within(const Look &l) const {
        return {l.height < 1 ? own.height : std::min(l.height, heights), l.strap < 1 ? own.strap : std::min(l.strap, straps)};
    }
    const uint8_t *at(const Look &l) const { return blocks.data() + block * (size_t)((l.height - 1) * straps + l.strap - 1); }
};
// INI value "height,strap" ("4,2"), and back; false for anything else.
inline bool parse(const std::string &s, Look &l) {
    Look g;
    char tail;
    if (sscanf(s.c_str(), "%d,%d%c", &g.height, &g.strap, &tail) != 2 || g.height < 1 || g.height > 99 || g.strap < 1 || g.strap > 99)
        return false;
    return l = g, true;
}
inline std::string format(const Look &l) { return std::to_string(l.height) + "," + std::to_string(l.strap); }
// The model's briefs in another step: how many levels of detail held them.
inline int wear(std::vector<uint8_t> &model, const Steps &s, const Look &look) {
    outfit::Model m;
    if (s.blocks.empty() || !m.parse(model) || m.vb > m.ib || m.ib > model.size())
        return 0;
    const Look to = s.within(look);
    const uint8_t *was = s.at(s.own), *now = s.at(to);
    int found = 0;
    for (auto it = model.begin() + m.vb, end = model.begin() + m.ib;;) {
        it = std::search(it, end, was, was + s.block);
        if (it == end)
            return found;
        std::copy_n(now, s.block, it);
        it += (long)s.block, found++;
    }
}
} // namespace briefs

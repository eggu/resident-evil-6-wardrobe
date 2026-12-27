// The lists of a shader row joined from two rows of the packages (pure; tests/test_shader_join.cpp): the vertex shader of one and the pixel shader
// of the other. A row names the resources its shaders read (textures, samplers, constant buffers) in one list, and its entries (the vertex shader's
// first, then the pixel shader's) say which register gets which of them by their places in that list. The counts of a shader's entries, by kind:
// bits 0-7 all, 8-11 textures (place << 22 | sampler's place << 12 | register), then constants (12-18), whole numbers (19-22) and flags (23-27)
// (place in bits 1-5), and texture sizes (28-31; place in bits 1-7). A package that has a row for the same words has exactly the joined lists.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

struct RowLists {
    std::vector<uint32_t> vertex, pixel, resources; // entries, entries, the resources they name by place
    uint32_t vertexCounts, pixelCounts;
};
inline unsigned entry_count(uint32_t counts) { return counts & 0xff; }
// The bits of entry i that hold a place: where they begin (up to two), and the most a place can be; false: no such entry.
struct PlaceBits {
    unsigned at[2], n, most;
};
inline PlaceBits place_bits(uint32_t counts, unsigned i) {
    const unsigned textures = counts >> 8 & 15, narrow = textures + (counts >> 12 & 127) + (counts >> 19 & 15) + (counts >> 23 & 31);
    return i < textures ? PlaceBits{{22, 12}, 2, 1023} : i < narrow ? PlaceBits{{1, 0}, 1, 31} : PlaceBits{{1, 0}, 1, 127};
}
inline bool named_by(const std::vector<uint32_t> &entries, uint32_t counts, const std::vector<uint32_t> &resources, std::vector<uint32_t> &out) {
    for (unsigned i = 0; i < entries.size(); i++) {
        const PlaceBits b = place_bits(counts, i);
        for (unsigned k = 0; k < b.n; k++) {
            const unsigned place = entries[i] >> b.at[k] & b.most;
            if (place >= resources.size())
                return false;
            out.push_back(resources[place]);
        }
    }
    return true;
}
inline bool has(const std::vector<uint32_t> &list, uint32_t r, size_t from = 0) { return std::find(list.begin() + from, list.end(), r) != list.end(); }
inline bool replaced(std::vector<uint32_t> &entries, uint32_t counts, const std::vector<uint32_t> &from, const std::vector<uint32_t> &to) {
    for (unsigned i = 0; i < entries.size(); i++) {
        const PlaceBits b = place_bits(counts, i);
        for (unsigned k = 0; k < b.n; k++) {
            const size_t place = std::find(to.begin(), to.end(), from[entries[i] >> b.at[k] & b.most]) - to.begin();
            if (place > b.most)
                return false;
            entries[i] = (entries[i] & ~(b.most << b.at[k])) | (uint32_t)place << b.at[k];
        }
    }
    return true;
}
// The vertex shader's side of `a` with the pixel shader's of `b`; false when a list is not as described above.
inline bool join_lists(const RowLists &a, const RowLists &b, RowLists &out) {
    std::vector<uint32_t> needed, read, own; // resources: of a's vertex shader, of b's pixel shader, and the first in a's order
    if (!named_by(a.vertex, a.vertexCounts, a.resources, needed) || !named_by(b.pixel, b.pixelCounts, b.resources, read))
        return false;
    for (uint32_t r : a.resources)
        if (has(needed, r))
            own.push_back(r);
    std::vector<uint32_t> list;
    size_t next = 0; // of own: what only the vertex shader reads goes where it stands among what both name, as the game's lists have it
    auto put = [&list](uint32_t r) {
        if (!has(list, r))
            list.push_back(r);
    };
    for (uint32_t r : b.resources) {
        const size_t at = std::find(own.begin() + next, own.end(), r) - own.begin();
        if (at == own.size() && !has(read, r))
            continue;
        if (at < own.size())
            while (next <= at)
                put(own[next++]);
        put(r);
        const bool last = next && std::none_of(own.begin() + next, own.end(), [&](uint32_t x) { return has(b.resources, x); });
        while (last && next < own.size())
            put(own[next++]);
    }
    while (next < own.size())
        put(own[next++]);
    out = RowLists{a.vertex, b.pixel, list, a.vertexCounts, b.pixelCounts};
    return replaced(out.vertex, a.vertexCounts, a.resources, list) && replaced(out.pixel, b.pixelCounts, b.resources, list);
}
// The words of a cloth draw: the maps its material names and the way it swings are words at fixed places among the others. All else stays.
struct ClothKind {
    unsigned swing, maps; // swing: 0 it keeps still, 1 it swings by a mask map, 2 it swings; maps: bit 0 a weave, bit 1 a ball
};
static const uint32_t kMatrixMap = 0xe06ea000; // tMatrixMap, after the word of the skinning
inline std::vector<uint32_t> cloth_words(const std::vector<uint32_t> &words, ClothKind kind) {
    static const uint32_t kNormal = 0x22660003, kAlbedo = 0xcd06f000; // tNormalMap, tAlbedoMap: what these words come after, as tMatrixMap
    static const uint32_t kSwing[] = {0x37aae000, 0x52b11000, 0x039c0000, 0x4934a000}, kWeave = 0x75a53003, kBall = 0xff5be000; // the third: the mask map
    std::vector<uint32_t> out;
    for (uint32_t w : words) {
        if (w == kWeave || w == kBall || std::find(kSwing, kSwing + 4, w) != kSwing + 4)
            continue;
        out.push_back(w);
        for (unsigned i = 0; w == kMatrixMap && kind.swing && i < 4; i++)
            if (i != 2 || kind.swing == 1)
                out.push_back(kSwing[i]);
        if (w == kNormal && kind.maps & 1)
            out.push_back(kWeave);
        if (w == kAlbedo && kind.maps & 2)
            out.push_back(kBall);
    }
    return out;
}
// The words of the same cloth on a mesh of another skinning: a vertex format goes with one of them, and the pixel shader depends on neither.
static const uint32_t kSkinnings[] = {0x21d7b000, 0xf68ac000, 0x77231000}; // by four bones, one, two
inline std::vector<uint32_t> skinned(std::vector<uint32_t> words, uint32_t skinning) {
    const auto at = std::find(words.begin(), words.end(), kMatrixMap);
    if (at != words.begin() && at != words.end())
        at[-1] = skinning;
    return words;
}
// The kind of a draw's words; false when they are not of a costume's cloth (hair, skin): its color comes by FColorMaskAlbedoMapModulate (835c4000),
// and its pixel shader is PS_MaterialStd or PS_DeferredLighting_GBufferPass.
inline bool cloth_kind(const std::vector<uint32_t> &words, ClothKind &out) {
    if (!has(words, 0x835c4000) || (!has(words, 0x5d44b000) && !has(words, 0x9ba69000)))
        return false;
    for (unsigned k = 0; k < 12; k++)
        if (cloth_words(words, {k / 4, k % 4}) == words)
            return out = {k / 4, k % 4}, true;
    return false;
}

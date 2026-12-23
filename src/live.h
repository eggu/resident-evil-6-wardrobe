// Pure rules of live textures (RE5 Wardrobe's live_textures.cpp, for RE6): which file level a loaded texture's level 0
// is (the game drops top mips by its quality setting), whether all its levels match the file, how a level's rows are
// copied, which shown costume paints a texture, and how long a replaced Direct3D texture is kept. tests/test_live.cpp.
#pragma once
#include <cstddef>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "parts.h"

// The file level whose size is the live texture's level 0, or -1 (the game keeps the aspect: width and height drop
// together).
inline int live_first_level(const TexInfo &file, int width, int height) {
    for (int k = 0; k < file.mips; k++) {
        int w = file.width >> k, h = file.height >> k;
        if ((w > 1 ? w : 1) == width && (h > 1 ? h : 1) == height)
            return k;
    }
    return -1;
}
// Every live level i (its width and height) is file level first + i; the live texture has no more levels than the
// file has from there.
inline bool live_levels_match(const TexInfo &file, int first, const std::vector<std::pair<int, int>> &levels) {
    if (first < 0 || levels.empty() || first + (int)levels.size() > file.mips)
        return false;
    for (size_t i = 0; i < levels.size(); i++) {
        int w = file.width >> (first + i), h = file.height >> (first + i);
        if (levels[i].first != (w > 1 ? w : 1) || levels[i].second != (h > 1 ? h : 1))
            return false;
    }
    return true;
}
// A level is copied as rows of 4x4 blocks (the locked pitch may be wider than a row); a level the file keeps short
// (the game's 2x2 and 1x1) is not copied: 0 rows.
struct LevelRows {
    size_t rows = 0, bytes = 0; // rows of blocks, bytes per row
};
inline LevelRows level_rows(uint8_t format, int width, int height, size_t have) {
    LevelRows r;
    size_t full = tex_level_size(format, width, height);
    if (!full || have < full)
        return r;
    int h = height > 1 ? height : 1;
    r.rows = (size_t)(h + 3) / 4, r.bytes = full / r.rows;
    return r;
}
// Of the costumes the players wear now, the one whose look a texture of `file` takes: the first that loads that file
// and paints that texture (its own archive, or a borrowed texture set's head maps). npos: none of them.
inline size_t live_painter(const std::string &file, const std::string &texture, const std::vector<std::pair<int, uint8_t>> &shown) {
    for (size_t i = 0; i < shown.size(); i++)
        for (const CostumeArchive &a : costume_archives(shown[i].first, shown[i].second))
            if (a.file == file && archive_paints(a, texture))
                return i;
    return (size_t)-1;
}
// Whether the worker sends a texture's look. `shown`: the look the loaded texture object has now (its key, "" as
// loaded), null when unknown (never painted, or the object was loaded anew since: it then has its archive's look, which
// may be an older composed one). `paintable`: the costume's part data or tints name the texture.
inline bool live_send(const std::string &want, const std::string *shown, bool paintable) {
    return shown ? *shown != want : paintable || !want.empty();
}
// Replaced Direct3D textures stay alive this many frames (draw commands already queued may still name them), then
// are released, oldest first (RE5's rule).
static const unsigned kRetireFrames = 600;
template <typename T> struct RetireList {
    std::vector<std::pair<T, unsigned>> items;
    void add(T t) { items.emplace_back(t, kRetireFrames); }
    // One frame: the ones whose time is up, removed from the list, for the caller to release.
    std::vector<T> tick() {
        std::vector<T> out;
        for (size_t i = 0; i < items.size();)
            if (items[i].second-- == 0)
                out.push_back(items[i].first), items.erase(items.begin() + i);
            else
                i++;
        return out;
    }
};
// A texture the Tint list points at blinks for kBlinkFrames, its lit look every other kBlinkStep frames (RE5: 8 s).
static const unsigned kBlinkFrames = 480, kBlinkStep = 15;
inline bool blink_lit(unsigned frame) { return frame < kBlinkFrames && (frame / kBlinkStep) % 2 == 0; }
inline bool blink_done(unsigned frame) { return frame >= kBlinkFrames; }

// Whether `now` (a mod chosen since) differs from `old` (the archive the game read) in textures alone (RE5 Wardrobe's
// live variant change): every other entry the same (same(o, n): equal content) and none added or missing. `changed`:
// the lower-case paths of the textures `now` holds that `old` lacks or holds otherwise. Those can be put into the
// loaded textures at once; anything more needs the game to load the costume again.
template <typename Same>
inline bool texture_only(const std::vector<ArcEntry> &old, const std::vector<ArcEntry> &now, Same same, std::set<std::string> &changed) {
    changed.clear();
    auto find = [](const std::vector<ArcEntry> &v, const ArcEntry &e) -> long {
        for (size_t i = 0; i < v.size(); i++)
            if (v[i].type == e.type && v[i].path == e.path)
                return (long)i;
        return -1;
    };
    for (size_t j = 0; j < now.size(); j++) {
        long i = find(old, now[j]);
        if (now[j].type == kTexType) {
            if (i < 0 || !same((size_t)i, j))
                changed.insert(lower(now[j].path));
        } else if (i < 0 || old[(size_t)i].size != now[j].size || !same((size_t)i, j))
            return false;
    }
    for (const ArcEntry &e : old)
        if (e.type != kTexType && find(now, e) < 0)
            return false;
    return true;
}

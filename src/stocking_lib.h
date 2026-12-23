// RE5 Wardrobe's stocking library (Wardrobe\_stockings_lib, made by its tools/stocking_lib.py) and a costume's
// coordinate map (tools/re6_stockings.py), read from bytes: the caller reads the files (the game through its own file
// calls, the host tests from memory). Pure: tests/test_stockings.cpp.
//
// patterns.ini: [<name>] Kind (material|pattern), Tile, Around (whole repeats round the leg), Height (one repeat down
//   the leg, model units), Shade, Relief, Depth (the panel's Pattern depth at first), Ground, Denier, Gloss, Stretch (its panel start), SpecWhite, Iridescent, Path; [Patterns] Oversample.
//   tiles/<tile>/<opacity|height|gloss>_<n>.z at every power-of-two n from 8 to 1024; a tile of separate shapes also
//   anchoru_<n>.z and anchorv_<n>.z (each texel's offset to its shape's center).
// cuts.ini: [<name>] Band, BandHeight, BandAt, BandColor, Strap, StrapWidth, StrapRepeat, Piece, PieceWidth,
//   PieceHeight, PieceAt, PieceDrop, Tights, Panty, LineDensity, Crotch, Seam; [Cuts] BandRepeats, Straps, Shade, Soft,
//   Thickness, Round, Cast (the trims' thickness, their edges' rounding, the shadow beside them; HemThickness, HemCast: a body's edges).
//   trims/<trim>/<opacity|height|gloss>.z.
// A .z map: u32 size, u32 width, u32 height, then the zlib stream of 8-bit texels.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "arc.h"

namespace stocking_lib {
// ---- [section] key=value ----
struct Ini {
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::vector<std::string> order; // the sections as the file lists them
    static std::string trim(const std::string &s) {
        size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    }
    void parse(const std::string &text) {
        std::string section;
        for (size_t at = 0; at < text.size();) {
            size_t end = text.find('\n', at);
            std::string line = trim(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
            at = end == std::string::npos ? text.size() : end + 1;
            if (line.size() > 1 && line[0] == '[' && line.back() == ']') {
                section = line.substr(1, line.size() - 2);
                if (!sections.count(section))
                    order.push_back(section);
                sections[section];
            } else if (size_t eq = line.find('='); eq != std::string::npos && !section.empty() && line[0] != ';') {
                sections[section][trim(line.substr(0, eq))] = trim(line.substr(eq + 1));
            }
        }
    }
    bool has(const std::string &section) const { return sections.count(section) != 0; }
    std::string get(const std::string &section, const std::string &key, const std::string &fallback = "") const {
        auto s = sections.find(section);
        if (s == sections.end())
            return fallback;
        auto k = s->second.find(key);
        return k == s->second.end() ? fallback : k->second;
    }
    float num(const std::string &section, const std::string &key, float fallback) const {
        std::string v = get(section, key);
        char *end = nullptr;
        float f = strtof(v.c_str(), &end);
        return v.empty() || *end || !std::isfinite(f) ? fallback : f;
    }
};

// ---- 8-bit maps ----
struct Map8 {
    int w = 0, h = 0;
    std::vector<uint8_t> v;
};
inline bool map8_read(const std::vector<uint8_t> &file, Map8 &out) {
    uint32_t head[3];
    if (file.size() < 12)
        return false;
    memcpy(head, file.data(), 12);
    if (!head[1] || !head[2] || head[0] != (uint64_t)head[1] * head[2] || head[0] > (64u << 20))
        return false;
    out.w = (int)head[1], out.h = (int)head[2];
    return zlib_inflate(file.data() + 12, file.size() - 12, head[0], out.v);
}
// Bilinear lookup at (u, v) in 0..1 of the map (0..1 out); an axis that does not wrap is clamped and gives 0 outside
// 0..1 (RE5's sample).
inline float sample(const Map8 &t, float u, float v, bool wrapU, bool wrapV) {
    if (t.v.empty() || (!wrapU && (u < 0 || u > 1)) || (!wrapV && (v < 0 || v > 1)))
        return 0;
    float x = u * t.w - 0.5f, y = v * t.h - 0.5f;
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    auto wrap = [](int i, int n) { return ((i % n) + n) % n; };
    auto ix = [&](int i) { return wrapU ? wrap(i, t.w) : std::clamp(i, 0, t.w - 1); };
    auto iy = [&](int i) { return wrapV ? wrap(i, t.h) : std::clamp(i, 0, t.h - 1); };
    const uint8_t *r0 = &t.v[(size_t)iy(y0) * t.w], *r1 = &t.v[(size_t)iy(y0 + 1) * t.w];
    int xa = ix(x0), xb = ix(x0 + 1);
    float top = r0[xa] + (r0[xb] - r0[xa]) * fx, low = r1[xa] + (r1[xb] - r1[xa]) * fx;
    return (top + (low - top) * fy) / 255.0f;
}
// The texel the point falls in (wrapped both ways): anchor maps are not blended.
inline uint8_t nearest(const Map8 &t, float u, float v) {
    int x = (int)std::floor(u * t.w), y = (int)std::floor(v * t.h);
    return t.v[(size_t)(((y % t.h) + t.h) % t.h) * t.w + ((x % t.w) + t.w) % t.w];
}
// The tile size the bake picks: oversample tile pixels per texel over one repeat, a power of two from 8 to 1024.
inline int tile_size(float repeatHeight, float texel, float oversample) {
    float perTile = texel > 0 ? repeatHeight / texel * oversample : 1024;
    int n = 8;
    while (n < 1024 && n < perTile)
        n *= 2;
    return n;
}
// A base fabric's density gain: 255 over the middle value of what its opacity map covers at all (RE5 took it over the
// costume's laid-out map; the tile's own texels give the same middle).
inline float density_gain(const Map8 &opacity) {
    std::vector<uint8_t> v;
    for (size_t i = 0; i < opacity.v.size(); i += 7)
        if (opacity.v[i] > 5)
            v.push_back(opacity.v[i]);
    if (v.empty())
        return 1;
    std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
    return 255.0f / v[v.size() / 2];
}

// ---- The library's entries ----
// Cuts the generator draws: a thigh-high's band, garter (band, straps, clasps) or lone piece (a bow on the band), and
// tights cuts.
inline bool cut_supported(const Ini &cuts, const std::string &name) {
    return cuts.has(name) && name != "Cuts" && (!cuts.get(name, "Band").empty() || cuts.num(name, "Tights", 0) != 0);
}
// A tights cut (Tights=1: a control top, a girdle line, a crotchless pantyhose) keeps the stocking above its band; the
// others are a thigh-high's top.
inline bool cut_for_tights(const Ini &cuts, const std::string &name) { return cuts.num(name, "Tights", 0) != 0; }
// Fabrics whose shine has a hue of its own (SpecWhite, Iridescent: pearl, iridescent) are left out: RE6's specular
// maps are gray, so they would be a glossy sheer.
inline std::vector<std::string> pattern_names(const Ini &patterns, bool material) {
    std::vector<std::string> out;
    for (const std::string &s : patterns.order)
        if (s != "Patterns" && (patterns.get(s, "Kind") == "material") == material && patterns.get(s, "SpecWhite").empty() &&
            patterns.get(s, "Iridescent").empty())
            out.push_back(s);
    return out;
}
inline std::vector<std::string> cut_names(const Ini &cuts, bool tights) {
    std::vector<std::string> out;
    for (const std::string &s : cuts.order)
        if (cut_supported(cuts, s) && cut_for_tights(cuts, s) == tights)
            out.push_back(s);
    return out;
}
} // namespace stocking_lib

// ---- A costume's coordinate map (tools/re6_stockings.py) ----
// Per texel: turn round the leg (0..1, 0 the back, 0.5 the front), length along it and radius (model units); length
// below -60 means off the legs.
// The three planes stay in the unpacked buffer (u16 each), summed along their rows in place: one copy of the map in
// memory (24 MB for a 2048 texture).
// A body map (tools/re6_stocking_body.py) has two more planes: zone (0 the arms and hands, else the torso) and along.
struct LegCoords {
    int width = 0, height = 0, planes = 3;
    std::vector<uint8_t> raw;
    uint16_t at(int plane, size_t i) const {
        uint16_t v;
        memcpy(&v, raw.data() + ((size_t)plane * width * height + i) * 2, 2);
        return v;
    }
    bool on(size_t i) const { return at(1, i) != 0; }
    float turn_at(size_t i) const { return at(0, i) / 65536.0f; }
    float length_at(size_t i) const { return at(1, i) / 256.0f - 64; }
    float radius_at(size_t i) const { return at(2, i) / 64.0f; }
    bool torso_at(size_t i) const { return planes > 3 && at(3, i) != 0; }
    float along_at(size_t i) const { return planes > 4 ? at(4, i) / 256.0f - 32 : 0; }
};
// False when the file does not read.
inline bool leg_coords_read(const std::vector<uint8_t> &file, LegCoords &out) {
    uint32_t head[3];
    if (file.size() < 12)
        return false;
    memcpy(head, file.data(), 12);
    uint64_t plane = (uint64_t)head[1] * head[2] * 2;
    if (!head[1] || !head[2] || (head[0] != plane * 3 && head[0] != plane * 5) || head[0] > (160u << 20))
        return false;
    if (!zlib_inflate(file.data() + 12, file.size() - 12, head[0], out.raw))
        return false;
    out.width = (int)head[1], out.height = (int)head[2], out.planes = (int)(head[0] / plane);
    for (size_t row = 0; row < (size_t)out.height * out.planes; row++) { // each row was stored as differences from the texel before
        uint8_t *p = out.raw.data() + row * out.width * 2;
        uint16_t sum = 0, v;
        for (int x = 0; x < out.width; x++, p += 2) {
            memcpy(&v, p, 2);
            sum = (uint16_t)(sum + v);
            memcpy(p, &sum, 2);
        }
    }
    return true;
}

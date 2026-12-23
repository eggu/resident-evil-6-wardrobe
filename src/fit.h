// Fit: a body made on one woman's figure put on another's. The game's women share one skeleton and height, but not their
// measures: at each height a ring round the trunk, a leg or an arm (its box) goes over to the wearer's. Inside the box
// points keep their share of it; what lies farther out (skirts, capes, sleeves, ornaments) moves with the box's side as a
// whole, so cloth keeps its distance and its shape. The neck, the hands' ends and the feet stay, where other models join.
// Sherry's rings are from her skin, Helena's from her fitted shirt and leg skin, Ada's hips and legs from her costume A
// (its trousers; the rest from her skin, 2026-12-23). Her other costumes' bodies are slimmer there: kSlimAda, only to fit from. Before the user's own Body shape (figure.h). Used for costume mods that name the body they are made on
// (modinfo.ini Body=Sherry). Pure: tests/test_fit.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include "dxt.h"
#include "outfit.h"

namespace fit {

struct Box {
    double in, out, front, back; // of an arm: its bottom and top y
};
struct Ring {
    double at; // y; along an arm |x|
    Box of[4]; // Helena, Sherry, Ada, and the bodies of Ada's other costumes
};
static const Ring kTrunk[] = { // height; Helena, Sherry, Ada, Ada's slim ones: inner |x|, outer |x|, front z, back z
    {76, {{0, 15.5, 7.4, -9.4}, {0, 15.4, 7.2, -9.3}, {0, 15.8, 7.6, -9.5}, {0, 14.6, 7.5, -9.4}}},
    {83, {{0, 16.6, 7.6, -10.3}, {0, 16.4, 7.5, -9.8}, {0, 16.9, 7.9, -10.1}, {0, 15.5, 7.8, -10.4}}},
    {89, {{0, 16.5, 7.4, -12.4}, {0, 16.3, 7.1, -11.8}, {0, 17.1, 8, -12.4}, {0, 15.7, 7.9, -12.1}}},
    {95, {{0, 15.3, 8.5, -12.9}, {0, 15.15, 8, -12.5}, {0, 16.4, 8.6, -13}, {0, 15.4, 8.8, -12.5}}},
    {98, {{0, 14.9, 8.9, -12.3}, {0, 14.6, 8.4, -11.8}, {0, 15.7, 8.8, -12.3}, {0, 14.7, 8.9, -11.9}}},
    {104, {{0, 13.9, 9, -10.4}, {0, 13.5, 8.6, -9.2}, {0, 13.7, 9, -9.8}, {0, 13.2, 9, -9.2}}},
    {110, {{0, 11.9, 9.1, -7.4}, {0, 11.65, 8.7, -6.7}, {0, 11.6, 9, -7.3}, {0, 11.4, 9, -7.1}}},
    {113, {{0, 11.2, 9, -6.8}, {0, 11, 8.9, -6.4}, {0, 10.4, 8.6, -6.9}, {0, 10.4, 8.6, -6.9}}},
    {119, {{0, 10.9, 10, -7.2}, {0, 11.4, 9.6, -6.9}, {0, 11.1, 8.6, -7.2}, {0, 11.1, 8.6, -7.2}}},
    {122, {{0, 11.3, 11.1, -7.8}, {0, 11.7, 9.8, -7.3}, {0, 11.9, 9.2, -8}, {0, 11.9, 9.2, -8}}},
    {125, {{0, 11.8, 12.5, -8.6}, {0, 12, 10.7, -7.9}, {0, 12.5, 10.3, -8.8}, {0, 12.5, 10.3, -8.8}}},
    {128, {{0, 12.6, 12.5, -9.4}, {0, 13, 11.3, -9.2}, {0, 13.3, 11.4, -9.9}, {0, 13.3, 11.4, -9.9}}},
    {131, {{0, 13.8, 11.1, -10}, {0, 13.9, 10, -10}, {0, 14.4, 10, -10.6}, {0, 14.4, 10, -10.6}}},
    {134, {{0, 15.3, 8.4, -10.2}, {0, 15.3, 7.4, -10.2}, {0, 15.6, 7.5, -10.7}, {0, 15.6, 7.5, -10.7}}},
    {138, {{0, 19, 4.8, -9.7}, {0, 19, 4.8, -9.7}, {0, 19, 4.8, -9.9}, {0, 19, 4.8, -9.9}}},
    {143, {{0, 19, 3, -9}, {0, 19, 3, -9}, {0, 19, 3, -9}, {0, 19, 3, -9}}},
};
static const Ring kLeg[] = { // height; Helena, Sherry, Ada, Ada's slim ones: inner |x|, outer |x|, front z, back z
    {12, {{5, 11, 2, -7.3}, {5, 11, 2, -7.3}, {5, 11, 2, -7.3}, {5, 11, 2, -7.3}}},
    {16, {{5.5, 11.1, 1, -7.5}, {5.5, 11.1, 1, -7.5}, {5.5, 11.1, 1, -7.5}, {5.5, 10.9, 1.1, -7.2}}},
    {22, {{5.4, 11.8, 0.3, -8.1}, {5.4, 11.8, 0.3, -8.1}, {5.4, 11.8, 0.4, -8}, {5.4, 10.9, 0.8, -6.8}}},
    {28, {{4.9, 12.8, 0.4, -9}, {4.9, 12.8, 0.4, -9}, {4.8, 12.9, 1, -8.8}, {4.7, 11.7, 1.2, -7}}},
    {34, {{4.2, 14, 0.7, -10.3}, {4.2, 14, 0.7, -10.3}, {3.9, 14.2, 2.1, -9.2}, {3.8, 12.3, 1.7, -7.9}}},
    {40, {{3.8, 14.6, 1.4, -10.6}, {3.8, 14.6, 1.4, -10.6}, {3.7, 14.3, 2.2, -9.4}, {3.3, 12.8, 2, -8.6}}},
    {46, {{3.8, 14.4, 2.6, -9.8}, {3.8, 14.2, 2.4, -9.8}, {3.8, 13.9, 3.1, -8.9}, {3.5, 12.6, 2.5, -8.4}}},
    {52, {{3.4, 13.3, 4.2, -8.3}, {3.4, 13.1, 3.9, -8.1}, {3.3, 13, 4.8, -7.4}, {3.3, 12, 3.9, -7.5}}},
    {58, {{2.6, 12.9, 4.8, -7.2}, {2.6, 12.5, 4.5, -6.8}, {2.6, 12.8, 5.3, -6.9}, {2.6, 11.7, 4.6, -6.7}}},
    {64, {{2.5, 13.7, 6, -7.7}, {2.5, 13.1, 5.8, -7.5}, {2.5, 13.7, 6.3, -7.5}, {2.4, 12.4, 6.3, -7.4}}},
    {70, {{1.8, 14.7, 6.9, -8.8}, {1.8, 14.4, 6.7, -8.5}, {1.8, 14.7, 7.1, -8.6}, {1.8, 13.6, 7.1, -8.6}}},
    {76, {{1.2, 15.5, 7.4, -9.4}, {1.2, 15.4, 7.2, -9.3}, {1.2, 15.8, 7.6, -9.5}, {1.2, 14.6, 7.5, -9.4}}},
    {83, {{0, 16.6, 7.6, -10.3}, {0, 16.4, 7.5, -9.8}, {0, 16.9, 7.9, -10.1}, {0, 15.5, 7.8, -10.4}}},
};
static const Ring kArm[] = { // |x| along the arm; Helena, Sherry, Ada, Ada's slim ones: bottom y, top y, front z, back z
    {19, {{136, 144, 1.7, -7.1}, {136, 144, 1.7, -7.1}, {136, 144, 1.7, -7.1}, {136, 144, 1.7, -7.1}}},
    {25, {{136.3, 143.7, 1.9, -6.8}, {136.3, 143.7, 1.9, -6.8}, {136, 142.9, 1.3, -6.8}, {136, 142.9, 1.3, -6.8}}},
    {30, {{136.7, 143.5, 1.9, -6.1}, {136.7, 143.5, 1.9, -6.1}, {136.3, 142.6, 1.2, -6.1}, {136.3, 142.6, 1.2, -6.1}}},
    {35, {{137.2, 143.3, 1.6, -5.3}, {137.2, 143.3, 1.6, -5.3}, {136.8, 143, 1.2, -5.2}, {136.8, 143, 1.2, -5.2}}},
    {40, {{136.9, 144, 2.2, -6}, {136.9, 144, 2.2, -6}, {136.8, 143.5, 1.5, -5.3}, {136.8, 143.5, 1.5, -5.3}}},
    {45, {{136.9, 143.9, 2.1, -6.2}, {136.9, 143.9, 2.1, -6.2}, {137.1, 143.5, 1.3, -5.6}, {137.1, 143.5, 1.3, -5.6}}},
    {50, {{137.9, 143.3, 1.3, -5.6}, {137.9, 143.3, 1.3, -5.6}, {138.1, 143.3, 0.8, -5.4}, {138.1, 143.3, 0.8, -5.4}}},
    {56, {{138.8, 142.9, 0.9, -5}, {138.8, 142.9, 0.9, -5}, {138.9, 142.9, 0.7, -5}, {138.9, 142.9, 0.7, -5}}},
    {61, {{139.2, 142.7, 0.9, -4.5}, {139.2, 142.7, 0.9, -4.5}, {139.2, 142.7, 0.9, -4.5}, {139.2, 142.7, 0.9, -4.5}}},
};
static const int kSlimAda = 3;
static const int kAdaA = 106; // made on: Ada's costume A
inline int made_on(int character, int costume) { return character == 6 && costume == 0 ? kAdaA : character; }
inline int woman(int character) { return character == 1 ? 0 : character == 5 ? 1 : character == 6 || character == kAdaA ? 2 : -1; }
inline double ease(double t) {
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
template <size_t N> Box box_at(const Ring (&rows)[N], double at, int who) {
    size_t i = 0;
    while (i + 2 < N && at > rows[i + 1].at)
        i++;
    const Box &a = rows[i].of[who], &b = rows[i + 1].of[who];
    double k = std::clamp((at - rows[i].at) / (rows[i + 1].at - rows[i].at), 0.0, 1.0); // straight, as every ring's box is: both women's bend alike
    auto mix = [&](double p, double q) { return p + (q - p) * k; };
    return {mix(a.in, b.in), mix(a.out, b.out), mix(a.front, b.front), mix(a.back, b.back)};
}
// v from the span lo..hi to lo2..hi2; outside it moves as the nearer end does.
inline double span(double v, double lo, double hi, double lo2, double hi2) {
    return v <= lo ? v + lo2 - lo : v >= hi ? v + hi2 - hi : lo2 + (v - lo) * (hi2 - lo2) / (hi - lo);
}
// A bind-pose point of a body made on `from`'s figure (made_on), on `to`'s (character numbers; another one: as it is).
inline outfit::Vec3 fitted(const outfit::Vec3 &p, int from, int to) {
    int a = woman(from), b = woman(to);
    if (a < 0 || b < 0 || a == b)
        return p;
    if (from == 6)
        a = kSlimAda;
    double x = std::fabs(p.x), side = p.x < 0 ? -1 : 1;
    Box s = box_at(kTrunk, p.y, a), t = box_at(kTrunk, p.y, b);
    double neck = ease((142 - p.y) / 8);
    outfit::Vec3 trunk{x + (span(x, 0, s.out, 0, t.out) - x) * neck, p.y, p.z + (span(p.z, s.back, s.front, t.back, t.front) - p.z) * neck};
    s = box_at(kLeg, p.y, a), t = box_at(kLeg, p.y, b);
    double inner = s.in > 0.01 && x < s.in ? x * t.in / s.in : span(x, s.in, s.out, t.in, t.out); // between the legs: to nothing in the middle
    outfit::Vec3 leg{inner, p.y, span(p.z, s.back, s.front, t.back, t.front)};
    s = box_at(kArm, x, a), t = box_at(kArm, x, b);
    outfit::Vec3 arm{x, span(p.y, s.in, s.out, t.in, t.out), span(p.z, s.back, s.front, t.back, t.front)};
    double k = ease((82 - p.y) / 6), m = ease((x - 14) / 7) * ease((p.y - 116) / 8);
    auto mix = [&](double u, double v, double w) { return (u + (v - u) * k) * (1 - m) + w * m; };
    return {side * mix(trunk.x, leg.x, arm.x), mix(trunk.y, leg.y, arm.y), mix(trunk.z, leg.z, arm.z)};
}


// ---- Skin ----
// The skin of a body is the woman's it was made on: its color map is brought to the wearer's tone, one gain a channel, so
// the chest and arms go with her own neck and face. The pores, veins and shading stay the map's own.
struct Skin {
    const char *map; // the end of its path, lower case
    int of;          // whose: 0 Helena, 1 Sherry, 2 Ada
    float tone[3];   // red, green, blue against Sherry's body map, at the same places on the body
};
// Medians, 2026-12-23. The faces' maps: a body shows their neck below the head (Ada EX1, the neck base of a chest pair).
static const Skin kSkins[] = {
    {"\\pl0510_21_body_bm", 1, {1, 1, 1}},
    {"\\pl0520_22_hand_bm", 1, {0.977f, 0.967f, 0.966f}},
    {"\\pl0590_00skin_bm", 1, {0.983f, 0.948f, 0.93f}},
    {"\\pl0590_01skin_bm", 1, {0.987f, 0.888f, 0.874f}},
    {"\\pl0110_23_skin_bm", 0, {0.925f, 0.831f, 0.829f}},
    {"\\pl0100_00face_bm", 0, {1.02f, 0.92f, 0.925f}},
    {"\\pl0620_skin_bm", 2, {1.031f, 0.984f, 0.82f}},
    {"\\pl0620_hand_bm", 2, {1.031f, 0.984f, 0.82f}},
    {"\\pl0690_16_arm_bm", 2, {1.048f, 1.032f, 1.017f}},
    {"\\pl0670_16_arm_bm", 2, {1.064f, 1.051f, 1.045f}},
    {"\\pl0690_00face_bm", 2, {1.09f, 1.12f, 1.07f}},
};
// The wearers' tones on the same scale when their own heads cannot be read: the game's heads at the neck (neck_tone).
static const float kWearers[3][3] = {{1.05f, 0.99f, 0.95f}, {1, 1, 1}, {1.05f, 1.08f, 1.09f}};
// A part of the neck its tone is read from: heights, how far to the sides, and Sherry's colors there. How bright the skin
// is comes from the hem, where the body goes on; its hue from the throat, the part one sees (the hem has the reddish
// collar bones, and the face above is redder). The throat's row is set so that the shoulders have the throat's hue on
// screen, for both heads of Ada and Helena's two (2026-12-23).
struct NeckPart {
    double low, high, wide;
    float sherry[3];
};
static const NeckPart kHem = {139, 143.5, 9, {168.5f, 129.5f, 115}}, kThroat = {141, 146, 1.5, {165, 127, 115}};
inline float brightness(const float (&c)[3]) { return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2]; }
// Who a costume is made on (made_on) and who wears it, with the tone of the wearer's own neck (0: not known).
struct Fits {
    int first = 0, second = 0;
    float neck[3] = {};
};

inline const Skin *skin_map(const std::string &low) {
    for (const Skin &s : kSkins) {
        const size_t n = strlen(s.map);
        if (low.size() >= n && !low.compare(low.size() - n, n, s.map))
            return &s;
    }
    return nullptr;
}
// The gains of a texture on a body made on `fits.first` and worn by `fits.second`; false: not skin, or the same woman's.
inline bool skin_gain(const std::string &path, const Fits &fits, float (&gain)[3]) {
    const int a = woman(fits.first), b = woman(fits.second);
    const Skin *s = a < 0 || b < 0 || a == b ? nullptr : skin_map(lower(path));
    if (!s || s->of == b)
        return false;
    for (int i = 0; i < 3; i++)
        gain[i] = (fits.neck[i] > 0 ? fits.neck[i] : kWearers[b][i]) / s->tone[i];
    return true;
}
// The colors of `map` (its top level) over the front of `mats` in a part of the neck, added to `out`.
inline void neck_texels(const outfit::Model &m, const std::set<uint32_t> &mats, const std::vector<uint8_t> &map, const NeckPart &part, std::vector<float> (&out)[3]) {
    TexInfo t;
    if (!tex_parse(map.data(), map.size(), t) || (t.format != kTexDxt1 && t.format != kTexDxt5))
        return;
    const size_t block = t.format == kTexDxt1 ? 8 : 16, wide = ((size_t)t.width + 3) / 4, high = ((size_t)t.height + 3) / 4;
    for (uint32_t i = 0; i < m.meshes; i++) {
        const size_t o = m.row(i);
        const uint32_t word = outfit::rd<uint32_t>(m.d, o + 4), stride = m.d[o + 10], off = outfit::rd<uint32_t>(m.d, o + 16);
        if (!mats.count(word >> 12 & 0xfff) || !(word >> 24 & 1) || outfit::rd<uint16_t>(m.d, o) != outfit::kDrawn ||
            !outfit::skin_format(outfit::rd<uint32_t>(m.d, o + 20)) || stride < 24)
            continue;
        const uint32_t first = outfit::rd<uint32_t>(m.d, o + 24), n = outfit::rd<uint32_t>(m.d, o + 28);
        for (uint32_t k = 0; k + 2 < n; k += 3) { // all over the triangles: the corners alone lie in the folds
            outfit::Vec3 c[3];
            double uv[3][2], longest = 0;
            bool whole = true;
            for (int e = 0; e < 3; e++) {
                const size_t at = m.vb + off + (size_t)outfit::rd<uint16_t>(m.d, m.ib + (first + k + (uint32_t)e) * 2) * stride;
                c[e] = m.position(at);
                for (int a = 0; a < 2; a++)
                    uv[e][a] = outfit::half(outfit::rd<uint16_t>(m.d, at + 20 + (size_t)a * 2)), whole = whole && std::isfinite(uv[e][a]);
            }
            for (int e = 0; e < 3; e++)
                longest = std::max(longest, std::hypot(c[e].x - c[(e + 1) % 3].x, c[e].y - c[(e + 1) % 3].y, c[e].z - c[(e + 1) % 3].z));
            if (!whole || std::min({c[0].y, c[1].y, c[2].y}) > part.high || std::max({c[0].y, c[1].y, c[2].y}) < part.low)
                continue;
            const int parts = std::clamp((int)std::ceil(longest / 0.3), 1, 32);
            for (int a = 0; a < parts; a++)
                for (int b = 0; a + b < parts; b++) {
                    const double f = (a + 1 / 3.0) / parts, g = (b + 1 / 3.0) / parts, h = 1 - f - g;
                    const outfit::Vec3 p{c[0].x * h + c[1].x * f + c[2].x * g, c[0].y * h + c[1].y * f + c[2].y * g, c[0].z * h + c[1].z * f + c[2].z * g};
                    if (p.y < part.low || p.y > part.high || std::fabs(p.x) > part.wide || p.z < outfit::kAxisZ || outfit::axis_r(p) > 9)
                        continue;
                    size_t cell[2];
                    for (int axis = 0; axis < 2; axis++) {
                        const double w = uv[0][axis] * h + uv[1][axis] * f + uv[2][axis] * g;
                        cell[axis] = std::min((axis ? high : wide) - 1, (size_t)((w - std::floor(w)) * (double)(axis ? high : wide)));
                    }
                    const Palette q = palette_of(&map[t.offsets[0] + (cell[1] * wide + cell[0]) * block + (block - 8)], block == 8);
                    for (int ch = 0; ch < 3; ch++) {
                        float sum = 0;
                        for (int e = 0; e < 16; e++)
                            sum += q.color[q.bits >> e * 2 & 3][ch];
                        out[ch].push_back(sum / 16);
                    }
                }
        }
    }
}
// The tone of the wearer's neck against Sherry's, from the head she has on (the game's or a mod's) or, when that ends at
// the jaw (Helena EX1's), from her own body's neck. False, and `tone` as it was: neither can be read.
inline bool neck_tone(const outfit::Sources &src, const outfit::Unpack &unpack, float (&tone)[3]) {
    std::vector<float> hem[3], throat[3];
    auto sample = [&](const outfit::Model &m, const outfit::Mrl &mrl) {
        std::map<std::string, std::set<uint32_t>> maps;
        for (uint32_t i = 0; i < m.materials; i++) {
            const int at = mrl.find(m.material_hash(i));
            const std::string map = at >= 0 ? lower(mrl.main_map((uint32_t)at)) : "";
            if (map.find("face") != map.npos || map.find("skin") != map.npos)
                maps[map].insert(i);
        }
        std::vector<uint8_t> tex;
        for (const auto &map : maps) {
            bool found = false;
            for (size_t t = 0; t < src.tables.size() && !found; t++)
                for (size_t i = 0; i < src[(int)t].size() && !found; i++)
                    if (src[(int)t][i].type == kTexType && src[(int)t][i].path.size() > map.first.size() &&
                        lower(src[(int)t][i].path.substr(src[(int)t][i].path.rfind('\\') + 1)) == map.first)
                        found = unpack((int)t, i, tex);
            if (found)
                neck_texels(m, map.second, tex, kHem, hem), neck_texels(m, map.second, tex, kThroat, throat);
        }
        return hem[0].size() >= 8 && throat[0].size() >= 8;
    };
    outfit::Model model;
    outfit::Mrl mrl;
    if (outfit::head_model(src, unpack, model, mrl) < 0 || !sample(model, mrl)) {
        outfit::Sources own = src;
        own.head = src.receiver, own.headSets.clear();
        for (const auto &set : src.receiverSets)
            own.headSets.push_back(set.second);
        outfit::Model body;
        outfit::Mrl bodyMrl;
        if (outfit::head_model(own, unpack, body, bodyMrl) < 0 || !sample(body, bodyMrl))
            return false;
    }
    auto against = [](std::vector<float> (&colors)[3], const NeckPart &part, float (&out)[3]) {
        for (int i = 0; i < 3; i++) {
            std::nth_element(colors[i].begin(), colors[i].begin() + (long)colors[i].size() / 2, colors[i].end());
            out[i] = colors[i][colors[i].size() / 2] / part.sherry[i];
        }
    };
    float bright[3], hue[3];
    against(hem, kHem, bright), against(throat, kThroat, hue);
    if (brightness(hue) <= 0)
        return false;
    for (int i = 0; i < 3; i++)
        tone[i] = std::clamp(hue[i] * brightness(bright) / brightness(hue), 0.6f, 1.5f);
    return true;
}
// A DXT1 color map times `gain`, on its blocks' endpoints (the texels keep their places between them); false: not one.
inline bool tone(std::vector<uint8_t> &tex, const float gain[3]) {
    TexInfo t;
    if (!tex_parse(tex.data(), tex.size(), t) || t.format != kTexDxt1)
        return false;
    for (int level = 0; level < t.mips; level++)
        for (size_t at = t.offsets[level], end = at + t.sizes[level]; at + 8 <= end; at += 8) {
            Palette p = palette_of(&tex[at], true);
            for (int e = 0; e < 2; e++)
                for (int i = 0; i < 3; i++)
                    p.color[e][i] *= gain[i];
            finish_block(&tex[at], true, p.three, p.color[0], p.color[1], p.bits);
        }
    return true;
}
// Her own chest on the maps a body shows it with: a .skin file (tools/re6_skins.py) holds, per map, the end of its name, its size, format
// and levels, and at each level a rectangle of blocks. False, and `tex` as it was: no such map in it, another size, or damaged.
inline bool patch(std::vector<uint8_t> &tex, const std::string &path, const std::vector<uint8_t> &skin) {
    size_t at = 0;
    auto read = [&](void *to, size_t n) { return n <= skin.size() - at && (memcpy(to, &skin[at], n), at += n, true); };
    uint32_t head[3];
    if (skin.size() < sizeof head || !read(head, sizeof head) || memcmp(head, "WSKN", 4) || head[1] != 1)
        return false;
    std::string p = path;
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) { return (char)tolower(c); });
    for (uint32_t m = 0; m < head[2]; m++) {
        char name[25] = {};
        uint32_t size[4]; // width, height, format, levels
        if (!read(name, 24) || !read(size, sizeof size) || !name[0])
            return false;
        const size_t n = strlen(name), block = size[2] == kTexDxt5 || size[2] == kTexNormal ? 16 : 8;
        TexInfo t;
        const bool named = p.size() > n && !p.compare(p.size() - n, n, name) && p[p.size() - n - 1] == '\\';
        if (named && (!tex_parse(tex.data(), tex.size(), t) || (uint32_t)t.width != size[0] || (uint32_t)t.height != size[1] || t.format != size[2]))
            return false; // another texture mod's map
        std::vector<uint8_t> out = named ? tex : std::vector<uint8_t>();
        for (uint32_t level = 0; level < size[3]; level++) {
            uint32_t r[4]; // x, y, width, height in blocks
            if (!read(r, sizeof r) || r[2] > 4096 || r[3] > 4096 || r[2] * r[3] * block > skin.size() - at)
                return false;
            const size_t from = at, wide = r[2] * block;
            at += wide * r[3];
            if (!named || (int)level >= t.mips)
                continue;
            const uint32_t across = ((uint32_t)std::max(1, t.width >> level) + 3) / 4;
            if (r[0] > across || r[2] > across - r[0])
                return false;
            for (size_t y = 0; y < r[3]; y++) {
                const size_t to = ((r[1] + y) * across + r[0]) * block;
                if (to + wide <= t.sizes[level]) // the last levels are cut short in the game's files
                    memcpy(&out[t.offsets[level] + to], &skin[from + y * wide], wide);
            }
        }
        if (named)
            return tex = std::move(out), true;
    }
    return false;
}
// Every such map in one archive's entries, as new data, with the wearer's own `skin` file on it if there is one. Just before the archive is written: a map is 11 MB, and the
// body and each texture set hold it.
template <typename Unpack> inline bool tone_entries(std::vector<outfit::PlanEntry> &entries, const Fits &fits, const Unpack &unpack,
                                                            const std::vector<uint8_t> &skin = {}) {
    for (outfit::PlanEntry &e : entries) {
        float gain[3];
        const std::string low = e.entry.type == kTexType ? lower(e.entry.path) : std::string();
        const bool toned = !low.empty() && skin_gain(low, fits, gain);
        const bool body = !skin.empty() && (toned || low.find("\\pl0510_21_body_") != std::string::npos); // its _NM and _MM too
        if (!toned && !body)
            continue;
        std::vector<uint8_t> tex;
        if (e.source >= 0 && !unpack(e.source, e.index, tex))
            return false;
        if (e.source < 0)
            tex = e.data;
        const bool patched = body && patch(tex, e.entry.path, skin); // in the map's own tone, so before it
        if ((toned && tone(tex, gain)) || patched) // another format: worn as it is
            e.source = -1, e.data = std::move(tex);
    }
    return true;
}
} // namespace fit

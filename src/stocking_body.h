// A stocking over the body and the hands (RE5 Wardrobe's stocking_neckline.h and stocking_glove.h, and its body and
// glove looks): the torso up to a neckline, the arms to a sleeve length (or sleeveless, cut at the armholes), the
// hands bare or in gloves. Coordinates are the body map's (tools/re6_stocking_body.py): length (the height on the
// torso), |x|, turn, radius and along (|x| less the armhole's). Pure: tests/test_stockings.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include "part_data.h"

namespace body {
// ---- The body's landmarks ([Body] in stockings.ini) ----
constexpr int kEdgeBins = 32;
struct Marks {
    float armX = 0, armLength = 0, pit = 0, neck = 0, top = 0, navel = 0, torsoAround = 1, armAround = 1;
    // NeckEdge: the neck opening's height and radius in kEdgeBins turns from the back (edged: read)
    float edgeH[kEdgeBins] = {}, edgeR[kEdgeBins] = {};
    bool edged = false;
    bool ready() const { return armLength > 0 && top > 0; }
};
// "h,r;h,r;..." (kEdgeBins pairs) into the marks; false when it does not read.
inline bool neck_edge_parse(const std::string &text, Marks &m) {
    const char *p = text.c_str();
    for (int k = 0; k < kEdgeBins; k++) {
        char *end;
        m.edgeH[k] = strtof(p, &end);
        if (end == p || *end != ',')
            return m.edged = false;
        p = end + 1;
        m.edgeR[k] = strtof(p, &end);
        if (end == p || (k + 1 < kEdgeBins ? *end != ';' : *end != 0))
            return m.edged = false;
        p = end + 1;
    }
    return m.edged = true;
}

// ---- Necklines (RE5 stocking_neckline.h): a signed distance per place, above 0 the fabric ----
enum Kind { Crew, Round, Vee, Halter, Cami, Tube, Kinds };
struct ExtraInfo {
    const char *label;
    float low, high, fallback;
};
struct KindInfo {
    const char *key, *label, *value;
    float low, high, fallback;
    bool sleeves; // the body may have sleeves (else it is sleeveless)
    int extras;
    ExtraInfo extra[2];
};
// Heights in model units below the armpit (negative: above it).
inline constexpr KindInfo kKinds[Kinds] = {
    {"", "crew (to the neck)", "", 0, 0, 0, true, 0, {}},
    {"round", "round (scoop)", "neckline size", 0, 1, 0.5f, true, 0, {}},
    {"v", "V neck", "V depth", 0, 1, 0.4f, true, 1, {{"V width", 4, 12, 7}}},
    {"halter", "halter", "neck band", 0.05f, 2, 0.75f, false, 2, {{"front height", -4, 16, 8}, {"back height", -4, 16, 8}}},
    {"cami", "camisole", "strap width", 0.4f, 2.5f, 0.8f, false, 2, {{"front height", -4, 16, 5}, {"back height", -4, 16, 7}}},
    {"tube", "tube top", "front height", -4, 16, 5, false, 1, {{"back height", -4, 16, 7}}},
};
inline int kind_of(const std::string &key) {
    for (int k = 1; k < Kinds; k++)
        if (key == kKinds[k].key)
            return k;
    return key.empty() ? Crew : -1;
}
// Shape numbers (model units), RE5's, fitted on its bodies.
constexpr float kRoundWidth[2] = {7.5f, 12}, kRoundFront[2] = {4, 14}, kRoundBack[2] = {1.5f, 6};
constexpr float kVeeShallow = 5, kVeeBack = 2.5f;
// the band and the panel's top kHalterBandTop under the neck's edge; the band within kHalterNeckR of the axis
constexpr float kHalterNeckX = 3.5f, kHalterSideX = 12, kHalterBandTop = 2.3f, kHalterPanelMin = 3, kHalterNeckR = 6.3f;
constexpr float kHalterSide[2] = {0.6f, 0.5f}, kHalterSlope[2] = {0.5f, 0.75f};
constexpr float kCamiStrapMid = 8.5f, kCamiStrapIn = 4.5f;

struct Place {
    float length = 0, x = 0, turn = 0.5f, radius = 1;
};
inline float smooth01(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3 - 2 * x);
}
inline float front_weight(float turn) { return smooth01((0.62f - std::fabs(turn - 0.5f) * 2) / 0.24f); }
inline float halter_weight(float turn) {
    return std::clamp((kHalterSlope[1] - std::fabs(turn - 0.5f) * 2) / (kHalterSlope[1] - kHalterSlope[0]), 0.0f, 1.0f);
}
inline float strap_x(float armX) { return (kCamiStrapMid + armX - kCamiStrapIn) / 2; }
inline float scoop(float length, float x, float top, float width, float depth, bool round) {
    float v = std::max(top - length, 0.0f);
    if (v <= 0)
        return x - width;
    if (round) {
        float f = (x / width) * (x / width) + (v / depth) * (v / depth) - 1;
        float g = 2 * std::hypot(x / (width * width), v / (depth * depth));
        return f / std::max(g, 1e-3f);
    }
    float k = width / depth, line = (x - width * (1 - v / depth)) / std::sqrt(1 + k * k);
    return v > depth ? std::max(line, v - depth) : line;
}
inline float top_edge_distance(const Place &p, const Marks &m, float frontBelow, float backBelow) {
    float wf = front_weight(p.turn);
    return (m.pit - frontBelow) * wf + (m.pit - backBelow) * (1 - wf) - p.length;
}
constexpr float kNoArm = 1e9f;
// A place's distance from the neck opening (NeckEdge, between the bins round the torso): over its height and radius,
// as RE5's neck_hem over the surface.
inline float neck_edge_distance(const Place &p, const Marks &m) {
    float f = p.turn * kEdgeBins - 0.5f, lower = std::floor(f), t = f - lower;
    int a = ((int)lower % kEdgeBins + kEdgeBins) % kEdgeBins, b = (a + 1) % kEdgeBins;
    float h = m.edgeH[a] + (m.edgeH[b] - m.edgeH[a]) * t, r = m.edgeR[a] + (m.edgeR[b] - m.edgeR[a]) * t;
    return std::hypot(h - p.length, p.radius - r);
}
// The signed distance of a place for a neckline (value and extras clamped to their ranges). The crew neck runs to the
// neck's edge (Top); the sleeveless kinds take the arms off (past the armhole).
inline float distance(int kind, float value, const float extra[2], const Place &p, const Marks &m) {
    const KindInfo &k = kKinds[kind];
    // the armhole: past ArmX above the armpit only (a waist or hips as wide as the shoulders are the torso's)
    float wf = front_weight(p.turn), along = p.length > m.pit ? p.x - m.armX : -kNoArm, fromEdge = m.top - p.length;
    auto more = [&](int e) { return std::clamp(extra[e], k.extra[e].low, k.extra[e].high); };
    value = std::clamp(value, k.low, k.high);
    switch (kind) {
    case Round: {
        float width = kRoundWidth[0] + (kRoundWidth[1] - kRoundWidth[0]) * value;
        float front = kRoundFront[0] + (kRoundFront[1] - kRoundFront[0]) * value, back = kRoundBack[0] + (kRoundBack[1] - kRoundBack[0]) * value;
        return scoop(p.length, p.x, m.neck, width, front * wf + back * (1 - wf), true);
    }
    case Vee: {
        float depth = kVeeShallow + std::max(m.neck - m.navel - kVeeShallow, 0.0f) * value, width = more(0);
        float v = scoop(p.length, p.x, m.neck, width, depth, false), back = scoop(p.length, p.x, m.neck, width, kVeeBack, true);
        return v * wf + back * (1 - wf);
    }
    case Halter: { // a band round the neck, a front panel narrowing up to it, the back open down to the line
        float top = m.top - kHalterBandTop, front = std::min(m.pit - more(0), top - kHalterPanelMin), back = std::min(m.pit - more(1), top - kHalterPanelMin);
        float line = front, span = std::max(top - line, 0.5f), widen = kHalterSideX - kHalterNeckX;
        float around = std::max(back + (front - back) * wf, back + (front - back) * halter_weight(p.turn));
        float t = std::clamp((top - p.length) / span, 0.0f, 1.0f), edge = kHalterNeckX + widen * t * t, slope = 2 * widen * t / span;
        if (p.length < line)
            edge = kHalterSideX + (line - p.length) * 2 * widen / span, slope = 2 * widen / span;
        float diagonal = (edge - p.x) / std::sqrt(1 + slope * slope);
        float side = kHalterSide[0] + (kHalterSide[1] - kHalterSide[0]) * std::clamp(front - back, 0.0f, 1.0f);
        float facing = (side - std::fabs(p.turn - 0.5f) * 2) * 3.14159265f * p.radius;
        float panel = std::max(std::min(diagonal, facing), around - p.length);
        // the band: a ring round the neck's base at a distance from its axis (not a height: it follows the shoulders' slope)
        // the band: RE5's, kHalterBandTop under the neck's edge down its height, on the neck only (the length is a
        // height here, and the shoulders' tops lie as high as the neck's base)
        // without NeckEdge: a height under Top, on the neck only (the shoulders' tops lie as high as the neck's base)
        float opening = m.edged ? neck_edge_distance(p, m) : fromEdge;
        float band = std::min(opening - kHalterBandTop, kHalterBandTop + value - opening);
        if (!m.edged)
            band = std::min(band, kHalterNeckR - p.radius);
        return std::min(std::max(band, std::min(panel, opening - kHalterBandTop)), -along);
    }
    case Cami: {
        float below = top_edge_distance(p, m, more(0), more(1)), strap = value / 2 - std::fabs(p.x - strap_x(m.armX));
        return std::min(std::max(below, strap), -along);
    }
    case Tube:
        return std::min(top_edge_distance(p, m, value, more(0)), -along);
    default: // crew: to the neck's edge
        return fromEdge;
    }
}

// ---- Sleeves and gloves (RE5 stocking_glove.h) ----
constexpr float kNone = 1e9f, kGap = 2, kWristClear = 0.5f;
// How far inside the body's sleeve or the glove a place on an arm is (above 0: covered): the sleeve from the armhole
// out to sleeveCut, the glove from its top out.
inline float arm_inside(float along, float sleeveCut, float gloveTop) { return std::max(sleeveCut - along, along - gloveTop); }
// The glove's top (along) for a glove length share (1 up to the armhole, 0 at the wrist), never into the sleeve.
inline float glove_top(float share, float armLength, float sleeveCut) {
    float lowest = armLength - kWristClear, highest = sleeveCut < kNone / 2 ? std::max(sleeveCut, 0.0f) + kGap : kGap;
    if (highest > lowest)
        return kNone;
    return std::clamp(armLength * (1 - std::min(share, 1.0f)), highest, lowest);
}

// ---- A body's or a glove's own look (RE5 B= and G=): material;pattern;r,g,b;r,g,b;denier;gloss;scale;angle;strength[;stretch] ----
struct Look {
    std::string material, pattern;
    float rgb[3] = {0.08f, 0.07f, 0.07f}, motif[3] = {0.08f, 0.07f, 0.07f};
    float denier = 20, gloss = -1, scale = 1, angle = 0, strength = 1;
    float stretch = -1; // -1: with the legs' (kBodyPull of it), a glove's with the body's
};
constexpr float kStretchMost = 2;
inline std::string word(const std::string &name) {
    std::string out = name;
    for (char &c : out)
        c = c == ' ' ? '+' : c;
    return out;
}
inline std::string name(const std::string &w) {
    std::string out = w;
    for (char &c : out)
        c = c == '+' ? ' ' : c;
    return out;
}
inline std::string look_format(const Look &l) {
    char text[96];
    snprintf(text, sizeof text, ";%d;%.2f;%.2f;%.0f;%.2f", (int)(l.denier + 0.5f), l.gloss, l.scale, l.angle, l.strength);
    std::string out = word(l.material) + ";" + word(l.pattern) + ";" + format_rgb255(l.rgb) + ";" + format_rgb255(l.motif) + text;
    if (l.stretch >= 0)
        snprintf(text, sizeof text, ";%.2f", l.stretch), out += text;
    return out;
}
inline bool look_parse(const std::string &text, Look &out) {
    std::vector<std::string> f;
    for (size_t at = 0;;) {
        size_t end = text.find(';', at);
        f.push_back(text.substr(at, end == std::string::npos ? std::string::npos : end - at));
        if (end == std::string::npos)
            break;
        at = end + 1;
    }
    Look l;
    char *end = nullptr;
    auto num = [&](const std::string &s, float low, float high, float &v) { return v = strtof(s.c_str(), &end), !s.empty() && !*end && v >= low && v <= high; };
    if ((f.size() != 9 && f.size() != 10) || !parse_rgb255(f[2].c_str(), l.rgb) || !parse_rgb255(f[3].c_str(), l.motif) || !num(f[4], 5, 200, l.denier) ||
        !num(f[5], -1, 2, l.gloss) || !num(f[6], 0.25f, 4, l.scale) || !num(f[7], -90, 90, l.angle) || !num(f[8], 0, 2, l.strength) ||
        (f.size() == 10 && !num(f[9], 0, kStretchMost, l.stretch)))
        return false;
    l.material = name(f[0]), l.pattern = name(f[1]);
    out = l;
    return true;
}
} // namespace body

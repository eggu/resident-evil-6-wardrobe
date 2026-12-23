// Figure: an outfit's body (outfit.h) with its bust, waist and hips scaled, in percent. Every vertex of the composed
// body model moves (skin, clothes, grafted neck, shadow and hidden meshes alike), so clothes stay on the skin. The
// shape is a smooth field in bind space, the same for every female body (one skeleton, outfit_model.h):
//   bust: scaled about each breast's center (x ±7, y 126, z 7; all round, half toward the cleavage), fading out from
//   3 to 10 units, further forward (÷0.6), up (÷0.8) and out in front (÷0.85): the breast's surface grows fully while
//   behind the center, where the arm joins, the field ends as before;
//   hips: the same about each buttock's center (x ±6.5, y 90, z -6.5; 2 to 12 units, twice as far back): backward
//   and up and down fully, sideways by half, forward by 0.3; the hips widen by a quarter in a band around y 93;
//   waist: scaled all round from the body's axis (x 0, z -1) in a band around y 113;
//   thighs and calves: scaled round each leg's flesh center line over y 62-82 and 24-36, the knee between by
//   0.8 of their mean, easing out by y 92 and y 14, less toward
//   the middle.
// The heights come from the front and side profiles of every donor body (2026-12-10). Head and hands are their own
// models and do not move; the field is zero where they join (neck y > 136, arms |x| > 15 at the chest). The ranges are
// as far as the field goes without folds (bust past 180 %: the breast's rim turns over). Cloth
// chains and per-bone culling boxes keep the game's shape: far from 100 % skirts and hair pass through. Pure:
// tests/test_figure.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include "outfit.h"

namespace figure {

static const int kMin = 50, kStep = 5, kAxes = 5, kMax[kAxes] = {180, 200, 200, 160, 160}; // bust, waist, hips, thighs, calves
struct Figure {
    int bust = 100, waist = 100, hips = 100, thighs = 100, calves = 100;
    int *at(int i) { return i == 0 ? &bust : i == 1 ? &waist : i == 2 ? &hips : i == 3 ? &thighs : &calves; }
    int get(int i) const { return const_cast<Figure *>(this)->at(i)[0]; }
    bool plain() const { return bust == 100 && waist == 100 && hips == 100 && thighs == 100 && calves == 100; }
    bool operator==(const Figure &o) const {
        for (int i = 0; i < kAxes; i++)
            if (get(i) != o.get(i))
                return false;
        return true;
    }
};
// INI value "bust,waist,hips[,thighs,calves]" ("110,95,105"), and back; false for anything else or out of range.
inline bool parse(const std::string &s, Figure &f) {
    Figure g;
    char tail;
    int n = sscanf(s.c_str(), "%d,%d,%d,%d,%d%c", &g.bust, &g.waist, &g.hips, &g.thighs, &g.calves, &tail);
    if (n != 3 && n != 5)
        return false;
    if (n == 3)
        g.thighs = g.calves = 100;
    for (int i = 0; i < kAxes; i++)
        if (g.get(i) < kMin || g.get(i) > kMax[i])
            return false;
    return f = g, true;
}
inline std::string format(const Figure &f) { // the legs only when shaped: earlier values (and cache names) stay
    std::string out = std::to_string(f.bust) + "," + std::to_string(f.waist) + "," + std::to_string(f.hips);
    return f.thighs == 100 && f.calves == 100 ? out : out + "," + std::to_string(f.thighs) + "," + std::to_string(f.calves);
}

static const double kAxisZ = -1, kWaistY = 113, kWaistSpread = 5, kHipsY = 93, kHipsSpread = 6;
static const double kLegY[7] = {14, 24, 36, 52, 62, 82, 92}; // ankle 0, calf, calf, knee, thigh, thigh, hip 0
static const double kKneeShare = 0.8; // the knee follows the thigh and calf: this share of their mean
// The leg's flesh center line (x, z) at kLegY's heights (Sherry, Ada and Helena's leg skin, 2026-12-16): the bone runs
// along the thigh's outer side (x 8.2), so growth round it barely widened the thigh.
static const double kLegCX[7] = {8.2, 8.0, 8.0, 7.3, 6.3, 6.3, 6.3}, kLegCZ[7] = {-2, -4, -4, -2.5, -1, -1, -1};
static const char *const kFieldVersion = "3"; // part of a shaped outfit's cache name: a new field makes new files
// A pair of round parts (breasts, buttocks) at x ±cx scaled by k about their centers, fading out from `core` to
// `reach`: up and down fully, outward by `out` and toward the middle by half of it (they do not cross over), forward by
// `front`. Distance counts by `ahead` in front of the center, `behind` behind it, `above` over it, `below` under it and `side` outward in
// front of it (< 1: the growth reaches that much further that way). Along any ray the fold limit is the round one.
struct Lobes {
    double cx, cy, cz, core, reach, out, front, ahead, behind, above, side, below;
};
inline void lobes(const outfit::Vec3 &p, outfit::Vec3 &o, double k, const Lobes &l) {
    for (double s : {-l.cx, l.cx}) {
        double dx = p.x - s, dy = p.y - l.cy, dz = p.z - l.cz;
        double mx = dx * s > 0 && dz > 0 ? dx * l.side : dx, my = dy * (dy > 0 ? l.above : l.below), mz = dz * (dz > 0 ? l.ahead : l.behind);
        double d = std::sqrt(mx * mx + my * my + mz * mz);
        if (d >= l.reach || k == 0)
            continue;
        double t = d <= l.core ? 0 : (d - l.core) / (l.reach - l.core), g = k * (1 - t * t * (3 - 2 * t));
        o.x += dx * g * l.out * (dx * s > 0 ? 1 : 0.5), o.y += dy * g, o.z += dz * g * (dz > 0 ? l.front : 1);
    }
}
static const Lobes kBust{7, 126, 7, 3, 10, 1, 1, 0.6, 1, 0.8, 0.85, 1};
static const Lobes kGlutes{6.5, 90, -6.5, 2, 12, 0.7, 0.3, 1, 0.5, 0.8, 1, 0.8};
// A bind-pose point of the body moved by the figure. Monotonic along every ray over kMin..kMax (no folds).
inline outfit::Vec3 moved(const outfit::Vec3 &p, const Figure &f) {
    outfit::Vec3 out = p;
    double hips = f.hips / 100.0 - 1;
    lobes(p, out, f.bust / 100.0 - 1, kBust);
    lobes(p, out, hips, kGlutes);
    auto band = [&](double y, double spread) { return std::exp(-(p.y - y) * (p.y - y) / (2 * spread * spread)); };
    double waist = (f.waist / 100.0 - 1) * band(kWaistY, kWaistSpread), side = hips / 3 * band(kHipsY, kHipsSpread);
    out.x += p.x * (waist + side), out.z += (p.z - kAxisZ) * waist;
    // thighs and calves: round each leg's flesh center line (kLegCX/CZ, from the leg skin; the bones run outside it) in
    // over y 62-82 and 24-36, the knee (y 52) by 0.8 of their mean, easing out by the hip (92) and ankle (14); toward the middle the growth fades to nothing at x 0 (the legs do not cross over)
    double thigh = f.thighs / 100.0 - 1, calf = f.calves / 100.0 - 1, knee = kKneeShare * (thigh + calf) / 2;
    const double at[7] = {0, calf, calf, knee, thigh, thigh, 0};
    double legs = 0, cx = kLegCX[6], cz = kLegCZ[6];
    for (int i = 0; i + 1 < 7; i++) // smoothstep from point to point; the center line straight between them
        if (p.y >= kLegY[i] && p.y < kLegY[i + 1]) {
            double u = (p.y - kLegY[i]) / (kLegY[i + 1] - kLegY[i]);
            legs = at[i] + (at[i + 1] - at[i]) * u * u * (3 - 2 * u);
            cx = kLegCX[i] + (kLegCX[i + 1] - kLegCX[i]) * u, cz = kLegCZ[i] + (kLegCZ[i + 1] - kLegCZ[i]) * u;
        }
    if (p.y < kLegY[0])
        cx = kLegCX[0], cz = kLegCZ[0];
    if (legs != 0) {
        double ax = p.x < 0 ? -cx : cx, dx = p.x - ax, inward = dx * ax < 0 ? std::min(std::fabs(p.x) / cx, 1.0) : 1;
        out.x += dx * legs * inward, out.z += (p.z - cz) * legs;
    }
    return out;
}
// How much wider the figure makes a leg's ring of radius r at height y: the mean over the ring of its points' distance
// from the leg's center line (the stockings' stretch).
inline double leg_growth(const Figure &f, double y, double r) {
    int i = 0;
    while (i + 2 < 7 && y > kLegY[i + 1])
        i++;
    double u = std::clamp((y - kLegY[i]) / (kLegY[i + 1] - kLegY[i]), 0.0, 1.0), sum = 0;
    double cx = kLegCX[i] + (kLegCX[i + 1] - kLegCX[i]) * u, cz = kLegCZ[i] + (kLegCZ[i + 1] - kLegCZ[i]) * u;
    const int n = 16;
    for (int k = 0; k < n; k++) {
        double a = 2 * 3.14159265358979 * k / n;
        outfit::Vec3 p = moved({cx + r * std::sin(a), y, cz + r * std::cos(a)}, f);
        sum += std::hypot(p.x - cx, p.z - cz);
    }
    return sum / (n * r);
}
// The same for the torso's ring at height y (round the trunk's axis).
inline double torso_growth(const Figure &f, double y, double r) {
    const int n = 32;
    double sum = 0;
    for (int k = 0; k < n; k++) {
        double a = 2 * 3.14159265358979 * k / n;
        outfit::Vec3 p = moved({r * std::sin(a), y, kAxisZ + r * std::cos(a)}, f);
        sum += std::hypot(p.x, p.z - kAxisZ);
    }
    return sum / (n * r);
}
// The body model reshaped in place: only its vertex positions change, so a loaded model takes another shape by its
// vertices alone (live.cpp). Positions are signed steps from the box minimum, which every inverse bind translation
// holds: the box stays and a vertex may go behind it. False when the model does not parse or a vertex would leave the
// s16 range.
template <class Move> bool move_points(std::vector<uint8_t> &model, const Move &to) {
    outfit::Model m;
    if (!m.parse(model))
        return false;
    for (const auto &kv : m.vertices()) {
        outfit::Vec3 v = to(m.position(kv.first));
        const double xyz[3] = {v.x, v.y, v.z};
        for (int a = 0; a < 3; a++) {
            double q = std::nearbyint((xyz[a] - m.lo[a]) / m.scale);
            if (q < -0x8000 || q > 0x7fff)
                return false;
            outfit::wr<int16_t>(model, kv.first + a * 2, (int16_t)q);
        }
    }
    return true;
}
inline bool shape(std::vector<uint8_t> &model, const Figure &f) {
    return move_points(model, [&](const outfit::Vec3 &p) { return moved(p, f); });
}
// The field fits the female bodies only: the characters of the outfit pairs (Helena, Sherry, Ada).
inline bool shapeable(int character) {
    return std::any_of(std::begin(kOutfitPairs), std::end(kOutfitPairs), [&](const OutfitPair &p) { return p.character == character; });
}
// The plan's body model (the composed body archive "") changed by `edit`; false with the reason in `why` and the plan as it was.
template <class Edit> bool plan_edit(outfit::Plan &plan, const outfit::Sources &src, const outfit::Unpack &unpack, const Edit &edit, const char *failed, std::string &why) {
    std::string body = outfit::body_path(src[src.receiver]);
    for (outfit::PlanEntry &p : plan[""])
        if (p.entry.type == kModelType && p.entry.path == body) {
            std::vector<uint8_t> data = p.data;
            if (p.source >= 0 && !unpack(p.source, p.index, data))
                return why = "the body model cannot be read", false;
            if (!edit(data))
                return why = failed, false;
            p = outfit::PlanEntry{-1, 0, p.entry, data};
            return true;
        }
    return why = "no body model to shape", false;
}
// Every point of it moved by `to`.
template <class Move> bool plan_points(outfit::Plan &plan, const outfit::Sources &src, const outfit::Unpack &unpack, const Move &to, std::string &why) {
    return plan_edit(plan, src, unpack, [&](std::vector<uint8_t> &model) { return move_points(model, to); }, "the figure leaves the body model's box", why);
}
inline bool plan_figure(outfit::Plan &plan, const outfit::Sources &src, const outfit::Unpack &unpack, const Figure &f, std::string &why) {
    return plan_points(plan, src, unpack, [&](const outfit::Vec3 &p) { return moved(p, f); }, why);
}
// A costume's own body archive (src.receiver: the game's or a costume mod's) with only its body model reshaped: every
// other file stays that archive's (a mod's textures keep the game's names).
inline bool plan_shaped(outfit::Plan &plan, const outfit::Sources &src, const outfit::Unpack &unpack, const Figure &f, std::string &why) {
    std::vector<outfit::PlanEntry> &body = plan[""];
    body.clear();
    for (size_t i = 0; i < src[src.receiver].size(); i++)
        body.push_back({src.receiver, i, src[src.receiver][i], {}});
    return plan_figure(plan, src, unpack, f, why);
}

} // namespace figure

// Figure: an outfit's body (outfit.h) with its bust, waist and hips scaled, in percent. Every vertex of the composed
// body model moves (skin, clothes, grafted neck, shadow and hidden meshes alike), so clothes stay on the skin. The
// shape is a smooth field in bind space, the same for every female body (one skeleton, outfit_model.h):
//   bust: a dome added on the body's own breast: most at its most forward height (bust_at, from the model, so the growth
//   lies where the textures and normal maps have the breast), less all the way to the fold under it (y 118.5), y 137 and
//   the arm (x 16), which stay; between the breasts the front comes along by two thirds, all of it grows outward too, the
//   whole sinks and hangs in front of the belly, which stays (breasts());
//   hips: the same dome on the buttocks, backward and a little outward (buttocks()); the hips widen by a third, most at
//   y 86, from under the waist down over the thighs;
//   waist: scaled all round from the body's axis (x 0, z -1) in a band around y 113;
//   thighs and calves: scaled round each leg's flesh center line over y 62-75 and 30-36, the knee between by
//   0.8 of their mean, easing out by y 92 and y 14, less toward
//   the middle.
// The heights come from the front and side profiles of every donor body (2026-12-10). Head and hands are their own
// models and do not move; the field is zero where they join (neck y > 136, arms |x| > 15 at the chest). The ranges are
// as far as the field goes without unwanted folds. Cloth
// chains and per-bone culling boxes keep the game's shape: far from 100 % skirts and hair pass through. Pure:
// tests/test_figure.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <set>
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

// The shape a mod brings (modinfo.ini Figure=), in the sliders' steps; plain when it says none or not a shape.
inline Figure brought(const std::string &s) {
    Figure f;
    parse(s, f);
    for (int i = 0; i < kAxes; i++)
        *f.at(i) = (*f.at(i) + kStep / 2) / kStep * kStep;
    return f;
}

static const double kAxisZ = -1, kWaistY = 113, kWaistSpread = 5;
static const double kLegY[7] = {14, 30, 36, 52, 62, 75, 92}; // ankle 0, calf, calf, knee, thigh, thigh, hip 0 (from 24 and up to 82 the
// growth ended in a corner above the ankle and at the outer hip)
static const double kKneeShare = 0.8; // the knee follows the thigh and calf: this share of their mean
// The leg's flesh center line (x, z) at kLegY's heights (Sherry, Ada and Helena's leg skin, 2026-12-16): the bone runs
// along the thigh's outer side (x 8.2), so growth round it barely widened the thigh.
static const double kLegCX[7] = {8.2, 8.0, 8.0, 7.3, 6.3, 6.3, 6.3}, kLegCZ[7] = {-2, -4, -4, -2.5, -1, -1, -1};
static const char *const kFieldVersion = "14"; // part of a shaped outfit's cache name: a new field makes new files
// The breasts. Every step is smooth and one to one: a field that folds over breaks the coarse meshes' outline into corners.
static const double kBustX = 5.5, kBustFold = 118.5, kBustTop = 137, kBustSide = 16, kBustArm = 18, kBustMiddle = 0.65;
static const double kBustForward = 5.2, kBustBack = 4.4, kBustWiden = 4.2, kBustSink = 2.8, kBustUpper = 0.8, kBustHang = 2.4; // at 180 %; back: smaller
static const double kBustLow = 124, kBustHigh = 129, kBustUsual = 127.5; // the height of the most forward point: the bodies' range
inline double ease(double lo, double hi, double x) {
    const double t = std::clamp((x - lo) / (hi - lo), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
// A dome over a height: 1 at `at`, level there and at both ends, where it is 0.
inline double swell(double y, double low, double at, double high) {
    const double v = std::min(std::fabs(y - at) / (y > at ? high - at : at - low), 1.0);
    return (1 - v * v) * (1 - v * v) * (1 + v * v);
}
inline void breasts(outfit::Vec3 &o, double k, double at) {
    if (k == 0 || o.z <= 2 || o.y <= 112 || o.y >= kBustTop || std::fabs(o.x) >= kBustArm)
        return;
    const double s = k / 0.8, y = o.y;
    const double dome = std::pow(swell(y, kBustFold, at, kBustTop), k > 0 && y > at ? kBustUpper : 1); // clothes hold it: fuller above
    auto across = [](double x) { return (kBustMiddle + (1 - kBustMiddle) * ease(0, kBustX, x)) * (1 - ease(kBustX, kBustSide, x)); };
    o.z += s * (k < 0 ? kBustBack : kBustForward) * across(std::fabs(o.x)) * dome * ease(2, 7, o.z);
    if (k < 0)
        return;
    // the whole breast grows outward as well as forward, its outer half (x 9) most, up to where the arm starts (x 18)
    o.x += (o.x < 0 ? -1 : 1) * s * kBustWiden * ease(0, 9, std::fabs(o.x)) * (1 - ease(9, kBustArm, std::fabs(o.x))) * dome * ease(2, 6, o.z);
    // the larger, the lower its most forward point (cup size charts); the
    // surface sinks as a whole, so its textures stay on it, but no more than there is room for
    const double wide = across(std::fabs(o.x)), sink = std::min(kBustSink, 0.4 * (at - kBustFold));
    o.y -= s * wide * ease(2, 7, o.z) * sink * ease(kBustFold, at, y) * (1 - ease(at, kBustTop, y));
    // what stands in front of the belly (its front: 10.2 in the middle, 6.5 at x 10 on every body) hangs, the
    // further in front the more: hung from the fold on, it stood out over the belly as a ledge
    const double front = o.z - (10.2 - 0.037 * o.x * o.x);
    o.y -= s * kBustHang * wide * ease(0.5, 7, front) * ease(112, kBustFold, o.y) * (1 - ease(kBustFold, 124.5, o.y));
}
// The buttocks: the same dome backward and a little outward, on one height (y 90.5: every body's, and skirts and gear hide
// it from a search), from under the waist (106) down into the thigh (72), fuller below.
static const double kHipAt = 90.5, kHipTop = 106, kHipFold = 72, kHipX = 6.5, kHipSide = 21, kHipMiddle = 0.8, kHipBack = 7, kHipWiden = 2, kHipLower = 0.75;
// The hips' sides: widest where the bodies are, running out over the thighs to the knee (a narrow band stood out as a point).
static const double kSideFold = 54, kSideAt = 86, kSideTop = 109;
inline void buttocks(outfit::Vec3 &o, double k) {
    if (k == 0 || o.z >= 1 || o.y >= kHipTop || o.y <= kHipFold)
        return;
    const double x = std::fabs(o.x), dome = std::pow(swell(o.y, kHipFold, kHipAt, kHipTop), o.y < kHipAt ? kHipLower : 1);
    const double in = ease(-1, 6, -o.z), back = ease(-1, 8, -o.z);
    o.z -= k * kHipBack * (kHipMiddle + (1 - kHipMiddle) * ease(0, kHipX, x)) * (1 - ease(kHipX, kHipSide, x)) * dome * back;
    o.x += (o.x < 0 ? -1 : 1) * k * kHipWiden * ease(0, 11, x) * (1 - ease(11, 24, x)) * dome * in;
}
// The height of a body's most forward breast point: the front outline (x 3 to 9) evened over 5 units.
inline double bust_at(const outfit::Model &m) {
    double front[20] = {}, best = 0, at = kBustUsual; // y 117 to 137
    for (const auto &kv : m.vertices()) {
        const outfit::Vec3 p = m.position(kv.first);
        if (std::fabs(p.x) >= 3 && std::fabs(p.x) <= 9 && p.y >= 117 && p.y < 137)
            front[(int)(p.y - 117)] = std::max(front[(int)(p.y - 117)], p.z);
    }
    for (int i = 2; i < 18; i++) {
        const double sum = front[i - 2] + front[i - 1] + front[i] + front[i + 1] + front[i + 2];
        if (117.5 + i >= kBustLow && 117.5 + i <= kBustHigh && sum > best)
            best = sum, at = 117.5 + i;
    }
    return at;
}
// A bind-pose point of the body moved by the figure. No folds over kMin..kMax. `bust`: bust_at of the body.
inline outfit::Vec3 moved(const outfit::Vec3 &p, const Figure &f, double bust = kBustUsual) {
    outfit::Vec3 out = p;
    double hips = f.hips / 100.0 - 1;
    breasts(out, f.bust / 100.0 - 1, bust);
    buttocks(out, hips);
    auto band = [&](double y, double spread) { return std::exp(-(p.y - y) * (p.y - y) / (2 * spread * spread)); };
    double waist = (f.waist / 100.0 - 1) * band(kWaistY, kWaistSpread), side = hips / 3 * swell(p.y, kSideFold, kSideAt, kSideTop);
    out.x += p.x * (waist + side), out.z += (p.z - kAxisZ) * waist;
    // thighs and calves: round each leg's flesh center line (kLegCX/CZ, from the leg skin; the bones run outside it) in
    // over y 62-75 and 30-36, the knee (y 52) by 0.8 of their mean, easing out by the hip (92) and ankle (14); toward the middle the growth fades to nothing at x 0 (the legs do not cross over)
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
// vertices alone (live.cpp). `normals`: the drawn meshes' normals and tangents turn with the surface, or it is lit as before
// (a grown underside looked flat). Positions are signed steps from the box minimum, which every inverse bind translation
// holds: the box stays and a vertex may go behind it. False when the model does not parse or a vertex would leave the
// s16 range.
// A normal and its tangent turned as the surface at `p` turns: by the cofactors of the move's derivative and by the
// derivative itself (what was square to each other stays so). False where nothing turns.
template <class Move> bool turned(const outfit::Vec3 &p, const Move &to, double (&n)[3], double (&t)[3]) {
    const double h = 0.05;
    double d[3][3]; // the move's change along x, y and z
    for (int i = 0; i < 3; i++) {
        outfit::Vec3 a = p, b = p;
        (i == 0 ? a.x : i == 1 ? a.y : a.z) -= h, (i == 0 ? b.x : i == 1 ? b.y : b.z) += h;
        a = to(a), b = to(b);
        d[i][0] = (b.x - a.x) / (2 * h), d[i][1] = (b.y - a.y) / (2 * h), d[i][2] = (b.z - a.z) / (2 * h);
    }
    double out[3] = {0, 0, 0}, along[3] = {0, 0, 0};
    for (int i = 0; i < 3; i++)
        for (int c = 0; c < 3; c++) {
            const double *u = d[(i + 1) % 3], *v = d[(i + 2) % 3];
            out[c] += n[i] * (u[(c + 1) % 3] * v[(c + 2) % 3] - u[(c + 2) % 3] * v[(c + 1) % 3]);
            along[c] += t[i] * d[i][c];
        }
    auto set = [](double (&to)[3], const double (&from)[3]) {
        const double length = std::hypot(from[0], from[1], from[2]), was = std::hypot(to[0], to[1], to[2]);
        const double dot = from[0] * to[0] + from[1] * to[1] + from[2] * to[2];
        if (length < 1e-6 || was < 1e-6 || dot > 0.999995 * length * was)
            return false;
        for (int c = 0; c < 3; c++)
            to[c] = from[c] / length;
        return true;
    };
    const bool normal = set(n, out), tangent = set(t, along);
    return normal || tangent;
}
// The vertex formats with a normal at +8 and a tangent at +12 (three bytes each, 127 is 0; +15 is the tangent's side): every drawn body and clothes mesh (surveyed 2026-12-25).
static const uint32_t kNormalFormats[] = {0x14d40020, 0x64593023, 0xa8fab018, 0xc31f201c, 0xd877801b};
template <class Move> bool move_points(std::vector<uint8_t> &model, const Move &to, bool normals = false) {
    outfit::Model m;
    if (!m.parse(model))
        return false;
    if (normals) { // from the positions as they were
        std::set<size_t> done;
        for (uint32_t i = 0; i < m.meshes; i++) {
            const size_t o = m.row(i);
            const uint32_t stride = m.d[o + 10], off = outfit::rd<uint32_t>(m.d, o + 16), format = outfit::rd<uint32_t>(m.d, o + 20);
            const uint32_t first = outfit::rd<uint32_t>(m.d, o + 24), count = outfit::rd<uint32_t>(m.d, o + 28);
            if (stride < 16 || std::find(std::begin(kNormalFormats), std::end(kNormalFormats), format) == std::end(kNormalFormats))
                continue;
            for (uint32_t k = 0; k < count; k++) {
                const size_t at = m.vb + off + (size_t)outfit::rd<uint16_t>(m.d, m.ib + (first + k) * 2) * stride;
                auto read = [&](int a) { return m.d[at + a] / 127.0 - 1; };
                double n[3] = {read(8), read(9), read(10)}, t[3] = {read(12), read(13), read(14)};
                if (done.insert(at).second && turned(m.position(at), to, n, t))
                    for (int a = 0; a < 3; a++)
                        for (const auto &[byte, value] : {std::pair<int, double>{8, n[a]}, {12, t[a]}})
                            model[at + (size_t)(byte + a)] = (uint8_t)std::clamp(std::nearbyint((value + 1) * 127), 0.0, 254.0);
            }
        }
    }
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
    outfit::Model m;
    if (!m.parse(model))
        return false;
    const double bust = bust_at(m);
    return move_points(model, [&](const outfit::Vec3 &p) { return moved(p, f, bust); }, true);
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
    return plan_edit(plan, src, unpack, [&](std::vector<uint8_t> &model) { return shape(model, f); }, "the figure leaves the body model's box", why);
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

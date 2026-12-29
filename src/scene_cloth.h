// Cloth in cutscenes (scene_cloth.cpp), the part without the game: which chain file belongs to a body, and when its pose
// has jumped. Pure: tests/test_scene_cloth.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>

bool install_scene_cloth();
bool install_tied_cloth(); // tied_cloth.cpp

namespace scene_cloth {
// The chain file a costume's archive brings for its body model `number`: named after the model, except that the second
// extra costume has the first one's, and Jake's and Sherry's in the snow their first costume's (outfit::chain_paths).
inline std::string chain_path(int character, int number) {
    const int of = number % 100;
    char path[48];
    snprintf(path, sizeof path, "data\\chara\\pl\\pl%02d00\\model\\pl%04d", character,
             of == 70 ? number + 20 : number == 430 || number == 540 ? number - of : number);
    return path;
}

struct Vec { float x, y, z; };
inline float apart(const Vec &a, const Vec &b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
// The mark of chains that are columns of one cloth (mColGroup of the chain file, the column's number in mColType), and its tie
// (tied_cloth.cpp): two points put back at the distance they were made at, each by half.
static const uint32_t kSideBySide = 0x57444300; // "WDC"
static const float kOpen = 0.7f; // of that, what columns two apart keep: with less the cloth crumples between her legs as she runs, with 0.85 it goes into them
inline void tie(Vec &p, Vec &q, float made) {
    const float is = apart(p, q), by = is > 1e-4f ? (is - made) / is / 2 : 0;
    const Vec d = {(q.x - p.x) * by, (q.y - p.y) * by, (q.z - p.z) * by};
    p = {p.x + d.x, p.y + d.y, p.z + d.z}, q = {q.x - d.x, q.y - d.y, q.z - d.z};
}
inline void keep_open(Vec &p, Vec &q, float made) {
    if (apart(p, q) < made * kOpen)
        tie(p, q, made * kOpen);
}
// Where a body stands and how: the hips, and seen from them two points beside them (their turn), the knees and the chest.
static const int kSeen = 5;
struct Stance { Vec hips, seen[kSeen]; };

// A cut, or Photo Mode's timeline moved: more in one frame than a body does by itself (cm; the fastest of e1090 is 11).
// The first frames after a stop (Photo Mode's freeze lets one or two through) count sooner, until one has.
static const float kLeap = 20, kLeapStopped = 3, kFar = 50;
static const uint32_t kStop = 100, kAwake = 10; // ms without a frame; frames
struct Watch {
    Stance last{};
    uint32_t tick = 0, awake = 0, run = 0; // run: frames since the first, a stop or a jump
    bool known = false, playing = false;   // playing: the last jump came out of a scene that ran on, a cut, and more frames will follow
    bool jumped(const Stance &now, uint32_t ms) {
        awake = known && ms - tick > kStop ? kAwake : awake ? awake - 1 : 0;
        run = known && ms - tick <= kStop ? run + 1 : 0;
        const float leap = awake ? kLeapStopped : kLeap;
        bool out = !known || apart(now.hips, last.hips) > (awake ? kLeapStopped : kFar);
        for (int i = 0; i < kSeen; i++)
            out = out || apart(now.seen[i], last.seen[i]) > leap;
        if (out)
            playing = run >= kAwake, run = 0, awake = 0; // a scene that merely stumbled moves on: settled once
        last = now, tick = ms, known = true;
        return out;
    }
};

// How the cloth gets from its stiff pose to where it hangs after a jump ([Cutscene] ClothAtCuts): `all` steps, `first` in
// the frame of the jump and `each` in those after it. All in one took a frame 16.7 ms in the game (2026-12-29). The first
// frame is seen, and the next must not show the rest as a jerk: through the shots of e1090 WD-CP11's side locks were up to
// 12 cm off after 60 steps and snapped back (seen in the game), its skirt 13; after 120 nothing is more than 3.
static const uint32_t kSettle = 180; // from the stiff pose of e1090's kneeling the cloth is 0.3 cm off after 120, still after 180
struct Settling { const char *name; uint32_t first, each, all; };
static const Settling kSettlings[] = {{"Spread", 120, 30, kSettle}, {"Less", 60, 0, 60}, {"Once", kSettle, 0, kSettle}};
struct Steps {
    uint32_t left = 0;
    // For this frame. `now`: all of them, where no more frames may come (Photo Mode's freeze).
    uint32_t next(uint32_t most, bool now) {
        const uint32_t n = now || left < most ? left : most;
        left -= n;
        return n;
    }
};

// ---- The figure viewer ----
// It turns the whole body on the spot, by hand as far in one frame as the mouse goes, and tips it 50 degrees over. The
// solver holds the cloth's points in the world and has them follow a body that walks, not one that turns: turned fast, and
// in each frame too short for a step of its own, the cloth stood off the belt it hangs from (2026-12-29). There the points
// go along with the body, all but the part of its turn that the cloth is to feel.
static const float kFelt = 3 * 3.14159265f / 180; // a frame: as fast as the viewer's own keys turn a figure
// Of two places of a body (its matrix, four rows of four), how far it turned about its own upright from one to the other, in radians.
inline float turned(const float *was, const float *is) {
    auto across = [&](int a, int b) { return was[4 * a] * is[4 * b] + was[4 * a + 1] * is[4 * b + 1] + was[4 * a + 2] * is[4 * b + 2]; };
    return std::atan2(across(0, 2) - across(2, 0), across(0, 0) + across(2, 2));
}
// Such a place turned about its own upright.
inline void turn(float *m, float by) {
    const float c = std::cos(by), s = std::sin(by);
    for (int i = 0; i < 3; i++) {
        const float x = m[i], z = m[8 + i];
        m[i] = c * x - s * z, m[8 + i] = s * x + c * z;
    }
}
// The solver takes a place back by its transpose: that is its inverse only for a body of size 1. So made, for any size.
inline void undoable(float *m) {
    for (float *r = m; r < m + 12; r += 4)
        if (const float size = r[0] * r[0] + r[1] * r[1] + r[2] * r[2]; size > 0)
            r[0] /= size, r[1] /= size, r[2] /= size;
}
inline float felt(float by) { return by < -kFelt ? -kFelt : by > kFelt ? kFelt : by; }
// A direction of the body's own, in the world: as long as it was, whatever the body's size.
inline Vec along(const float *m, const Vec &v) {
    const float own[3] = {v.x, v.y, v.z};
    float out[3] = {};
    for (int row = 0; row < 3; row++) {
        const float *r = m + 4 * row, size = std::sqrt(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);
        for (int i = 0; i < 3 && size > 0; i++)
            out[i] += own[row] * r[i] / size;
    }
    return {out[0], out[1], out[2]};
}
// A direction in the world, as the body sees it.
inline Vec within(const float *m, const Vec &v) { return {v.x * m[0] + v.y * m[1] + v.z * m[2], v.x * m[4] + v.y * m[5] + v.z * m[6], v.x * m[8] + v.y * m[9] + v.z * m[10]}; }
} // namespace scene_cloth

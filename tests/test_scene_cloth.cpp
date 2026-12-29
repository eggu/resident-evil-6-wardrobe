// Host tests of src/scene_cloth.h: the chain files of the game's body archives, and which frames count as a jump.
#include <algorithm>
#include <cassert>
#include "../src/scene_cloth.h"
using namespace scene_cloth;

int main() {
    const std::string m = "data\\chara\\pl\\pl";
    assert(chain_path(6, 600) == m + "0600\\model\\pl0600" && chain_path(0, 0) == m + "0000\\model\\pl0000" && chain_path(6, 610) == m + "0600\\model\\pl0610");
    assert(chain_path(6, 670) == m + "0600\\model\\pl0690" && chain_path(0, 70) == m + "0000\\model\\pl0090" && chain_path(5, 580) == m + "0500\\model\\pl0580");
    assert(chain_path(5, 540) == m + "0500\\model\\pl0500" && chain_path(4, 430) == m + "0400\\model\\pl0400" && chain_path(3, 330) == m + "0300\\model\\pl0330");

    const Stance stand{{0, 95, 0}, {{40, 0, 0}, {0, 0, 40}, {10, -45, 0}, {-10, -45, 0}, {0, 40, 0}}};
    uint32_t ms = 1000;
    Watch w;
    assert(w.jumped(stand, ms) && !w.jumped(stand, ms += 16)); // the first frame, then nothing
    assert(!w.playing); // the first frame of all: worked out at once
    Stance now = stand;
    for (int i = 0; i < 30; i++) // a fast fall, and a fast knee
        now.hips.y -= 10, now.seen[2].z += 9, assert(!w.jumped(now, ms += 16));
    now.hips.x += 2000; // the next shot, elsewhere
    assert(w.jumped(now, ms += 16) && w.playing && !w.jumped(now, ms += 16)); // more frames come: its steps are spread
    now.seen[3].z += 25; // there, in another pose
    assert(w.jumped(now, ms += 16));
    now.seen[0] = {-40, 0, 0}, now.seen[1] = {0, 0, -40}; // or turned round
    assert(w.jumped(now, ms += 16));
    assert(!w.jumped(now, ms += 5000)); // stopped, and running again where it was
    now.seen[2].y += 6; // the timeline moved a little while it stood: the second frame let through shows it
    assert(w.jumped(now, ms += 16) && !w.playing);
    now.seen[2].y += 30; // and dragged on, frame by frame: any may be the last
    assert(w.jumped(now, ms += 16) && !w.playing);
    for (int i = 0; i < 12; i++)
        assert(!w.jumped(now, ms += 16));
    now.seen[2].y += 6;
    assert(!w.jumped(now, ms += 16)); // while it runs on, no jump
    now.seen[2].y += 30;
    assert(w.jumped(now, ms += 16) && w.playing); // and a cut is one again
    Watch fall; // a hitch while she falls: hung once, not on every frame after it
    int settled = 0;
    now = stand, fall.jumped(now, ms = 0);
    for (int i = 0; i < 30; i++)
        now.hips.y -= 10, now.seen[2].z += 9, settled += fall.jumped(now, ms += i == 5 ? 200 : 16);
    assert(settled == 1);
    Watch slow; // 15 frames a second: not a stop
    slow.jumped(stand, 0);
    now = stand, now.seen[2].y += 6;
    assert(!slow.jumped(now, 66));
    // The figure viewer: a place turned by an angle is that far from the first, also tipped over, and the pull goes with it.
    float upright[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 5, 0, 7, 1}, next[16];
    const float lean = -0.8f, over[16] = {1, 0, 0, 0, 0, std::cos(lean), std::sin(lean), 0, 0, -std::sin(lean), std::cos(lean), 0, 5, 0, 7, 1};
    auto near = [](float a, float b) { return std::fabs(a - b) < 1e-4f; };
    for (const float *m : {(const float *)upright, over})
        for (float by : {0.02f, -0.5f, 3.0f}) {
            std::copy(m, m + 16, next), turn(next, by);
            assert(near(turned(m, next), by) && near(turned(next, m), -by) && near(next[5], m[5]) && next[12] == 5 && next[14] == 7);
        }
    assert(near(turned(upright, over), 0)); // tipped over, not turned
    assert(felt(0.01f) == 0.01f && felt(1) == kFelt && felt(-1) == -kFelt);
    float big[16];
    for (int i = 0; i < 16; i++)
        big[i] = over[i] * 2;
    float back1[16];
    std::copy(big, big + 16, back1), undoable(back1);
    for (int a = 0; a < 3; a++) // taken back by its transpose: where it was
        for (int b = 0; b < 3; b++)
            assert(near(back1[4 * a] * big[4 * b] + back1[4 * a + 1] * big[4 * b + 1] + back1[4 * a + 2] * big[4 * b + 2], a == b));
    const Vec down = along(big, {0, -980, 0}), back = within(over, down);
    assert(near(down.y / 980, -std::cos(lean)) && near(down.z / 980, -std::sin(lean)) && near(back.y / 980, -1) && near(back.z / 980, 0));
    // the steps of the cloth's settling: all of them, over as many frames as the setting has, or at once
    for (const Settling &how : kSettlings) {
        Steps s;
        assert(s.next(how.each, false) == 0 && s.next(how.each, true) == 0); // no jump yet: the solver's own clock
        s.left = how.all;
        uint32_t done = s.next(how.first, false), frames = 1;
        assert(done == how.first);
        for (; s.left && frames < 100; frames++)
            done += s.next(how.each, false);
        assert(done == how.all && frames == (how.each ? 3u : 1u) && s.next(how.each, false) == 0);
        s.left = how.all, s.next(how.first, false);
        const uint32_t rest = s.left; // the frames stop on the way: the next one has what is left
        assert(s.next(how.each, true) == rest && !s.left);
    }
    assert(std::string(kSettlings[0].name) == "Spread");
    // two columns of one cloth: back at their distance, from too far, too near and on the spot, the middle where it was
    Vec p = {0, 0, 0}, q = {8, 0, 6};
    tie(p, q, 4);
    assert(near(apart(p, q), 4) && near(p.x + q.x, 8) && near(p.z + q.z, 6) && near(p.x, 2.4f) && p.y == 0);
    tie(p, q, 5), assert(near(apart(p, q), 5));
    q = p, tie(p, q, 5), assert(p.x == q.x && std::isfinite(p.x));
    // and two columns apart: only from too near, and no further than it may fold
    p = {0, 0, 0}, q = {8, 0, 0}, keep_open(p, q, 10), assert(p.x == 0 && q.x == 8);
    q.x = 2, keep_open(p, q, 10), assert(near(apart(p, q), 7) && near(p.x + q.x, 2));
    puts("test_scene_cloth: ok");
}

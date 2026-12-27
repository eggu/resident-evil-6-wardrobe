// Host tests of src/figures.h: the table rows, the SDL's references, the paths by role and the in-place rewrite.
#include <cassert>
#include <cstdio>
#include "../src/figures.h"

using namespace figures;

static void put_ref(std::vector<uint8_t> &sdl, uint32_t type, const std::string &path) {
    const uint8_t *t = (const uint8_t *)&type;
    sdl.insert(sdl.end(), t, t + 4);
    sdl.insert(sdl.end(), path.begin(), path.end());
    sdl.push_back(0);
}
// The viewer as the game runs it (0x9f7150..0x9f8571): the timer counts down, a turn by hand fills it, else it spins.
struct Viewer {
    float turn = 0, timer = 10, swing = 0;
    Spin spin;
    void frame(bool hand, bool on, float speed, float delay, float dt = 1 / 60.f) {
        timer -= timer > 0 ? dt : 0;
        swing = hand ? 3 : swing * 0.9f;
        swing = swing * swing < 0.0625f ? 0 : swing;
        turn += swing;
        turn -= turn > 360 ? 360 : 0;
        if (hand)
            timer = 10;
        else if (timer <= 0)
            turn += 0.3f;
        spin_frame(spin, turn, timer, on, speed, delay);
    }
    // Seconds until it turns by itself, then degrees a second over 30 seconds.
    std::pair<float, float> run(float speed, float delay, float dt = 1 / 60.f) {
        for (int i = 0; i < 30; i++)
            frame(true, true, speed, delay, dt);
        for (int i = 0; i < 40 && swing > 0; i++)
            frame(false, true, speed, delay, dt);
        int wait = 0;
        for (float was = turn; turn == was && wait < 100000; wait++)
            frame(false, true, speed, delay, dt);
        float gone = 0;
        for (int i = 0; i < 1800; i++) {
            const float was = turn;
            frame(false, true, speed, delay, dt);
            gone += turn < was - 180 ? turn + 360 - was : turn - was;
        }
        return {wait * dt, gone / 30};
    }
};
static void test_spin() {
    for (float speed : {0.25f, 1.f, 2.5f, 4.f})
        for (float delay : {0.f, 3.f, 10.f, 25.f, 60.f}) {
            const auto got = Viewer().run(speed, delay);
            assert(std::fabs(got.second - 18 * speed) < 0.1f * speed);
            assert(got.first <= delay + 0.1f && got.first > delay - 0.6f); // less the time the turn by hand ran out in
        }
    assert(Viewer().run(1, 20, 1 / 64.f).first < 20.1f); // comes to exactly 10 on the way: not taken for a turn by hand
    Viewer same, off, late;
    for (int i = 0; i < 3000; i++) { // off: never
        same.frame(false, true, 1, 10), off.frame(false, false, 4, 0);
        late.frame(false, true, 1, i < 60 ? 60 : 2); // a shorter delay counts at once
    }
    assert(same.turn > 0 && off.turn == 0 && late.turn != same.turn);
    assert(setting("", 0, 60, 10) == 10 && setting("x", 0, 60, 10) == 10 && setting("nan", 0, 60, 10) == 10 && setting("99", 0, 60, 10) == 60 && setting("-1", 0, 60, 10) == 0 && setting("2.5", 0.25f, 4, 1) == 2.5f);
}
static std::string key(uint32_t type, const std::string &path) { return std::to_string(type) + "|" + lower(path); }

int main() {
    test_spin();
    const uint16_t table[] = {0, 1, 0, 0, 12, 1, 2, 0, 12, 11, 2, 0, kTableEnd, 0, 0, 0};
    std::vector<Row> rows = rows_of(table, 8);
    assert(rows.size() == 3 && rows[1].figure == 12 && rows[1].a == 2 && rows[2].kind == 11);

    const std::string m = "data\\chara\\pl\\pl0500\\model\\";
    std::vector<uint8_t> sdl = {'S', 'D', 'L', 0};
    put_ref(sdl, kModelType, m + "pl0570");                       // body (EX2)
    put_ref(sdl, 0x76820d81, "data\\fig\\fig68\\list\\pl0590_00"); // a motion list: not a model
    put_ref(sdl, kModelType, m + "pl0591");                        // EX1's hand, carried by the figure archive
    put_ref(sdl, kModelType, m + "pl0573");                        // head
    put_ref(sdl, kMrlType, m + "pl0570_0");                        // a texture set's material
    std::vector<Ref> refs = refs_of(sdl, "data\\chara\\pl\\pl0500\\");
    assert(refs.size() == 4 && refs[0].path == m + "pl0570" && refs[3].type == kMrlType);

    std::string from[kRoles] = {m + "pl0570", m + "pl0573", "", m + "pl0571", m + "pl0572"};
    std::string to[kRoles] = {m + "pl0500", m + "pl0503", "", m + "pl0501", m + "pl0502"};
    std::set<std::string> have = {key(kModelType, m + "pl0500"), key(kModelType, m + "pl0503"), key(kModelType, m + "pl0591"), key(kMrlType, m + "pl0500_0")};
    std::map<std::string, std::string> paths;
    std::string why;
    assert(plan_paths(refs, from, to, have, paths, why));
    assert(paths.size() == 3 && paths[m + "pl0570"] == m + "pl0500" && paths[m + "pl0570_0"] == m + "pl0500_0" && !paths.count(m + "pl0591"));
    assert(rewrite(sdl, refs, paths));
    assert(refs_of(sdl, "data\\chara\\pl\\pl0500\\")[0].path == m + "pl0500" && refs_of(sdl, "data\\chara\\pl\\pl0500\\")[3].path == m + "pl0500_0");

    // a costume without that state's material, or without a carried model, cannot be worn
    have.erase(key(kMrlType, m + "pl0500_0"));
    assert(!plan_paths(refs_of(sdl, "data\\chara\\pl\\pl0500\\"), to, to, have, paths, why) && why.find("material") != std::string::npos);
    puts("test_figures: ok");
}

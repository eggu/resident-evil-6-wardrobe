// Host tests of src/fit.h: a body on another woman's figure. What other models join stays, nothing folds (cloth far from
// the body too), the rings land on the wearer's, and there and back is the start.
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../src/fit.h"

using outfit::Vec3;
static double far(const Vec3 &a, const Vec3 &b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

int main() {
    const int women[] = {1, 5, 6};
    auto made = [](int w) { return w == 6 ? fit::kAdaA : w; };
    for (int from : women)
        for (int b : women) {
            const int a = made(from), back = made(b), to = b;
            for (Vec3 p : {Vec3{0, 143, 3}, Vec3{5, 142, -5}, Vec3{62, 140, -2}, Vec3{-62, 141, 0}, Vec3{8, 5, 10}, Vec3{-8, 1, -6}})
                assert(far(fit::fitted(p, a, b), p) < 0.2);
            double most = 0;
            for (double y = 0; y < 150; y += 1.7)
                for (double x = -64; x <= 64; x += 0.8)
                    for (double z = -30; z <= 30; z += 1.5) {
                        Vec3 p{x, y, z}, q = fit::fitted(p, a, b);
                        most = std::max(most, far(p, q));
                        assert(from != to || far(p, q) == 0);
                        // a step along any axis stays one: no folds
                        assert(fit::fitted({x + 0.1, y, z}, a, b).x > q.x && fit::fitted({x, y + 0.1, z}, a, b).y > q.y && fit::fitted({x, y, z + 0.1}, a, b).z > q.z);
                        if (y < 74 || y > 84) // but where two rings mix, back again
                            assert(far(fit::fitted(q, back, from), p) < 0.35);
                    }
            assert(most < 3.2 && (from == to || most > 0.5));
        }
    // Ada's hips and thighs are the widest (costume A), her slim costumes grow more on Sherry; Helena's bust is fuller
    for (double y : {76.0, 83.0, 89.0, 95.0})
        assert(fit::fitted({15, y, 0}, 5, 6).x > fit::fitted({15, y, 0}, 5, 1).x && fit::fitted({15, y, 0}, 6, 5).x > fit::fitted({15, y, 0}, fit::kAdaA, 5).x + 0.5);
    assert(fit::made_on(6, 1) == 6 && fit::made_on(5, 0) == 5 && fit::fitted({6, 127, 11}, 5, 1).z > 11.8);
    // the men: clothes made on Jake, on the three others; the soles, the arms' axis and the middle stay, nothing folds
    for (int to : {0, 2, 3}) {
        double most = 0;
        for (Vec3 p : {Vec3{0, 110, -1.5}, Vec3{74, 148, -3.7}, Vec3{9.3, 0, -1.5}})
            assert(far(fit::fitted(p, 4, to), p) < 0.05);
        for (double y = 0; y < 175; y += 1.7)
            for (double x = -72; x <= 72; x += 0.8)
                for (double z = -30; z <= 30; z += 1.5) {
                    Vec3 p{x, y, z}, q = fit::fitted(p, 4, to), mirror = fit::fitted({-x, y, z}, 4, to);
                    most = std::max(most, far(p, q));
                    assert(far(mirror, {-q.x, q.y, q.z}) < 1e-9);
                    assert(fit::fitted({x + 0.1, y, z}, 4, to).x > q.x && fit::fitted({x, y + 0.1, z}, 4, to).y > q.y && fit::fitted({x, y, z + 0.1}, 4, to).z > q.z);
                }
        assert(most > 0.5 && most < 13);
        for (Vec3 p : {Vec3{0, 171, 9}, Vec3{-11, 168, -8}, Vec3{9, 185, -12}}) // what is on his head keeps its shape: parts.ini Fit= sizes it
            assert(far(fit::fitted(p, 4, to), p) < 1e-9);
    }
    assert(fit::fitted({15, 114, 0}, 4, 2).x > 17 && fit::fitted({15, 114, 0}, 4, 2).x > fit::fitted({15, 114, 0}, 4, 3).x && fit::fitted({40, 154, -3.7}, 4, 2).y > 154.5); // Chris is the broadest
    assert(fit::model_of(4) && fit::model_of(5) && !fit::model_of(2) && fit::neck_of(4, 2).jaw > 150 && fit::neck_of(5, 1).jaw < 150 && fit::neck_of(4, 5).jaw < 150); // a woman in his clothes has her own neck
    assert(far(fit::fitted({8, 40, 0}, 4, 4), {8, 40, 0}) == 0 && far(fit::fitted({8, 40, 0}, 4, 5), {8, 40, 0}) == 0);
    assert(far(fit::fitted({8, 40, 0}, 2, 6), {8, 40, 0}) == 0 && far(fit::fitted({8, 40, 0}, -1, 6), {8, 40, 0}) == 0); // others: as they are

    // her own skin tone on the skin maps of another woman's body, under an alias too
    float g[3], stock[3];
    auto worn = [](int from, int to, float red = 0) { fit::Fits f; f.first = from, f.second = to, f.neck[0] = f.neck[1] = f.neck[2] = red; return f; };
    const std::string body = "pl\\m0100\\pl05\\pl0510_21_body_BM";
    assert(fit::skin_gain(body, worn(5, 1), stock) && stock[0] == fit::kWearers[0][0] && !fit::skin_gain("pl\\model\\pl0510_21_body_NM", worn(5, 1), g));
    assert(!fit::skin_gain(body, worn(5, 5), g) && !fit::skin_gain(body, worn(0, 0), g) && !fit::skin_gain("wd5_body_BM", worn(5, 6), g));
    assert(fit::skin_gain(body, worn(5, 1, 0.8f), g) && g[0] == 0.8f && g[2] == 0.8f); // the head she has on
    assert(fit::skin_gain("pl\\m0500\\pl06\\pl0620_skin_BM", worn(6, 5), g) && g[2] > 1.2f && !fit::skin_gain("pl\\m0600\\pl06\\pl0620_skin_BM", worn(5, 6), g)); // Carla's on Sherry; Ada's on Ada
    std::vector<uint8_t> tex(36, 0); // one 4x4 level at 20, padded: two blocks' room, one of the level
    uint32_t head[] = {0x2000009a, 1 | 4 << 6 | 4u << 19, 1 | kTexDxt1 << 8 | 1 << 16, 20};
    memcpy(&tex[0], "TEX", 4), memcpy(&tex[4], head, 16);
    const float from[2][3] = {{180, 140, 120}, {90, 70, 60}}, gain[3] = {0.5f, 1, 2};
    uint32_t bits = 0xe4e4e4e4;
    finish_block(&tex[20], true, false, from[0], from[1], bits);
    std::vector<uint8_t> was = tex;
    assert(fit::tone(tex, gain));
    Palette a = palette_of(&was[20], true), b = palette_of(&tex[20], true);
    for (int t = 0; t < 16; t++)
        for (int i = 0; i < 3; i++)
            assert(std::fabs(b.color[b.bits >> t * 2 & 3][i] - std::min(255.0f, a.color[a.bits >> t * 2 & 3][i] * gain[i])) < 7);
    assert(!memcmp(&tex[0], &was[0], 20) && !memcmp(&tex[28], &was[28], 8));
    // her own chest: the blocks laid at every level on the map of that name and size only; nothing from a damaged file
    float own[3];
    std::vector<uint8_t> map(20 + 4 + 32 + 8, 7), skin; // 8x8 and 4x4
    uint32_t two[] = {0x2000009a, 2 | 8 << 6 | 8u << 19, 1 | kTexDxt1 << 8 | 1 << 16, 24, 56};
    memcpy(&map[0], "TEX", 4), memcpy(&map[4], two, 20);
    auto put = [&](const void *d, size_t n) { skin.insert(skin.end(), (const uint8_t *)d, (const uint8_t *)d + n); };
    const char other[24] = "pl0510_21_body_mm", name[24] = "pl0510_21_body_bm";
    const uint32_t one[] = {1, 2}, size[] = {8, 8, kTexDxt1, 2}, right[] = {1, 0, 1, 2}, all[] = {0, 0, 1, 1};
    const std::vector<uint8_t> five(16, 5), six(8, 6);
    put("WSKN", 4), put(one, 8);
    for (const char *n : {other, name})
        put(n, 24), put(size, 16), put(right, 16), put(&five[0], 16), put(all, 16), put(&six[0], 8);
    std::vector<uint8_t> laid = map;
    assert(fit::patch(laid, "pl\\m0610\\pl0510_21_body_BM", skin, own));
    for (size_t i = 24; i < map.size(); i++)
        assert(laid[i] == (i >= 56 ? 6 : (i - 24) / 8 % 2 ? 5 : 7));
    for (size_t cut = 0; cut < skin.size(); cut++) {
        laid = map;
        assert(!fit::patch(laid, "x\\pl0510_21_body_BM", std::vector<uint8_t>(skin.begin(), skin.begin() + (long)cut), own) && laid == map);
    }
    assert(!fit::patch(laid, "x\\pl0510_21_body_NM", skin, own) && !fit::patch(tex, "x\\pl0510_21_body_BM", skin, own)); // no such map; another size
    // with what the blocks were cut from at its end: on the same picture in any smaller size and tone, and on no other
    std::vector<uint8_t> full = skin, half(20 + 8, 7), pale, drawn;
    const uint32_t small[] = {0x2000009a, 1 | 4 << 6 | 4u << 19, 1 | kTexDxt1 << 8 | 1 << 16, 20}, level = 1;
    memcpy(&half[0], "TEX", 4), memcpy(&half[4], small, 16);
    for (int i = 0; i < 2; i++)
        for (const auto &part : {std::vector<uint8_t>((const uint8_t *)&level, (const uint8_t *)(&level + 1)), std::vector<uint8_t>((const uint8_t *)all, (const uint8_t *)(all + 4)), std::vector<uint8_t>(8, 7)})
            full.insert(full.end(), part.begin(), part.end());
    auto lay = [&](std::vector<uint8_t> on) { const auto before = on; const bool okay = fit::patch(on, "x\\pl0510_21_body_BM", full, own); assert(okay || on == before); return okay ? on : std::vector<uint8_t>(); };
    laid = map, assert(fit::patch(laid, "x\\pl0510_21_body_BM", skin, own) && lay(map) == laid && own[1] == 1);
    assert(!fit::patch(half, "x\\pl0510_21_body_BM", skin, own)); // not known to be the same picture
    pale = drawn = half, laid = lay(half);
    assert(laid.size() == half.size() && own[1] == 1 && std::all_of(laid.begin() + 20, laid.end(), [](uint8_t v) { return v == 6; }));
    const float faint[3] = {0, 226 * 0.8f, 57 * 0.8f}, red[3] = {200, 0, 0};
    finish_block(&pale[20], true, true, faint, faint, bits), finish_block(&drawn[20], true, true, red, red, bits);
    laid = lay(pale);
    Palette six6 = palette_of(&six[0], true);
    assert(!laid.empty() && std::fabs(own[1] - 0.8f) < 0.02f && std::fabs(palette_of(&laid[20], true).color[0][1] - six6.color[0][1] * 0.8f) < 5);
    assert(lay(drawn).empty() && own[1] == 1);
    for (size_t cut = 0; cut < full.size(); cut++) {
        laid = half;
        assert(!fit::patch(laid, "x\\pl0510_21_body_BM", std::vector<uint8_t>(full.begin(), full.begin() + (long)cut), own) && laid == half);
    }
    { // saved without its small levels: told by the last it has
        std::vector<uint8_t> alone(20 + 32, 7);
        const uint32_t top[] = {0x2000009a, 1 | 8 << 6 | 8u << 19, 1 | kTexDxt1 << 8 | 1 << 16, 20};
        memcpy(&alone[0], "TEX", 4), memcpy(&alone[4], top, 16);
        const std::vector<uint8_t> on = lay(alone);
        assert(!on.empty() && own[1] == 1);
        for (size_t i = 20; i < on.size(); i++)
            assert(on[i] == ((i - 20) / 8 % 2 ? 5 : 7));
        for (size_t at = 20; at < alone.size(); at += 8)
            memcpy(&alone[at], &drawn[20], 8);
        assert(lay(alone).empty());
        std::vector<uint8_t> bad = full;
        for (uint32_t deep : {2u, 12u, 0xffffffffu}) { // its picture at a level where the map has no such rectangle
            memcpy(&bad[bad.size() - 8 - 16 - 4], &deep, 4), alone = map;
            assert(!fit::patch(alone, "x\\pl0510_21_body_BM", bad, own) && alone == map);
        }
    }
    { // the map twice, the small one first for 1.0.0, which looks no further than the first of a name: the last one counts
        const std::vector<uint8_t> good = full;
        const uint32_t count = 3, less[] = {4, 4, kTexDxt1, 1}, zero = 0;
        std::vector<uint8_t> first(name, name + 24), its((const uint8_t *)&zero, (const uint8_t *)(&zero + 1));
        first.insert(first.end(), (const uint8_t *)less, (const uint8_t *)(less + 4)), first.insert(first.end(), (const uint8_t *)all, (const uint8_t *)(all + 4)), first.insert(first.end(), 8, (uint8_t)9);
        its.insert(its.end(), (const uint8_t *)all, (const uint8_t *)(all + 4)), its.insert(its.end(), 8, (uint8_t)7);
        full.insert(full.begin() + (long)skin.size(), its.begin(), its.end()), full.insert(full.begin() + 12, first.begin(), first.end());
        memcpy(&full[8], &count, 4);
        const std::vector<uint8_t> twice = lay(map), once = lay(half);
        full = good;
        assert(!twice.empty() && twice == lay(map) && !once.empty() && once == lay(half));
    }
    half[8 + 1] = 2, assert(lay(half).empty()); // 8 wide, 4 high: another map
    for (size_t row : {full.size() - 8 - 12, skin.size() - 8 - 12}) { // rows where the sums of a 32-bit plugin would come round to 0
        const std::vector<uint8_t> good = full;
        std::fill_n(full.begin() + (long)row, 4, (uint8_t)0xff);
        assert(lay(map).empty() && lay(half).empty());
        full = good;
    }
    full[full.size() - 8 - 16] = 1, assert(lay(map).empty()); // its picture beyond the map
    laid = map;
    skin[skin.size() - 8 - 16 - 16 - 16 + 0] = 2; // a rectangle beyond the map
    assert(!fit::patch(laid, "x\\pl0510_21_body_BM", skin, own) && laid == map);
    // the files that go with the plugin: each map with the picture it was cut from
    const std::string here = __FILE__, skins = here.substr(0, here.rfind("tests")) + "data/Wardrobe/_skins/";
    for (const auto &file : {std::make_pair("Ada", 5), std::make_pair("Helena", 7), std::make_pair("Sherry", 5)}) {
        std::ifstream in(skins + file.first + ".skin", std::ios::binary);
        const std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        int found = 0;
        for (const char *n : {"pl0510_21_body_bm", "pl0510_21_body_mm", "pl0510_21_body_nm", "pl0110_23_skin_bm", "pl0520_22_hand_bm", "pl0620_skin_bm", "pl0620_hand_bm", "pl0690_16_arm_bm", "pl0670_16_arm_bm"}) {
            fit::Chest c;
            if (fit::chest_of(std::string("x\\") + n, data, c))
                found++, assert(c.base.wide && c.size[0] >= 512 && (c.cuts.size() >= 9 || !strcmp(n, "pl0620_hand_bm")));
        }
        assert(found == file.second);
        const std::string carla = "pl0620_skin_bm";
        const auto at = std::search(data.begin(), data.end(), carla.begin(), carla.end());
        fit::Chest c;
        if (at != data.end()) // 1.0.0 takes the first and lays it only on a map of its size, the game's own; this one the last, on any
            assert(at[24] == 0 && at[25] == 2 && fit::chest_of("x\\" + carla, data, c) && c.size[0] == 2048);
    }
    tex[13] = 0x1f;
    assert(!fit::tone(tex, gain));
    puts("test_fit: ok");
}

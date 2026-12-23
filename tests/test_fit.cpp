// Host tests of src/fit.h: a body on another woman's figure. What other models join stays, nothing folds (cloth far from
// the body too), the rings land on the wearer's, and there and back is the start.
#include <cassert>
#include <cmath>
#include <cstdio>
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
    assert(fit::patch(laid, "pl\\m0610\\pl0510_21_body_BM", skin));
    for (size_t i = 24; i < map.size(); i++)
        assert(laid[i] == (i >= 56 ? 6 : (i - 24) / 8 % 2 ? 5 : 7));
    for (size_t cut = 0; cut < skin.size(); cut++) {
        laid = map;
        assert(!fit::patch(laid, "x\\pl0510_21_body_BM", std::vector<uint8_t>(skin.begin(), skin.begin() + cut)) && laid == map);
    }
    assert(!fit::patch(laid, "x\\pl0510_21_body_NM", skin) && !fit::patch(tex, "x\\pl0510_21_body_BM", skin)); // no such map; another size
    skin[skin.size() - 8 - 16 - 16 - 16 + 0] = 2; // a rectangle beyond the map
    assert(!fit::patch(laid, "x\\pl0510_21_body_BM", skin) && laid == map);
    tex[13] = 0x1f;
    assert(!fit::tone(tex, gain));
    puts("test_fit: ok");
}

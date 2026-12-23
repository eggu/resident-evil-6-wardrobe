// Host checks of src/live.h: level matching against a game-trimmed texture, row copies, the painter of a shared
// texture, retire timing and the blink.
#include <cassert>
#include <algorithm>
#include <cstdio>
#include "../src/live.h"

int main() {
    TexInfo file;
    file.width = 2048, file.height = 1024, file.mips = 12, file.format = kTexDxt1;
    // the game's quality setting dropped the top level: live level 0 is file level 1
    assert(live_first_level(file, 2048, 1024) == 0 && live_first_level(file, 1024, 512) == 1 && live_first_level(file, 1, 1) == 11);
    assert(live_first_level(file, 1000, 512) == -1 && live_first_level(file, 1024, 1024) == -1);
    std::vector<std::pair<int, int>> levels;
    for (int i = 1; i < 12; i++)
        levels.emplace_back(std::max(1, 2048 >> i), std::max(1, 1024 >> i));
    assert(live_levels_match(file, 1, levels));
    levels.push_back({1, 1}); // one level more than the file has from level 1
    assert(!live_levels_match(file, 1, levels));
    levels.pop_back(), levels[3].first = 99;
    assert(!live_levels_match(file, 1, levels) && !live_levels_match(file, -1, {{2048, 1024}}) && !live_levels_match(file, 0, {}));
    // rows of blocks: 4x4 DXT1 blocks of 8 bytes, DXT5 16; the game's short 2x2 level is not copied
    LevelRows r = level_rows(kTexDxt1, 64, 32, 64 / 4 * 32 / 4 * 8);
    assert(r.rows == 8 && r.bytes == 16 * 8);
    r = level_rows(kTexDxt5, 8, 8, 64);
    assert(r.rows == 2 && r.bytes == 32);
    assert(level_rows(kTexDxt1, 2, 2, 2).rows == 0 && level_rows(kTexDxt1, 2, 2, 8).rows == 1 && level_rows(kTexSpecular, 8, 8, 64).rows == 2 && level_rows(0x1e, 8, 8, 64).rows == 0);
    // a shared texture: the first shown costume that loads the file and paints it; Monitor borrows 0500's set 3 for heads
    std::vector<std::pair<int, uint8_t>> shown = {{6, 0x00}, {5, 0x01}};
    assert(live_painter("upltex0500_3.arc", "x\\pl0500_03Hair_BM", shown) == 1);
    assert(live_painter("upltex0500_3.arc", "x\\pl0500_20_jacket_BM", shown) == (size_t)-1); // not Monitor's to paint
    assert(live_painter("upltex0500_0.arc", "x\\pl0500_03Hair_BM", shown) == (size_t)-1);    // Monitor does not load set 0
    shown.insert(shown.begin(), {5, 0x00});                                                  // Europe shown too: its own set
    assert(live_painter("upltex0500_3.arc", "x\\pl0500_20_jacket_BM", shown) == 0);
    // what is sent: a known look only when it differs; an unknown one (loaded anew) whenever the texture can be painted
    const std::string red = "|gun:1:200,0,0:100", none;
    assert(!live_send(red, &red, true) && live_send(none, &red, true) && live_send(red, &none, false));
    assert(live_send(none, nullptr, true) && live_send(red, nullptr, false) && !live_send(none, nullptr, false));
    // retire: kept kRetireFrames frames, then handed back once
    RetireList<int> retired;
    retired.add(7);
    for (unsigned f = 0; f < kRetireFrames; f++)
        assert(retired.tick().empty());
    std::vector<int> out = retired.tick();
    assert(out.size() == 1 && out[0] == 7 && retired.items.empty() && retired.tick().empty());
    // blink: lit, normal, lit ... then done
    assert(blink_lit(0) && !blink_lit(kBlinkStep) && blink_lit(2 * kBlinkStep) && !blink_lit(kBlinkFrames) && blink_done(kBlinkFrames) && !blink_done(0));
    // a mod that changes only textures, and one that changes a model
    auto arc = [](std::vector<std::pair<std::string, uint32_t>> v) {
        std::vector<ArcEntry> out;
        for (auto &p : v) {
            ArcEntry e;
            e.path = p.first, e.type = p.second, e.size = 10;
            out.push_back(e);
        }
        return out;
    };
    std::vector<ArcEntry> game = arc({{"m\\pl0100", kModelType}, {"m\\Skin_BM", kTexType}, {"m\\Coat_BM", kTexType}});
    std::vector<ArcEntry> mod = arc({{"m\\pl0100", kModelType}, {"m\\Skin_BM", kTexType}, {"m\\Coat_BM", kTexType}, {"m\\New_BM", kTexType}});
    std::set<std::string> changed;
    auto coatDiffers = [&](size_t i, size_t j) { return !(game[i].path == "m\\Coat_BM" && mod[j].path == "m\\Coat_BM"); };
    assert(texture_only(game, mod, coatDiffers, changed) && changed == std::set<std::string>({"m\\coat_bm", "m\\new_bm"}));
    assert(!texture_only(game, mod, [](size_t, size_t) { return false; }, changed)); // the model differs
    assert(!texture_only(mod, arc({{"m\\Skin_BM", kTexType}}), [](size_t, size_t) { return true; }, changed)); // the model is gone
    puts("test_live: ok");
}

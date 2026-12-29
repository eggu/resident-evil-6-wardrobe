// Host checks of src/costumes.h: c++ -std=c++17 tests/test_costumes.cpp && ./a.out
#include "../src/costumes.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    // every section the panel writes is kept over a restart
    for (const char *name : {"Preset", "Preset shuffle off", "Preset removed", "Stocking preset", "Stocking shuffle off", "Shuffle off", "Stockings", "Briefs", "Wet", "Parts Ada A", "Tint Ada A @ Mod"})
        assert(kept_section(name));
    assert(!kept_section("Costumes"));
    // class ids match the registrations in BH6.exe
    assert(class_id(0, 0x11) == 0x1000011);
    assert(class_id(1, 0x02) == 0x1000102);
    assert(class_id(6, 0x12) == 0x1000612);
    // a choice only applies when that class exists for the character
    assert(resolve_costume(0, 0x00, 0x11) == 0x11);
    assert(resolve_costume(0, 0x01, kGameDefault) == 0x01);
    assert(resolve_costume(0, 0x00, 0x02) == 0x00); // Leon has no 0x102 (Debola is Helena's)
    assert(resolve_costume(1, 0x00, 0x02) == 0x02);
    assert(resolve_costume(7, 0x00, 0x01) == 0x00);
    // Deborah is in the body model of Helena's third costume alone
    assert(carries_deborah(1, 0x02) && !carries_deborah(1, 0x00) && !carries_deborah(1, kGameDefault) && !carries_deborah(6, 0x02));
    assert(clothes_of(1, 0x02, true, 0x10) == 0x10 && clothes_of(1, 0x02, false, 0x10) == 0x02 && clothes_of(1, 0x02, true, kGameDefault) == 0x02 && clothes_of(1, 0x00, true, 0x10) == 0x00);
    // ... made from two stages before hers, in no other (chapter 3 begins at 204); the common packages say nothing of it
    assert(deborah_stage("s0202.arc") == 1 && deborah_stage("s0279.arc") == 1 && deborah_stage("s0209.arc") == 1);
    for (const char *other : {"s0105.arc", "s0210.arc", "s0200.arc", "s0201.arc", "s0203.arc", "s0204.arc", "s0206.arc", "s0207.arc", "s0250.arc", "s0272.arc", "s1202.arc"})
        assert(deborah_stage(other) == 0);
    assert(deborah_stage("s0006.arc") == -1 && deborah_stage("game.arc") == -1 && deborah_stage("s02x9.arc") == -1 && deborah_stage("s0209.arc2") == -1);
    // INI round trip
    assert(parse_choice(3, "canon") == 0x03 && format_choice(3, 0x03) == "Canon");
    assert(parse_choice(3, "Game") == kGameDefault && format_choice(3, kGameDefault) == "Game");
    assert(parse_choice(0, "Debola") == kGameDefault);
    assert(costume_label(0, 0x10) == "Extra 1 (Omake00)");
    // archive names
    ArchiveName a = parse_archive("uPl00LeonOmake01.arc");
    assert(a.character == 0 && a.costume == 0x11);
    a = parse_archive("UPL01HANDLEFTHELENADEBOLA.ARC");
    assert(a.character == 1 && a.costume == 0x02);
    a = parse_archive("uPl00AcHeadLeonUsa.arc");
    assert(a.character == 0 && a.costume == 0x00);
    a = parse_archive("uPl07Helper02.arc");
    assert(a.character == 7 && a.costume == 0x02);
    a = parse_archive("uPlTex0420_3.arc");
    assert(a.character == 4 && a.costume == -1);
    a = archive_owner("upltex0600_1.arc"); // the panel names whose files are made: Ada A's set, and one no costume has the digit of
    assert(a.character == 6 && a.costume == 0x00);
    a = archive_owner("uPlTex0690_0.arc");
    assert(a.character == 6 && a.costume == -1);
    assert(archive_owner("upl06adaa.arc").costume == 0x00 && archive_owner("fig50.arc").character < 0);
    assert(parse_archive("uPl0300InjArm.arc").character < 0);
    assert(parse_archive("uPlVoice00_veng.arc").character < 0);
    assert(parse_archive("uPl30Ellis.arc").character < 0);
    assert(parse_archive("uPl00LeonOmake01.tex").character < 0);
    // Ada's chapters name costume A (0): loaded for its cutscene face only while Extra 1 (0x10) is worn
    assert(stage_only(6, 0, 0, 0x10) && !stage_only(6, 0x10, 0, 0x10) && !stage_only(6, 0, 0, 0) && !stage_only(6, 0, 0, kGameDefault));
    assert(!stage_only(6, 0, kGameDefault, 0x10) && !stage_only(6, -1, 0, 0x10));
    // variants and redirects
    assert(variant_name("Pirate Leon\\nativePC\\arc\\DX9") == "Pirate Leon");
    assert(variant_name("Pack\\Red") == "Pack\\Red");
    Variant red{"Red", {{"upl00leonusa.arc", L"m\\upl00leonusa.arc"}, {"upl00headleonusa.arc", L"m\\h.arc"},
                        {"upltex0000_0.arc", L"m\\t.arc"}, {"upl00leonasia.arc", L"m\\asia.arc"}}};
    assert(variant_covers(red, 0, 0x00) && variant_covers(red, 0, 0x01) && !variant_covers(red, 0, 0x10));
    auto r = build_redirects({red}, {{0 << 8 | 0x00, "Red"}});
    assert(r.size() == 3 && r.count("upltex0000_0.arc") && !r.count("upl00leonasia.arc"));
    assert(build_redirects({red}, {{0 << 8 | 0x00, "Blue"}}).empty());
    // Fluffy Mod Manager option names, and the game-wide pack count
    assert(modinfo_name("\xef\xbb\xbfname=Red Dress\r\nauthor=x\r\n") == "Red Dress");
    assert(modinfo_name("addonfor = Pack\nname = Blue\n") == "Pack - Blue" && modinfo_name("author=x").empty());
    assert(modinfo_value("name=A\r\nstockings=yes\r\nwears=Ada.A", "stockings") == "yes");
    assert(modinfo_version("version: 1") == "v1" && modinfo_version("1.0") == "v1.0" && modinfo_version("v1.0") == "v1.0" && modinfo_version("Alpha") == "Alpha" && modinfo_version("Version").empty() && modinfo_version("").empty());
    // a load is an open with the player made after it, or the player alone (a checkpoint: nothing changed, nothing read)
    CostumeLoads loads;
    loads.open(1), loads.made(1);
    assert(loads.of(1) == 1 && loads.of(2) == 0);
    loads.made(1);
    assert(loads.of(1) == 2);
    loads.open(1), loads.open(1), loads.made(1), loads.made(2);
    assert(loads.of(1) == 4 && loads.of(2) == 1);
    assert(shuffle_outfit("<outfit> Ada.Omake00") && !shuffle_outfit("original") && !shuffle_outfit("Red"));
    const auto lines = modinfo_rows("\xef\xbb\xbfname=A\r\nPart.Hat trim = on 1,2,3 80 hide\r\n; a note\r\nTint.data\\x_BM=1 1 1 1\r\nWetness=40");
    assert(lines.size() == 4 && lines[1].first == "Part.Hat trim" && lines[1].second == "on 1,2,3 80 hide" && lines[2].first == "Tint.data\\x_BM" && lines[3].second == "40");
    assert(percent_value("40") == 40 && percent_value(" 40 %") == 40 && percent_value("0") == 0 && percent_value("140") == 100 && percent_value("-3") == 0);
    assert(percent_value("") == -1 && percent_value("wet") == -1 && percent_value("40.5") == -1 && percent_value("40 % x") == -1);
    assert(modinfo_value("stockings=yes\r\nstocking=on 1,2,3 30 tights B=sheer;;1\r\n", "stocking") == "on 1,2,3 30 tights B=sheer;;1");
    assert(modinfo_value("body=Sherry\r\nfigure=150,95,105,110,100\r\n", "figure") == "150,95,105,110,100");
    assert(modinfo_value("name=A\r\nWears = Ada.A\r\n", "wears") == "Ada.A" && modinfo_value("name=A", "wears").empty());
    assert(modinfo_name(std::string("\xff\xfen\0a\0m\0e\0=\0Z\0", 14)) == "Z");
    Variant pack{"Pack", {{"upl00leonusa.arc", L"a"}, {"upl00headleonusa.arc", L"b"}, {"upltex0000_0.arc", L"c"}, {"upl01helenausa.arc", L"d"}}};
    assert(costumes_dressed({pack}) == 3);
    // a shuffled costume wears its drawn mod, nothing before the first draw; other rows pass through
    auto worn = worn_selection({{1, kModShuffle}, {2, "Red"}, {3, kModShuffle}, {4, kModShuffle}}, {{1, "Blue"}, {2, "Green"}, {4, kModOriginal}});
    assert(worn.size() == 2 && worn[1] == "Blue" && worn[2] == "Red" && !worn.count(3) && !worn.count(4));
    assert(game_archive("C:\\RE6\\nativePC\\arc\\DX9\\uPl00LeonUsa.arc") == "upl00leonusa.arc");
    assert(game_archive("C:\\Games\\Wardrobe\\RE6\\nativePC\\arc\\DX9\\uPl00LeonUsa.arc") == "upl00leonusa.arc");
    assert(game_archive("C:\\RE6\\nativePC\\arc\\DX9\\s0100.arc").empty());
    // cutscene model paths follow the story choice
    auto sherryEx1 = [](int c) { return c == 5 ? (uint8_t)0x10 : kGameDefault; };
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0500", sherryEx1) == "data\\chara\\pl\\pl0500\\model\\pl0590");
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0501", sherryEx1) == "data\\chara\\pl\\pl0500\\model\\pl0591");
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0542", sherryEx1).empty()); // no such model
    // a cutscene-only body (e3070's hurt Sherry) becomes the chosen body; Leon's cutscene head does not
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0530", sherryEx1) == "data\\chara\\pl\\pl0500\\model\\pl0590");
    // Carla (pl0620-pl0622) stands beside Ada in e4070 and others: Ada's choice is not hers
    auto adaA = [](int c) { return c == 6 ? (uint8_t)0x00 : kGameDefault; };
    auto adaCarla = [](int c) { return c == 6 ? (uint8_t)0x02 : kGameDefault; };
    for (const char *carla : {"pl0620", "pl0621", "pl0622"})
        assert(chosen_model_path(std::string("data\\chara\\pl\\pl0600\\model\\") + carla, adaA).empty());
    assert(chosen_model_path("data\\chara\\pl\\pl0600\\model\\pl0610", adaA) == "data\\chara\\pl\\pl0600\\model\\pl0600");
    assert(chosen_model_path("data\\chara\\pl\\pl0600\\model\\pl0600", adaCarla) == "data\\chara\\pl\\pl0600\\model\\pl0620");
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0540", sherryEx1) == "data\\chara\\pl\\pl0500\\model\\pl0590");
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0503", sherryEx1).empty()); // head stays
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0590", sherryEx1).empty()); // already chosen
    assert(chosen_model_path("data\\chara\\pl\\pl0400\\model\\pl0400", sherryEx1).empty()); // Jake: no choice
    assert(chosen_model_path("data\\chara\\pl\\pl0500\\model\\pl0500_0", sherryEx1).empty());
    assert(chosen_model_path("data\\event\\face\\pl0500\\cs_pl0500", sherryEx1).empty());
    auto leonAsia = [](int c) { return c == 0 ? (uint8_t)0x01 : kGameDefault; };
    assert(chosen_model_path("DATA\\chara\\pl\\pl0000\\model\\pl0002", leonAsia) == "DATA\\chara\\pl\\pl0000\\model\\pl0012");
    // The campaign heads without materials of their own; not the event faces, bodies, extra costumes' heads or states.
    const std::string pl = "data\\chara\\pl\\pl";
    assert(stage_head(pl + "0000\\model\\pl0003") == 0 && stage_head(pl + "0000\\model\\pl0013") == 0);
    assert(stage_head(pl + "0100\\model\\pl0103") == 1 && stage_head(pl + "0600\\model\\pl0603") == 6);
    for (const char *other : {"0000\\model\\pl0000", "0000\\model\\pl0073", "0600\\model\\pl0623", "0300\\model\\pl0333", "0700\\model\\pl0703",
                              "0100\\model\\pl0003", "0000\\model\\pl0003_2"})
        assert(stage_head(pl + other) == -1);
    assert(stage_head("data\\event\\face\\pl0000\\cs_pl0000") == -1 && stage_head("") == -1);
    assert(step_choice(0, 3, 1) == 1 && step_choice(2, 3, 1) == 0 && step_choice(0, 3, -1) == 2 && step_choice(0, 1, -1) == 0 && step_choice(0, 0, 1) == 0);
    puts("test_costumes: ok");
}

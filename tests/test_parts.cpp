// Host checks of src/parts.h and src/cache_evict.h: grouping, archive names, borrowed sets, cache names and eviction.
#include <cassert>
#include <cstdio>
#include "../src/cache_evict.h"
#include "../src/parts.h"

static const char *key(const char *path) {
    static std::string s;
    return (s = part_key(path)).c_str();
}
#define SAME(path, want) assert(part_key(path) == want)

int main() {
    // grouping: the garment named in the texture, damaged sets and second sheets with it
    SAME("data\\chara\\pl\\pl0520\\model\\pl0520_23_pants_BM", "pants");
    SAME("data\\chara\\pl\\pl0500\\model\\pl0520_73_pants_d1_BM", "pants");
    SAME("pl0600_71shirt_d2_BM", "shirt");
    SAME("pl0600_04shirt_BM", "shirt");
    SAME("pl0500_62face_d3_BM", "face");
    SAME("pl0500_00face_BM", "face");
    SAME("pl0620_boots_BM", "boots");
    SAME("pl0620_dress_under_BM", "dress_under");
    SAME("pl0100_00hair_01_BM", "hair");
    SAME("pl0500_03Hair_BM", "hair");
    SAME("pl0190_21skin_BM", "skin");
    SAME("pl0190_20_skin_BM", "skin");
    SAME("pl0100_70body_d1_BM", "body");
    SAME("pl0100_00eye_BM", "eyes");
    SAME("pl0100_00eye_s_BM", "eyes");
    SAME("pl0100_00eyeCov_BM", "eyecov");
    SAME("pl0500_26glove_BM", "glove");
    // not parts
    for (const char *no : {"data\\chara\\textures\\pl_Blood_BM", "pl_earLight_BM", "pl0100_00_earLight_BM", "BH_human_eye_BM", "tx0077_BM",
                           "em4510_01body_A_BM", "pl0500_31FS_BM", "pl0500_35FurFs_BM", "pl0300_21FS2_BM", "pl0110_31_pantsFS_BM",
                           "effect\\mod\\008c\\pl0500_23_pants_BM", "pl0520_23_pants_NM", "pl0520_23_pants_MM", "pl05_pants_BM", ""})
        assert(!*key(no));
    assert(part_label("dress_under") == "Dress under" && part_from_label("Dress Under") == "dress_under");

    // archives of a costume: body, four part archives, the texture sets of the game's table
    std::vector<CostumeArchive> a = costume_archives(5, 0x02);
    assert(a[0].file == "upl05sherryasia.arc" && a[1].file == "upl05headsherryasia.arc" && a[4].file == "upl05handrightsherryasia.arc");
    assert(a.size() == 9 && a[5].file == "upltex0520_0.arc" && a[8].file == "upltex0520_3.arc" && !a[5].borrowed);
    std::vector<CostumeArchive> snow = costume_archives(5, 0x03); // Snow: sets 1-3 of Europe's 0500, borrowed
    assert(snow.size() == 8 && snow[5].file == "upltex0500_1.arc" && snow[7].file == "upltex0500_3.arc" && snow[5].borrowed);
    std::vector<CostumeArchive> monitor = costume_archives(5, 0x01);
    assert(monitor.size() == 6 && monitor[5].file == "upltex0500_3.arc" && monitor[5].borrowed);
    // Snow's and Helena Debola's hands take another costume's materials; Monitor's and Europe's do not
    assert(borrows_hands(5, 0x03, "upltex0500_0.arc") && borrows_hands(4, 0x03, "upltex0400_2.arc") && borrows_hands(1, 0x02, "upltex0100_1.arc"));
    assert(!borrows_hands(5, 0x01, "upltex0500_3.arc") && !borrows_hands(5, 0x00, "upltex0500_0.arc") && !borrows_hands(5, 0x03, "upltex0520_0.arc"));
    assert(!borrows_hands(5, 0x03, "upl05sherrysnow.arc") && !borrows_hands(5, kGameDefault, "upltex0500_0.arc") && !borrows_hands(-1, 0x03, "upltex0500_0.arc"));
    assert(costume_archives(6, 0x01).size() == 5); // Ada B: no row, no set
    assert(existing_state(1, 0, 3) == 2 && existing_state(0, 0, 3) == 2); // uPlTex0100_3 / 0000_3 do not exist
    assert(existing_state(1, 1, 3) == 3 && existing_state(1, 0, 2) == 2 && existing_state(2, 0, 4) == 4 && existing_state(5, 0, 3) == 3);
    assert(costume_archives(6, 0x10).size() == 5 && costume_archives(6, 0x10)[0].file == "upl06adaomake00.arc");
    assert(costume_archives(0, 0x01)[5].file == "upltex0010_0.arc" && costume_archives(1, 0x07).empty());
    for (const CostumeArchive &f : a) // every name is one the redirect recognizes as this character's
        assert(parse_archive(f.file).character == 5);
    // a borrowed set paints only head maps; a costume's own archives every map
    assert(archive_paints(snow[5], "x\\pl0500_03Hair_BM") && !archive_paints(snow[5], "x\\pl0500_23_pants_BM"));
    assert(archive_paints(a[5], "x\\pl0520_23_pants_BM"));
    // paint order: the costume whose own archive it is first, a borrower only for head maps
    std::vector<std::pair<int, uint8_t>> who = {{5, 0x03}, {5, 0x00}, {5, 0x01}}; // Snow, Europe (owner of 0500), Monitor
    std::vector<size_t> order = paint_order("upltex0500_3.arc", "x\\pl0500_03Hair_BM", who);
    assert(order.size() == 3 && order[0] == 1 && order[1] == 0 && order[2] == 2);
    order = paint_order("upltex0500_3.arc", "x\\pl0500_20_jacket_BM", who);
    assert(order.size() == 1 && order[0] == 1);
    assert(paint_order("upltex0500_0.arc", "x\\pl0500_03Hair_BM", who).size() == 1); // Monitor and Snow do not load set 0
    // cache names: the source and every paint key count, case of the path does not
    std::map<size_t, TexturePaint> plan;
    plan[3].key = "|pants.z:1:200,0,0:100";
    assert(cache_name("upltex0520_0.arc", "src|1|2", plan) != cache_name("upltex0520_0.arc", "src|1|3", plan));
    assert(cache_name("upltex0520_0.arc", "src|1|2", plan) == cache_name("upltex0520_0.arc", "SRC|1|2", plan));
    std::string name = cache_name("upltex0520_0.arc", "src", plan);
    assert(name.compare(0, 13, "upltex0520_0.") == 0 && name.size() == 13 + 8 + 4);
    std::map<size_t, TexturePaint> other = plan;
    other[3].key = "|pants.z:1:200,0,0:99";
    assert(cache_name("f.arc", "s", other) != cache_name("f.arc", "s", plan));

    // cache eviction (RE5's rule): oldest first, in-use files stay
    const uint64_t MB = 1 << 20;
    std::vector<CacheFile> files{{"b", 300 * MB, 20, false}, {"a", 300 * MB, 10, false}, {"used", 300 * MB, 1, true}, {"c", 300 * MB, 30, false}};
    assert(cache_evict(files, 700 * MB) == std::vector<std::string>({"a", "b"}));
    assert(cache_evict(files, 1200 * MB).empty() && cache_evict(files, 0).empty());
    assert(cache_evict(files, kCacheClearAll) == std::vector<std::string>({"a", "b", "c"}));
    // versions: the files in use and as many before them stay, two in all at least; another archive's or a nameless one's count apart
    { // shared new data counts for the archive used last: evicting the older one frees its own alone
        std::vector<CacheFile> f = {{"a.arc", 1, 1, false}, {"b.arc", 1, 2, false}, {"c.arc", 1, 0, true}};
        cache_share(f, {{"a.arc", {"x", "y"}}, {"b.arc", {"y", "z"}}, {"c.arc", {"z", "gone"}}}, {{"x", 10}, {"y", 20}, {"z", 40}});
        assert(f[0].size == 11 && f[1].size == 21 && f[2].size == 41);
        assert(cache_evict(f, 65) == std::vector<std::string>({"a.arc"}) && cache_evict(f, 72).size() == 1 && cache_evict(f, 73).empty());
    }
    auto old = [](std::vector<CacheFile> f) { return cache_old_versions(f, cache_group); };
    assert(old({{"d\\u.outfit.00000001.arc", 1, 1, false}, {"d\\u.outfit.00000002.arc", 1, 2, false}, {"d\\u.outfit.00000003.arc", 1, 3, true}, {"d\\u.00000004.arc", 1, 0, false}}) ==
           std::vector<std::string>({"d\\u.outfit.00000001.arc"}));
    assert(old({{"u.face.00000001.arc", 1, 1, false}, {"u.face.00000002.arc", 1, 2, false}, {"u.face.00000003.arc", 1, 3, true}, {"u.face.00000004.arc", 1, 3, true}}).empty());
    assert(old({{"tex.aaaaaaaa00000001.9.bin", 1, 1, false}, {"tex.aaaaaaaa00000002.9.bin", 1, 2, false}, {"tex.aaaaaaaa00000003.9.bin", 1, 3, false}, {"tex.bbbbbbbb00000003.9.bin", 1, 0, false}}) ==
           std::vector<std::string>({"tex.aaaaaaaa00000001.9.bin"}));
    assert(old({{"a.txt", 1, 1, false}, {"b.txt", 1, 2, false}, {"c.txt", 1, 3, false}}).empty() && cache_group("plain.arc").empty());
    assert(cache_stale_tmp("x.arc.tmp", 0, 1000, 600) && !cache_stale_tmp("x.arc", 0, 1000, 600));
    { // hidden parts: a model takes the MRL beside it, or a texture set's when that one is a stub
        std::vector<ArcEntry> e(2);
        e[0].path = e[1].path = "data\\chara\\pl\\pl0100\\model\\pl0100";
        e[0].type = kModelType, e[1].type = outfit::kMrlType, e[1].size = 28;
        auto set = std::make_shared<const std::vector<uint8_t>>(64, 1);
        std::map<size_t, TexturePaint> plan;
        hide_plan(e, {{"vest_bm", {}}}, plan, set);
        assert(plan.size() == 1 && plan[0].hideMrl == 1 && plan[0].mrl == set && plan[0].key == "hide:vest_bm");
        e[1].size = 4000, plan.clear();
        hide_plan(e, {{"vest_bm", {}}}, plan, set);
        assert(!plan[0].mrl);
        plan.clear();
        hide_plan(e, {}, plan, set);
        assert(plan.empty());
        e[0].path = e[1].path = "effect\\mod\\000c\\md000c_02"; // an effect model: never edited
        hide_plan(e, {{"vest_bm", {}}}, plan, set);
        assert(plan.empty());
        // a costume's own hat is hidden in the head's archive, its belts of the same map in the body's
        std::vector<PartDef> both = parts_parse("[hat]\nHide=head\nTexture=a\\Prop_BM\n[belts]\nHide=1\nTexture=a\\prop_BM\nTexture=a\\gun_BM\n");
        std::vector<PartState> hid = part_states_from(both, {{"hat", "off 0,0,0 hide"}});
        auto names = [](const outfit::Hidden &h) {
            std::string out;
            for (const auto &m : h)
                out += m.first + (m.second.at ? "* " : " ");
            return out;
        };
        assert(hidden_maps(both, hid).empty() && names(hidden_maps(both, hid, true)) == "prop_bm ");
        hid = part_states_from(both, {{"belts", "off 0,0,0 hide"}});
        assert(hidden_maps(both, hid).size() == 2 && hidden_maps(both, hid, true).empty());
        // one with no whole hair under it (Hide=cover) goes only while the outfit's own hat is seen, whatever its row says
        std::vector<PartDef> worn = outfit_parts(parts_parse("[hat]\nHide=cover\nTexture=a\\old_BM\n"), parts_parse("[cap]\nHide=1\nMove=0,170,0\nTexture=a\\cap_BM\n"), "", {"a\\old_bm", "a\\cap_bm"});
        assert(names(hidden_maps(worn, part_states_from(worn, {}), true)) == "old_bm ");
        assert(hidden_maps(worn, part_states_from(worn, {{"cap", "off 0,0,0 hide"}}), true).empty() && part_states_from(worn, {{"cap", "off 0,0,0 hide"}})[0].hidden);
        assert(hidden_maps(worn, part_states_from(worn, {{"hat", "off 0,0,0"}}), true).empty());
        // two parts of one map on the head: each goes alone, where its label is on the mask; both, or with no mask to tell them apart, the whole map
        auto halves = std::make_shared<const LabelMask>(LabelMask{{1, 2}, 2, 1});
        MaskOf load = [&](const std::string &file) { return file == "m.z" ? halves : nullptr; };
        worn = outfit_parts(parts_parse("[hat]\nHide=cover\nTexture=a\\old_BM m.z 1\n[patch]\nHide=face\nTexture=a\\old_BM m.z 2\n"), parts_parse("[cap]\nHide=1\nMove=0,170,0\nTexture=a\\cap_BM\n"), "", {"a\\old_bm", "a\\cap_bm"});
        outfit::Hidden part = hidden_maps(worn, part_states_from(worn, {}), true, load);
        assert(names(part) == "old_bm* " && part["old_bm"].at(0.2, 0.5) && part["old_bm"].at(-0.8, 3.5) && !part["old_bm"].at(0.7, 0.5) && !part["old_bm"].key.empty());
        const std::string hat = hidden_key(part);
        part = hidden_maps(worn, part_states_from(worn, {{"patch", "off 0,0,0 hide"}}), true, load);
        assert(names(part) == "old_bm " && hidden_key(part) == ":old_bm" && hat != ":old_bm");
        part = hidden_maps(worn, part_states_from(worn, {{"hat", "off 0,0,0"}, {"patch", "off 0,0,0 hide"}}), true, load);
        assert(names(part) == "old_bm* " && !part["old_bm"].at(0.2, 0.5) && part["old_bm"].at(0.7, 0.5) && hidden_key(part) != hat);
        assert(names(hidden_maps(worn, part_states_from(worn, {}), true)) == "old_bm "); // the mask does not read
        std::vector<PartDef> bare = parts_parse("[hat]\nHide=cover\nTexture=a\\old_BM m.z 1\n[patch]\nHide=face\nTexture=a\\old_BM m.z 2\n"); // no outfit: the patch alone
        assert(names(hidden_maps(bare, part_states_from(bare, {{"patch", "off 0,0,0 hide"}}), true, load)) == "old_bm* ");
        // and moved ones: alone or beside hidden ones, each place a name of its own in the cache
        e[0].path = e[1].path = "data\\chara\\pl\\pl0100\\model\\pl0100";
        std::vector<PartDef> cap = parts_parse("[cap]\nHide=1\nMove=0,160,-1\nFit=Helena 0.5,0,0,104\nTexture=a\\Cap_BM\n");
        std::vector<PartState> as = part_states_from(cap, {});
        outfit::Places at = moved_maps(cap, as, "Helena.Usa");
        assert(at.size() == 1 && at.count("cap_bm") && at["cap_bm"].up == 0.5 && at["cap_bm"].pivot[1] == 160 && std::fabs(at["cap_bm"].size - 1.04) < 1e-6);
        assert(moved_maps(cap, as, "Sherry.Monitor").empty()); // nothing to do: the archive is served as it is
        hide_plan(e, {}, plan, set, at);
        assert(plan.size() == 1 && plan[0].any() && plan[0].remakes_model() && plan[0].hide.empty() && plan[0].hideMrl == 1);
        std::string there = plan[0].key;
        as[0].place.up = 1;
        hide_plan(e, {{"vest_bm", {}}}, plan, set, moved_maps(cap, as, "Helena.Usa"));
        assert(plan[0].key != there && plan[0].key.compare(0, 12, "hide:vest_bm") == 0 && plan[0].hide.size() == 1 && plan[0].move.size() == 1);
    }
    puts("test_parts: ok");
}

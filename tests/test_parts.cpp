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
    assert(costume_archives(6, 0x01).size() == 5); // Ada B: no row, no set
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
    assert(cache_stale_tmp("x.arc.tmp", 0, 1000, 600) && !cache_stale_tmp("x.arc", 0, 1000, 600));
    { // hidden parts: a model takes the MRL beside it, or a texture set's when that one is a stub
        std::vector<ArcEntry> e(2);
        e[0].path = e[1].path = "data\\chara\\pl\\pl0100\\model\\pl0100";
        e[0].type = kModelType, e[1].type = outfit::kMrlType, e[1].size = 28;
        auto set = std::make_shared<const std::vector<uint8_t>>(64, 1);
        std::map<size_t, TexturePaint> plan;
        hide_plan(e, {"vest_bm"}, plan, set);
        assert(plan.size() == 1 && plan[0].hideMrl == 1 && plan[0].mrl == set && plan[0].key == "hide:vest_bm");
        e[1].size = 4000, plan.clear();
        hide_plan(e, {"vest_bm"}, plan, set);
        assert(!plan[0].mrl);
        plan.clear();
        hide_plan(e, {}, plan, set);
        assert(plan.empty());
        e[0].path = e[1].path = "effect\\mod\\000c\\md000c_02"; // an effect model: never edited
        hide_plan(e, {"vest_bm"}, plan, set);
        assert(plan.empty());
    }
    puts("test_parts: ok");
}

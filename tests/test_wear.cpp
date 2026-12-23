// Host tests of src/wear.h: a damaged set worn clean, and a clean set worn damaged.
#include <cassert>
#include <cstdio>
#include "../src/wear.h"

using outfit::kMrlType;

static ArcEntry entry(const std::string &path, uint32_t type, size_t size) {
    ArcEntry e;
    e.path = path, e.type = type, e.size = size, e.packed = size;
    return e;
}

int main() {
    assert(wear::model_of("data\\chara\\pl\\pl0100\\model\\PL0100_2", 2) == "data\\chara\\pl\\pl0100\\model\\pl0100");
    assert(wear::model_of("data\\chara\\pl\\pl0100\\model\\pl0100_2", 1).empty() && wear::model_of("_1", 1).empty());
    int s = -1;
    assert(wear::parse_state("0", s) && s == 0 && wear::parse_state("3", s) && s == 3);
    assert(!wear::parse_state("", s) && !wear::parse_state("game", s) && !wear::parse_state("12", s));

    const std::string m = "data\\chara\\pl\\pl0100\\model\\";
    std::vector<ArcEntry> clean = {entry(m + "pl0100_0", kMrlType, 10), entry(m + "pl0103_0", kMrlType, 11), entry(m + "pl0100_00body_BM", kTexType, 12)};
    std::vector<ArcEntry> torn = {entry(m + "pl0100_2", kMrlType, 20), entry(m + "pl0103_2", kMrlType, 21), entry(m + "pl0113_2", kMrlType, 22),
                                  entry(m + "pl0100_00body_BM", kTexType, 12), entry(m + "pl0100_70body_d1_BM", kTexType, 23)};

    // set 2 worn clean: its materials from set 0 under their _2 names; the damaged-only head (pl0113) and the textures
    // keep set 2's; nothing added (set 0 has no texture set 2 lacks)
    std::vector<outfit::PlanEntry> p = wear::plan(torn, 2, 0, clean, 0, 1);
    assert(p.size() == torn.size());
    assert(p[0].source == 1 && p[0].index == 0 && p[0].entry.path == m + "pl0100_2" && p[0].entry.size == 10);
    assert(p[1].source == 1 && p[1].index == 1 && p[1].entry.path == m + "pl0103_2");
    assert(p[2].source == 0 && p[2].index == 2 && p[2].entry.path == m + "pl0113_2");
    for (size_t i = 3; i < p.size(); i++)
        assert(p[i].source == 0 && p[i].index == i);

    // set 0 worn as state 2: set 2's materials named _0, and the damaged map it names added; pl0113 is not in set 0
    p = wear::plan(clean, 0, 0, torn, 2, 1);
    assert(p.size() == 4);
    assert(p[0].source == 1 && p[0].index == 0 && p[0].entry.path == m + "pl0100_0" && p[0].entry.size == 20);
    assert(p[1].source == 1 && p[1].index == 1 && p[1].entry.path == m + "pl0103_0");
    assert(p[2].source == 0 && p[2].index == 2);
    assert(p[3].source == 1 && p[3].index == 4 && p[3].entry.path == m + "pl0100_70body_d1_BM");
    puts("test_wear: ok");
}

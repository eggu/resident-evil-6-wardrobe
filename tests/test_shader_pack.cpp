// Host checks of src/shader_pack.h.
#include "../src/shader_pack.h"
#include <cassert>
#include <cstdio>
#include <cstring>

int main() {
    auto none = [](const char *) { return false; };
    auto originals = [](const char *name) -> long long {
        for (const StagePackage &s : kStagePackages)
            if (!strcmp(s.name, name))
                return s.original;
        return -1;
    };
    // the game as shipped: every stage still has its own package
    assert((int)stages_without_full_shaders(none, originals).size() == kStagePackageCount);
    // everything in Wardrobe\_shaders
    assert(stages_without_full_shaders([](const char *) { return true; }, originals).empty());
    // installed over the game's files: other sizes
    assert(stages_without_full_shaders(none, [](const char *) -> long long { return 6000000; }).empty());
    // one stage left out
    auto allButOne = [](const char *name) { return strcmp(name, "S0400.arc") != 0; };
    auto left = stages_without_full_shaders(allButOne, originals);
    assert(left.size() == 1 && left[0] == "S0400.arc");
    // a missing game file does not count as the original
    assert(stages_without_full_shaders(none, [](const char *) -> long long { return -1; }).empty());
    assert(kStagePackageCount == 102);
    // the thin stages: their names are packages', and the game's own two files are joined as shipped only
    for (const char *name : kThinStages) {
        std::string file = name;
        file[0] = 's';
        const char *stage = thin_stage(file, originals);
        assert(stage && !strcmp(stage, name));
        assert(!thin_stage(file, [&](const char *n) { return !strcmp(n, kDonorStage) ? 6000000 : originals(n); }));
        assert(!thin_stage(file, [&](const char *n) { return !strcmp(n, name) ? 6000000 : originals(n); }));
        assert(!thin_stage(file, [](const char *) -> long long { return -1; }));
    }
    for (const char *file : {"s0101.arc", "s0006.arc", "s040.arc", "s0400.arc2", "xs0400.arc", ""})
        assert(!thin_stage(file, originals));
    puts("test_shader_pack: ok");
}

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
    puts("test_shader_pack: ok");
}

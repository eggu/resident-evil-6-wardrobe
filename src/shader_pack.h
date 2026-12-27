// Stage shader packages (nativePC\sa\DX9\S####.arc): the game's own ones hold only the shaders of each stage's
// costumes, so a costume from another stage draws black there. Story costumes need fuller packages for every stage,
// as in the Ultimate Shader Pack (Nexus RE6 mod 730): placed in Wardrobe\_shaders, or installed over the game's
// files (Fluffy Mod Manager). Pure rules; tests/test_shader_pack.cpp runs them on the host.
#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct StagePackage {
    const char *name;   // file name in nativePC\sa\DX9
    uint32_t original;  // its size as BH6 1.0.6 (Steam) ships it
};
// Generated from the game's files: the stage packages the Ultimate Shader Pack replaces.
static const StagePackage kStagePackages[] = {
    {"S0000.arc", 313695},
    {"S0001.arc", 116521},
    {"S0002.arc", 56344},
    {"S0003.arc", 52924},
    {"S0006.arc", 53849},
    {"S0008.arc", 57472},
    {"S0009.arc", 79553},
    {"S0020.arc", 60186},
    {"S0022.arc", 55962},
    {"S0101.arc", 1377919},
    {"S0102.arc", 809760},
    {"S0103.arc", 621632},
    {"S0104.arc", 5777880},
    {"S0105.arc", 2396356},
    {"S0200.arc", 2680234},
    {"S0201.arc", 1627323},
    {"S0202.arc", 3621075},
    {"S0203.arc", 1993957},
    {"S0204.arc", 2468450},
    {"S0206.arc", 1151345},
    {"S0207.arc", 2540520},
    {"S0209.arc", 1370448},
    {"S0210.arc", 1637040},
    {"S0250.arc", 2489049},
    {"S0272.arc", 690681},
    {"S0279.arc", 1526252},
    {"S0300.arc", 2942993},
    {"S0301.arc", 2444456},
    {"S0302.arc", 2963746},
    {"S0303.arc", 3526978},
    {"S0304.arc", 659716},
    {"S0305.arc", 1051357},
    {"S0306.arc", 414875},
    {"S0307.arc", 273481},
    {"S0400.arc", 1230295},
    {"S0401.arc", 1008625},
    {"S0402.arc", 1010397},
    {"S0500.arc", 2799181},
    {"S0501.arc", 2656975},
    {"S0502.arc", 1845162},
    {"S0503.arc", 2959333},
    {"S0504.arc", 2322542},
    {"S0506.arc", 3194710},
    {"S0507.arc", 4445753},
    {"S0508.arc", 3081781},
    {"S0509.arc", 703055},
    {"S0510.arc", 2227144},
    {"S0511.arc", 2366592},
    {"S0512.arc", 3272331},
    {"S0514.arc", 3082294},
    {"S0515.arc", 172668},
    {"S0516.arc", 196671},
    {"S0550.arc", 1709507},
    {"S0551.arc", 1192650},
    {"S0552.arc", 2657519},
    {"S0574.arc", 415534},
    {"S0578.arc", 1874551},
    {"S0579.arc", 591214},
    {"S0600.arc", 1136346},
    {"S0601.arc", 1251808},
    {"S0602.arc", 684571},
    {"S0700.arc", 1693951},
    {"S0701.arc", 3028412},
    {"S0702.arc", 3268893},
    {"S0703.arc", 324556},
    {"S0705.arc", 830292},
    {"S0706.arc", 2662052},
    {"S0751.arc", 607893},
    {"S0770.arc", 2791019},
    {"S0771.arc", 2522684},
    {"S0773.arc", 3850438},
    {"S0800.arc", 3173835},
    {"S0801.arc", 3984061},
    {"S0802.arc", 793151},
    {"S0804.arc", 611977},
    {"S0851.arc", 2872901},
    {"S0871.arc", 1379001},
    {"S0872.arc", 2567784},
    {"S0901.arc", 3439666},
    {"S0902.arc", 3172771},
    {"S0903.arc", 2979907},
    {"S0904.arc", 572927},
    {"S0905.arc", 962849},
    {"S0950.arc", 478715},
    {"S0972.arc", 1922949},
    {"S0973.arc", 893794},
    {"S1000.arc", 602122},
    {"S1001.arc", 728738},
    {"S1003.arc", 904793},
    {"S1010.arc", 184420},
    {"S1011.arc", 210977},
    {"S1100.arc", 1294613},
    {"S1101.arc", 566543},
    {"S1102.arc", 1013048},
    {"S1110.arc", 2141403},
    {"S1111.arc", 1384004},
    {"S1112.arc", 1383427},
    {"S1120.arc", 183739},
    {"S1130.arc", 430222},
    {"S1140.arc", 168392},
    {"S1151.arc", 1592628},
    {"S1152.arc", 1132870},
};
static const int kStagePackageCount = sizeof kStagePackages / sizeof kStagePackages[0];

// The stages whose package is still the game's own: not in Wardrobe\_shaders (inWardrobe) and the game's file has
// the original size (gameSize: -1 when missing). Empty: story costumes can be used.
template <typename InWardrobe, typename GameSize>
inline std::vector<std::string> stages_without_full_shaders(InWardrobe inWardrobe, GameSize gameSize) {
    std::vector<std::string> out;
    for (const StagePackage &s : kStagePackages)
        if (!inWardrobe(s.name) && gameSize(s.name) == (long long)s.original)
            out.push_back(s.name);
    return out;
}

// Stages whose own costumes have no cloth of a kind costume mods often have, so their package has no shader for it: cloth that swings below where a
// mask map holds it (the first seven: it was lit, but kept still), or cloth with a weave and a ball (the last seven: it lost them). Another small
// stage's package has both, and is joined to theirs (shader_merge.h, mods.cpp).
static const char *const kThinStages[] = {"S0001.arc", "S0003.arc", "S0008.arc", "S0400.arc", "S0401.arc", "S0973.arc", "S1111.arc", "S0209.arc", "S0306.arc", "S0600.arc"};
static const char kDonorStage[] = "S0006.arc";
// The thin stage whose package the game opens as `file` (lower case), with the game's own file and donor still as shipped; else null.
template <typename GameSize>
inline const char *thin_stage(const std::string &file, GameSize gameSize) {
    auto original = [&](const char *name) {
        for (const StagePackage &s : kStagePackages)
            if (!strcmp(s.name, name))
                return gameSize(name) == (long long)s.original;
        return false;
    };
    for (const char *name : kThinStages)
        if (file.size() == strlen(name) && file[0] == 's' && !file.compare(1, std::string::npos, name + 1))
            return original(name) && original(kDonorStage) ? name : nullptr;
    return nullptr;
}

// src/resolve.h on real executables: test_resolve [BH6.exe...] lays each file out as in memory and resolves it. In the
// 1.0.6 Steam build (PE timestamp 0x51960399) every address must be the one read from its disassembly, also when
// another mod's jump is over a hooked function's first bytes. Other builds are reported. Without files: nothing to do.
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include "../src/resolve.h"

static std::vector<uint8_t> map_file(const char *path) {
    std::ifstream f(path, std::ios::binary);
    std::vector<uint8_t> file((std::istreambuf_iterator<char>(f)), {});
    assert(file.size() > 0x400);
    using resolve_detail::u32;
    const uint8_t *pe = file.data() + u32(file.data() + 0x3c);
    std::vector<uint8_t> image(u32(pe + 24 + 56));
    memcpy(image.data(), file.data(), u32(pe + 24 + 60));
    for (int i = 0; i < (pe[6] | pe[7] << 8); i++) {
        const uint8_t *s = pe + 24 + (pe[20] | pe[21] << 8) + 40 * i;
        const uint32_t va = u32(s + 12), raw = u32(s + 16), at = u32(s + 20);
        if (raw && at + raw <= file.size() && va + raw <= image.size())
            memcpy(image.data() + va, file.data() + at, raw);
    }
    return image;
}
static int wrong_106(const Addresses &a) {
    const struct { const char *name; uint32_t got, want; } all[] = {
#define X(n, v) {#n, a.n, v}
        X(gameInfo, 0x17c549c), X(mode, 0x17c5454), X(stageCostumes, 0x567020), X(preloadClass, 0x58a350), X(createPlayer, 0x592be0),
        X(loadResource, 0xf28330), X(modelDti, 0x1864998), X(materialDti, 0x1867660), X(textureDti, 0x1866638), X(resourceManager, 0x18646a0),
        X(playerManager, 0x17c6468), X(costumeVariant, 0x54e840), X(setMaterial, 0xfe72b0), X(release, 0xf2e590), X(modelFlags, 0xfe1900),
        X(renderer, 0x18648bc), X(textureVtable, 0x16e5f34), X(textureObjectVtable, 0x16f03a8), X(modelVtable, 0x16dd790), X(indexObjectVtable, 0x16f211c),
        X(keyHash, 0x10f82a0), X(findShader, 0x10f8620), X(find64, 0x10f8710), X(bind, 0xf369eb), X(state, 0xf36a00), X(next, 0xf36a64),
        X(vertexBind, 0xf3651f), X(vertexNext, 0xf36536), X(size7, 0xf36d14), X(size3, 0xf36d64), X(sizeNext, 0xf36ded), X(figureTable, 0x172f0b8),
        X(switchCall, 0x9fbb63), X(switchFigure, 0x9f6f50), X(letObjectsGo, 0x9f3de0), X(releaseGroup, 0x588280), X(loader, 0x17c6218),
        X(notices, 0x186465c), X(figureLeft, 0x537ba0), X(loadCall, 0x9fb9ce), X(loadFigure, 0x58ce30), X(requestArchive, 0x589380),
        X(forgetResource, 0xf25e60), X(chainDti, 0x1867ccc), X(chainCollisionDti, 0x186796c),
        X(chainPair, 0x12053c0), X(chainWaits, 0x1201cf0),
        X(attachChain, 0x5e0910), X(bodyPose, 0x5c0af0), X(placeJoints, 0xfdcb80), X(bodySetModel, 0x5c0990), X(bodyKill, 0x5c0960), X(wetJoints, 0x5eadc0), X(afterMove, 0xfe8b10),
#undef X
    };
    int wrong = 0;
    for (const auto &e : all)
        if (e.got != e.want)
            printf("  WRONG %s %x, expected %x\n", e.name, e.got, e.want), wrong++;
    return wrong;
}
int main(int argc, char **argv) {
    const uint32_t base = 0x400000;
    int wrong = 0;
    for (int i = 1; i < argc; i++) {
        std::vector<uint8_t> image = map_file(argv[i]);
        Addresses a = resolve_game(image.data(), base);
        std::string lost;
        for (const std::string &m : a.missing)
            lost += (m.empty() || lost.empty() ? "" : "; ") + m;
        printf("  build %08x: %s\n", a.timestamp, lost.empty() ? "all found" : lost.c_str());
        if (a.timestamp != 0x51960399)
            continue;
        wrong += !lost.empty() + wrong_106(a);
        for (uint32_t f : {a.createPlayer, a.stageCostumes, a.release}) // hooked by another mod before Wardrobe starts
            memcpy(&image[f - base], "\xe9\x11\x22\x33\x44", 5);
        wrong += wrong_106(resolve_game(image.data(), base));
        const std::string chain("\0rCnsTinyChain", 14); // without this class only the chains are left out
        const auto named = std::search(image.begin(), image.end(), chain.begin(), chain.end());
        if (named != image.end())
            named[1] = 'x';
        const Addresses b = resolve_game(image.data(), base);
        wrong += b.ok(Group::Chains) || b.chainDti || !b.ok(Group::Reload) || !b.ok(Group::Core);
        image[a.modelFlags - base + 7] ^= 1; // other code there: not found, not misread
        wrong += resolve_game(image.data(), base).ok(Group::Core);
    }
    puts(wrong ? "resolve FAILED" : "test_resolve: ok");
    return wrong != 0;
}

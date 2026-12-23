// Exercise the ASI garment reader against a body ARC without modifying the game.
#include "../src/outfit.h"
#include "../src/garment.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
static garment::Bytes read_bytes(const char *name) {
    std::ifstream f(name, std::ios::binary);
    assert(f);
    return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}
int main(int argc, char **argv) {
    if (argc != 3)
        return 2;
    auto arc = read_bytes(argv[1]), patch = read_bytes(argv[2]);
    auto table = arc_entries(arc.data(), arc.size());
    auto path = outfit::body_path(table);
    for (auto &entry : table) {
        if (entry.type != kModelType || entry.path != path)
            continue;
        garment::Bytes body;
        assert(zlib_inflate(arc.data()+entry.offset, entry.packed, entry.size, body));
        outfit::Model before, after;
        assert(before.parse(body));
        auto bad = patch;
        bad.back() ^= 1;
        assert(!garment::apply(body, bad) && body == before.d);
        assert(garment::apply(body, patch) && after.parse(body));
        assert(!garment::apply(body, patch) && body == after.d);
        assert(after.meshes == before.meshes + 1 && after.nidx > before.nidx);
        assert(after.materials == before.materials && after.boneIds == before.boneIds);
        printf("%s: meshes %u -> %u, vertices +%u, triangles +%u\n", path.c_str(), before.meshes,
               after.meshes, after.nverts-before.nverts, after.ntris-before.ntris);
        return 0;
    }
    return 1;
}

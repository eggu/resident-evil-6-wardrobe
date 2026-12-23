// Host tests of src/figures.h: the table rows, the SDL's references, the paths by role and the in-place rewrite.
#include <cassert>
#include <cstdio>
#include "../src/figures.h"

using namespace figures;

static void put_ref(std::vector<uint8_t> &sdl, uint32_t type, const std::string &path) {
    const uint8_t *t = (const uint8_t *)&type;
    sdl.insert(sdl.end(), t, t + 4);
    sdl.insert(sdl.end(), path.begin(), path.end());
    sdl.push_back(0);
}
static std::string key(uint32_t type, const std::string &path) { return std::to_string(type) + "|" + lower(path); }

int main() {
    const uint16_t table[] = {0, 1, 0, 0, 12, 1, 2, 0, 12, 11, 2, 0, kTableEnd, 0, 0, 0};
    std::vector<Row> rows = rows_of(table, 8);
    assert(rows.size() == 3 && rows[1].figure == 12 && rows[1].a == 2 && rows[2].kind == 11);

    const std::string m = "data\\chara\\pl\\pl0500\\model\\";
    std::vector<uint8_t> sdl = {'S', 'D', 'L', 0};
    put_ref(sdl, kModelType, m + "pl0570");                       // body (EX2)
    put_ref(sdl, 0x76820d81, "data\\fig\\fig68\\list\\pl0590_00"); // a motion list: not a model
    put_ref(sdl, kModelType, m + "pl0591");                        // EX1's hand, carried by the figure archive
    put_ref(sdl, kModelType, m + "pl0573");                        // head
    put_ref(sdl, kMrlType, m + "pl0570_0");                        // a texture set's material
    std::vector<Ref> refs = refs_of(sdl, "data\\chara\\pl\\pl0500\\");
    assert(refs.size() == 4 && refs[0].path == m + "pl0570" && refs[3].type == kMrlType);

    std::string from[kRoles] = {m + "pl0570", m + "pl0573", "", m + "pl0571", m + "pl0572"};
    std::string to[kRoles] = {m + "pl0500", m + "pl0503", "", m + "pl0501", m + "pl0502"};
    std::set<std::string> have = {key(kModelType, m + "pl0500"), key(kModelType, m + "pl0503"), key(kModelType, m + "pl0591"), key(kMrlType, m + "pl0500_0")};
    std::map<std::string, std::string> paths;
    std::string why;
    assert(plan_paths(refs, from, to, have, paths, why));
    assert(paths.size() == 3 && paths[m + "pl0570"] == m + "pl0500" && paths[m + "pl0570_0"] == m + "pl0500_0" && !paths.count(m + "pl0591"));
    assert(rewrite(sdl, refs, paths));
    assert(refs_of(sdl, "data\\chara\\pl\\pl0500\\")[0].path == m + "pl0500" && refs_of(sdl, "data\\chara\\pl\\pl0500\\")[3].path == m + "pl0500_0");

    // a costume without that state's material, or without a carried model, cannot be worn
    have.erase(key(kMrlType, m + "pl0500_0"));
    assert(!plan_paths(refs_of(sdl, "data\\chara\\pl\\pl0500\\"), to, to, have, paths, why) && why.find("material") != std::string::npos);
    puts("test_figures: ok");
}

// Host check of src/figures.h on the game's files, as the ASI composes a figure:
//   figures_host <game folder> [figure costume out.arc]
// Without more arguments: every figure row of a player costume worn as each costume of that character, OK or why
// not. With them: writes figNN.arc for that figure worn as that costume (costume byte in hex) to out.arc.
#include <cstdio>
#include <dirent.h>
#include <memory>
#include "../src/figures.h"
#include "../src/outfit.h"
#include "../src/parts.h"

static bool slurp(const std::string &path, std::vector<uint8_t> &out) {
    FILE *f = fopen(path.c_str(), "rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    out.resize((size_t)ftell(f));
    fseek(f, 0, SEEK_SET);
    bool okay = fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return okay;
}
static std::string dx9;
static std::map<std::string, std::string> real; // lower-case file name -> name on disk
struct Arc {
    std::vector<uint8_t> data;
    std::vector<ArcEntry> entries;
};
static std::map<std::string, std::shared_ptr<Arc>> arcs;
static std::shared_ptr<Arc> arc(const std::string &lowName) {
    auto hit = arcs.find(lowName);
    if (hit != arcs.end())
        return hit->second;
    std::shared_ptr<Arc> a;
    auto r = real.find(lowName);
    if (r != real.end()) {
        a = std::make_shared<Arc>();
        if (!slurp(dx9 + r->second, a->data))
            a.reset();
        else
            a->entries = arc_entries(a->data.data(), a->data.size());
    }
    return arcs[lowName] = a;
}
static const char *const kParts[figures::kRoles] = {"", "head", "achead", "handleft", "handright"};
static std::string archive_name(int c, uint8_t costume, int role) {
    const CostumeInfo *info = find_costume(c, costume);
    char cc[4];
    snprintf(cc, sizeof cc, "%02d", c);
    return info ? lower("upl" + std::string(cc) + kParts[role] + kCharacterInfo[c].name + info->suffix + ".arc") : "";
}
static void roles(int c, uint8_t costume, std::string (&out)[figures::kRoles]) {
    for (int k = 0; k < figures::kRoles; k++) {
        out[k].clear();
        if (auto a = arc(archive_name(c, costume, k)))
            out[k] = outfit::body_path(a->entries);
    }
}
static std::set<std::string> have_of(int c, uint8_t costume, const Arc &fig) {
    std::set<std::string> out;
    auto add = [&](const std::vector<ArcEntry> &v) {
        for (const ArcEntry &e : v)
            if (e.type == kModelType || (e.type == figures::kMrlType && e.size > 28))
                out.insert(std::to_string(e.type) + "|" + lower(e.path));
    };
    for (const CostumeArchive &a : costume_archives(c, costume))
        if (auto x = arc(a.file))
            add(x->entries);
    add(fig.entries);
    return out;
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 5)
        return fprintf(stderr, "figures_host <game folder> [figure costume out.arc]\n"), 2;
    std::string game = std::string(argv[1]) + "/";
    dx9 = game + "nativePC/arc/DX9/";
    if (DIR *d = opendir(dx9.c_str())) {
        while (dirent *e = readdir(d))
            real[lower(e->d_name)] = e->d_name;
        closedir(d);
    }
    std::vector<uint8_t> exe;
    if (!slurp(game + "BH6.exe", exe))
        return fprintf(stderr, "no BH6.exe\n"), 1;
    // .data: file offset of 0x172f0b8 by the section table
    uint32_t pe, off = 0;
    memcpy(&pe, exe.data() + 0x3c, 4);
    uint16_t sections, optional;
    memcpy(&sections, exe.data() + pe + 6, 2), memcpy(&optional, exe.data() + pe + 20, 2);
    for (int i = 0; i < sections; i++) {
        uint32_t va, raw, rp;
        size_t o = pe + 24 + optional + i * 40;
        memcpy(&va, exe.data() + o + 12, 4), memcpy(&raw, exe.data() + o + 16, 4), memcpy(&rp, exe.data() + o + 20, 4);
        if (0x172f0b8 - 0x400000 >= va && 0x172f0b8 - 0x400000 < va + raw)
            off = rp + (0x172f0b8 - 0x400000 - va);
    }
    std::vector<figures::Row> rows = figures::rows_of((const uint16_t *)(exe.data() + off), 512);
    int ok = 0, bad = 0;
    for (const figures::Row &r : rows) {
        if (r.kind != figures::kPlayer || r.a >= kCharacters)
            continue;
        char name[16];
        snprintf(name, sizeof name, "fig%02u.arc", r.figure);
        auto fig = arc(name);
        if (!fig)
            continue;
        std::vector<uint8_t> sdl;
        for (const ArcEntry &e : fig->entries)
            if (e.type == figures::kSdlType)
                zlib_inflate(fig->data.data() + e.offset, e.packed, e.size, sdl);
        char prefix[32];
        snprintf(prefix, sizeof prefix, "data\\chara\\pl\\pl%02u00\\", r.a);
        std::vector<figures::Ref> refs = figures::refs_of(sdl, prefix);
        std::string from[figures::kRoles], to[figures::kRoles];
        roles(r.a, (uint8_t)r.b, from);
        for (int i = 0; i < kCharacterInfo[r.a].costumeCount; i++) {
            uint8_t j = kCharacterInfo[r.a].costumes[i].id;
            if (j == r.b)
                continue;
            roles(r.a, j, to);
            std::map<std::string, std::string> paths;
            std::string why;
            bool fine = figures::plan_paths(refs, from, to, have_of(r.a, j, *fig), paths, why);
            if (argc == 5) {
                if (r.figure != (unsigned)atoi(argv[2]) || j != strtoul(argv[3], nullptr, 16))
                    continue;
                if (!fine || !figures::rewrite(sdl, refs, paths))
                    return fprintf(stderr, "%s\n", why.c_str()), 1;
                FILE *out = fopen(argv[4], "wb");
                std::vector<outfit::PlanEntry> plan;
                for (size_t k = 0; k < fig->entries.size(); k++)
                    plan.push_back(fig->entries[k].type == figures::kSdlType ? outfit::PlanEntry{-1, 0, fig->entries[k], sdl}
                                                                             : outfit::PlanEntry{0, k, fig->entries[k], {}});
                outfit::Sources src;
                src.tables = {&fig->entries};
                bool w = out && outfit::write_plan(
                                    plan, src, [&](int, size_t at, size_t n, std::vector<uint8_t> &b) { return b.assign(fig->data.begin() + (long)at, fig->data.begin() + (long)(at + n)), true; },
                                    [&](const uint8_t *p, size_t n) { return fwrite(p, 1, n, out) == n; });
                if (out)
                    fclose(out);
                for (const auto &kv : paths)
                    printf("%s -> %s\n", kv.first.c_str(), kv.second.c_str());
                return w ? 0 : 1;
            }
            printf("fig%02u %-7s %-8s -> %-8s %s %s\n", r.figure, kCharacterInfo[r.a].key, costume_label(r.a, (uint8_t)r.b).c_str(),
                   costume_label(r.a, j).c_str(), fine ? "OK " : "NO ", fine ? std::to_string(paths.size()).c_str() : why.c_str());
            (fine ? ok : bad)++;
        }
    }
    printf("ok %d, not %d\n", ok, bad);
}

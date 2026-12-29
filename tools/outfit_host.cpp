// Host tool around src/outfit.h, the code the ASI runs:
//   outfit_host <DX9 folder> <receiver archive> <donor archive> <cut|-|=> <out folder> [bust,waist,hips]
// A donor given with a folder (a mod's DX9 folder/uPl05SherryEurope.arc) is read from there with its hands and texture
// sets, falling back to the game's (an outfit from a costume mod, as outfit.cpp).
// A man's clothes are made on Jake's body: give them as his archive.
// composes the receiver's body archive (and its texture sets) with the donor's body, as the ASI does; the archives
// keep their names in <out folder>. The body is fitted to the wearer (NOFIT=1: not), her skin's tone on it, and her own
// chest with SKINS=<folder of .skin files>; NOSETS=1: the texture sets are not written. tools/re6_outfit_swap.py builds the same archives (compare them unpacked).
#include <cstdio>
#include <future>
#include <memory>
#include "../src/figure.h"
#include "../src/fit.h"
#include "../src/passenger.h"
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

int main(int argc, char **argv) {
    figure::Figure shape;
    if ((argc != 6 && argc != 7) || (argc == 7 && !figure::parse(argv[6], shape)))
        return fprintf(stderr, "outfit_host <DX9 folder> <receiver.arc> <donor.arc> <cut|-|=> <out folder> [bust,waist,hips]\n"), 2;
    std::string dir = std::string(argv[1]) + "/", recvName = argv[2];
    std::vector<std::vector<uint8_t>> files;
    std::vector<std::unique_ptr<std::vector<ArcEntry>>> tables;
    std::string donorArg = argv[3], donorDir;
    size_t slash = donorArg.find_last_of('/');
    if (slash != std::string::npos)
        donorDir = donorArg.substr(0, slash + 1), donorArg = donorArg.substr(slash + 1);
    auto load = [&](const std::string &name, bool donor = false) -> int {
        std::vector<uint8_t> data;
        if (!(donor && !donorDir.empty() && slurp(donorDir + name, data)) && !slurp(dir + name, data))
            return -1;
        files.push_back(std::move(data));
        tables.push_back(std::make_unique<std::vector<ArcEntry>>(arc_entries(files.back().data(), files.back().size())));
        return (int)files.size() - 1;
    };
    outfit::Sources src;
    if (load(recvName) != 0 || load(donorArg, true) != 1 || load(recvName.substr(0, 5) + "Head" + recvName.substr(5)) != 2)
        return fprintf(stderr, "cannot read the archives\n"), 1;
    auto sets = [&](int body, bool receiver) { // file names on a case-sensitive host: uPlTexNNNN_n.arc
        for (std::string name : outfit::set_archive_names(*tables[(size_t)body])) {
            name = "uPlTex" + name.substr(6);
            int t = load(name, !receiver);
            if (t < 0)
                continue;
            if (!outfit::holds_variant(*tables[(size_t)t], outfit::body_path(*tables[(size_t)body])))
                continue;
            if (receiver)
                src.receiverSets.emplace_back(name, t);
            else
                src.donorSets.push_back(t);
        }
    };
    sets(0, true);
    sets(1, false);
    for (std::string name : outfit::head_set_names(*tables[2])) {
        int t = load("uPlTex" + name.substr(6));
        if (t >= 0)
            src.headSets.push_back(t);
    }
    double chest = 0; // the pair's (kOutfitPairs), as outfit.cpp
    for (const OutfitPair &p : kOutfitPairs)
        if (donorDir.empty() && body_archive(p.character, p.costume) == lower(recvName) && body_archive(p.donorCharacter, p.donorCostume) == lower(donorArg))
            chest = p.chest;
    if (chest > 0) {
        src.donorHead = load(donorArg.substr(0, 5) + "Head" + donorArg.substr(5));
        if (src.donorHead < 0)
            return fprintf(stderr, "cannot read the donor's head\n"), 1;
        for (std::string name : outfit::head_set_names(*tables[(size_t)src.donorHead])) {
            int t = load("uPlTex" + name.substr(6));
            if (t >= 0)
                src.donorHeadSets.push_back(t);
        }
    }
    std::string acName = recvName.substr(0, 5) + "AcHead" + recvName.substr(5);
    src.acHead = load(acName);
    std::vector<std::pair<std::string, outfit::Sources>> handPairs; // with ALIAS: composed too
    for (const char *side : {"HandLeft", "HandRight"}) { // the hands' states in the receiver's sets (as outfit.cpp)
        int r = load(recvName.substr(0, 5) + side + recvName.substr(5)), d = r < 0 ? -1 : load(donorArg.substr(0, 5) + side + donorArg.substr(5), true);
        if (d < 0)
            continue;
        std::string dpath = outfit::body_path(*tables[(size_t)d]);
        for (size_t i = 0; i < tables[(size_t)d]->size(); i++)
            if ((*tables[(size_t)d])[i].type == outfit::kMrlType && (*tables[(size_t)d])[i].path == dpath && (*tables[(size_t)d])[i].size > 28) {
                src.hands.push_back({outfit::body_path(*tables[(size_t)r]), {d, i}});
                outfit::Sources pair; // the donor's body and sets for textures the hand names
                pair.receiver = r, pair.donor = d, pair.donorSets = src.donorSets;
                pair.donorSets.insert(pair.donorSets.begin(), src.donor);
                handPairs.emplace_back(recvName.substr(0, 5) + side + recvName.substr(5), pair);
            }
    }
    const ArchiveName wearer = parse_archive(recvName);
    for (const std::string &name : src.hands.empty() ? std::vector<std::string>() : borrowed_hand_sets(wearer.character, wearer.costume))
        if (int t = load("uPlTex" + name.substr(6)); t >= 0)
            src.receiverSets.emplace_back("uPlTex" + name.substr(6), t);
    for (auto &t : tables)
        src.tables.push_back(t.get());
    outfit::Unpack unpack = [&](int source, size_t index, std::vector<uint8_t> &out) {
        const ArcEntry &e = (*tables[(size_t)source])[index];
        return zlib_inflate(files[(size_t)source].data() + e.offset, e.packed, e.size, out);
    };
    src.fromMod = getenv("MOD"); // the donor is a costume mod of another character's (outfit.cpp compose_cached)
    std::vector<uint8_t> info; // the mod's own word on the wearer's hair (mods.cpp)
    if (!donorDir.empty() && slurp(donorDir + "modinfo.ini", info))
        src.tuckHair = lower(modinfo_value(std::string(info.begin(), info.end()), "tuckhair")) == "yes";
    outfit::Plan plan;
    std::string why;
    const int to = atoi(recvName.substr(3, 2).c_str()), from = getenv("NOFIT") || argv[4][0] == '=' ? to : fit::made_on(atoi(donorArg.substr(3, 2).c_str()), donorArg.find("AdaA.") == std::string::npos);
    fit::Fits fits;
    fits.first = from, fits.second = to;
    if (from != to && fit::neck_tone(src, unpack, fits.neck))
        printf("neck: tone %.3f %.3f %.3f\n", fits.neck[0], fits.neck[1], fits.neck[2]);
    std::vector<uint8_t> skin;
    if (from != to && getenv("SKINS"))
        slurp(std::string(getenv("SKINS")) + "/" + (to == 1 ? "Helena" : to == 5 ? "Sherry" : "Ada") + ".skin", skin);
    if (argv[4][0] == '=') { // the donor archive's own body with the figure (outfit.cpp shape_cached)
        src.receiver = src.donor;
        if (!figure::plan_shaped(plan, src, unpack, shape, why))
            return fprintf(stderr, "figure: %s\n", why.c_str()), 1;
    } else if (!outfit::plan_swap(src, unpack, plan, why))
        return fprintf(stderr, "swap: %s\n", why.c_str()), 1;
    if (argv[4][0] != '=' && (argv[4][0] != '-' || chest > 0)) {
        size_t triangles = 0;
        double pushed = 0;
        if (!outfit::plan_graft(plan, src, unpack, atof(argv[4]), why, &triangles, &pushed, argv[4][0] == '-' ? chest : 0))
            return fprintf(stderr, "graft: %s\n", why.c_str()), 1;
        printf("neck: %zu triangles, collar pushed out up to %.2f\n", triangles, pushed);
    }
    if (argv[4][0] != '=') { // the pair's own steps
        if (!outfit::plan_align_bones(plan, src, unpack, why))
            return fprintf(stderr, "bones: %s\n", why.c_str()), 1;
        if (from != to && !figure::plan_points(plan, src, unpack, [&](const outfit::Vec3 &p) { return fit::fitted(p, from, to); }, why))
            printf("not fitted: %s\n", why.c_str());
        if (!shape.plain() && !figure::plan_figure(plan, src, unpack, shape, why))
            return fprintf(stderr, "figure: %s\n", why.c_str()), 1;
        int tucked = 0;
        if (!outfit::plan_tuck_head(plan, src, unpack, recvName.substr(0, 5) + "Head" + recvName.substr(5), why, &tucked,
                                    src.acHead >= 0 ? acName : "", argv[4][0] == '-' ? -1 : atof(argv[4]), true, fit::neck_of(from, to)))
            return fprintf(stderr, "head: %s\n", why.c_str()), 1;
        printf("head: %d vertices tucked\n", tucked);
        if (passenger::carried_in(outfit::body_path(*tables[0])) && !passenger::plan_carry(plan, src, unpack, why))
            return fprintf(stderr, "%s\n", why.c_str()), 1;
        std::string headName = recvName.substr(0, 5) + "Head" + recvName.substr(5);
        if (getenv("ALIAS") && !outfit::plan_alias_textures(plan, src, unpack, getenv("ALIAS"), {headName, src.acHead >= 0 ? acName : ""}, why))
            return fprintf(stderr, "alias: %s\n", why.c_str()), 1;
        if (!outfit::plan_complete_sets(plan, src, unpack, why))
            return fprintf(stderr, "sets: %s\n", why.c_str()), 1;
    }
    auto write = [&](const std::string &name, std::vector<outfit::PlanEntry> &entries) {
        if (from != to && !fit::tone_entries(entries, fits, unpack, skin))
            return false;
        FILE *out = fopen((std::string(argv[5]) + "/" + name).c_str(), "wb");
        if (!out)
            return false;
        bool okay = outfit::write_plan(
            entries, src,
            [&](int source, size_t at, size_t n, std::vector<uint8_t> &b) {
                return b.assign(files[(size_t)source].begin() + (long)at, files[(size_t)source].begin() + (long)(at + n)), true;
            },
            [&](const uint8_t *p, size_t n) { return fwrite(p, 1, n, out) == n; });
        fclose(out);
        printf("%s: %zu entries\n", name.c_str(), entries.size());
        return okay;
    };
    std::vector<outfit::Plan> hands(handPairs.size()); // before `written`, which waits for its threads as it goes: they read these
    std::vector<std::future<bool>> written;            // side by side: each archive reads what is loaded and writes its own file
    auto start = [&](const std::string &name, std::vector<outfit::PlanEntry> &entries) { written.push_back(std::async(std::launch::async, [&, name] { return write(name, entries); })); };
    for (auto &archive : plan)
        if (!(getenv("NOSETS") && archive.first.compare(0, 6, "uPlTex") == 0))
            start(archive.first.empty() ? recvName : archive.first, archive.second);
    for (size_t i = 0; i < handPairs.size() && getenv("ALIAS") && argv[4][0] != '='; i++) {
        auto &h = handPairs[i];
        h.second.tables = src.tables;
        if (!outfit::plan_swap(h.second, unpack, hands[i], why) || !outfit::plan_alias_textures(hands[i], h.second, unpack, getenv("ALIAS"), {}, why))
            return fprintf(stderr, "%s: %s\n", h.first.c_str(), why.c_str()), 1;
        start(h.first, hands[i][""]);
    }
    bool okay = true;
    for (auto &w : written)
        okay = w.get() && okay;
    return okay ? 0 : 1;
}

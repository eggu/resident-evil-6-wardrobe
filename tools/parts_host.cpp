// Host tool around src/parts.h, the code the ASI runs:
//   parts_host compose <in.arc> <out.arc> <parts folder> "<part>=on r,g,b" ... ["stockings=<look>" "lib=<folder>"]  paint an archive as the ASI does
//   parts_host list <file.arc> ...                           the parts each archive holds
//   parts_host costumes <DX9 folder> [character ...]           the parts the panel lists per costume
//   parts_host archives                                       every costume's archives (for tools/re6_parts.py)
//   parts_host check <file.arc> ...                          every part _BM parses as a DXT1/DXT5 TEX 0x9a with whole levels
//   parts_host wet                                           what water makes of materials, one per line of the input
//   parts_host shine <character>                             what they are like in the chapters where the game has the character's skin shine
//   parts_host stocking "<look>"                             the look as the panel writes it down; fails when it does not read
//   parts_host library <folder>                              what the panel's stocking section offers, as JSON (Wardrobe/_stockings_lib)
#include <cstdio>
#include <dirent.h>
#include <set>
#include <algorithm>
#include <array>
#include <iostream>
#include <sstream>
#include "../src/part_data.h"
#include "../src/parts.h"
#include "../src/tints.h"
#include "../src/ui_text.h"
#include "../src/figure.h"
#include "../src/wet.h"

static bool slurp(const char *name, std::vector<uint8_t> &out) {
    std::string path = name; // the data files name each other as Windows does
    std::replace(path.begin(), path.end(), '\\', '/');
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
static bool unpack(const std::vector<uint8_t> &arc, const ArcEntry &e, std::vector<uint8_t> &out) {
    return zlib_inflate(arc.data() + e.offset, e.packed, e.size, out);
}

// compose <in.arc> <out.arc> <parts folder> "<part>=on r,g,b [opacity%]" ... ["tint:<texture path>=<controls>"]: the
// archive with the parts.ini's parts in those states (others off) and those tints, as the ASI composes it.
// "stockings=<look>" ([Stockings] row, or "debug") lays the folder's stockings.ini stockings over the legs, with the
// stocking library at "lib=<folder>" (Wardrobe/_stockings_lib).
static int compose(int argc, char **argv) {
    std::vector<uint8_t> arc, ini;
    if (argc < 5 || !slurp(argv[2], arc) || !slurp((std::string(argv[4]) + "/parts.ini").c_str(), ini))
        return fprintf(stderr, "cannot read the archive or %s/parts.ini\n", argc > 4 ? argv[4] : "?"), 1;
    std::vector<PartDef> defs = parts_shown(parts_parse(std::string(ini.begin(), ini.end())));
    std::map<std::string, std::array<float, 3>> tints;
    std::vector<std::pair<std::string, std::string>> rows; // as the INI's [Parts ...] rows: the ASI's rule reads them
    StockingData legs;
    StockingLook stocking;
    std::string lib;
    std::shared_ptr<const std::vector<uint8_t>> setMrl;
    for (int i = 5; i < argc; i++) {
        std::string a = argv[i];
        if (a.compare(0, 4, "mrl=") == 0) { // a texture set whose "<model>_<n>" MRL stands in for a stub one
            std::vector<uint8_t> set;
            if (!slurp(a.substr(4).c_str(), set))
                return fprintf(stderr, "cannot read %s\n", a.c_str() + 4), 1;
            for (const ArcEntry &e : arc_entries(set.data(), set.size(), set.size())) {
                std::vector<uint8_t> m;
                if (e.type == outfit::kMrlType && e.size > 0x20 && !setMrl && unpack(set, e, m))
                    setMrl = std::make_shared<const std::vector<uint8_t>>(std::move(m));
            }
            continue;
        }
        if (a.compare(0, 4, "lib=") == 0) {
            lib = a.substr(4);
            continue;
        }
        if (a.compare(0, 10, "stockings=") == 0) {
            std::vector<uint8_t> data;
            if (!slurp((std::string(argv[4]) + "/stockings.ini").c_str(), data) || !stocking_data_parse(std::string(data.begin(), data.end()), legs))
                return fprintf(stderr, "cannot read %s/stockings.ini\n", argv[4]), 1;
            if (a.substr(10) == "debug")
                stocking.debug = true;
            else if (!stocking_parse(a.substr(10), stocking))
                return fprintf(stderr, "bad stockings %s\n", argv[i]), 1;
            continue;
        }
        size_t eq = a.rfind('=');
        float color[3], brightness, rgb[3];
        bool on;
        if (a.compare(0, 5, "tint:") == 0 && eq != std::string::npos && tint_controls_parse(a.substr(eq + 1), color, brightness, rgb)) {
            tints[lower(a.substr(5, eq - 5))] = {rgb[0], rgb[1], rgb[2]};
            continue;
        }
        eq = a.find('=');
        if (eq == std::string::npos || !part_state_parse(a.substr(eq + 1).c_str(), on, rgb))
            return fprintf(stderr, "bad part state %s\n", argv[i]), 1;
        rows.emplace_back(a.substr(0, eq), a.substr(eq + 1));
    }
    std::vector<PartState> states = part_states_from(defs, rows);
    std::shared_ptr<StockingJob> job;
    if (!legs.textures.empty()) {
        stocking_lib::Ini patterns, cuts;
        std::vector<uint8_t> text;
        if (slurp((lib + "/patterns.ini").c_str(), text))
            patterns.parse(std::string(text.begin(), text.end()));
        if (slurp((lib + "/cuts.ini").c_str(), text))
            cuts.parse(std::string(text.begin(), text.end()));
        LibReader read = [&](const std::string &path, std::vector<uint8_t> &out) { return slurp((lib + "/" + path).c_str(), out); };
        std::string why;
        job = std::make_shared<StockingJob>();
        if (!stocking_job(stocking, legs, patterns, cuts, read, *job, why))
            return fprintf(stderr, "stockings: %s not in the library at %s\n", why.c_str(), lib.c_str()), 1;
        figure::Figure shape; // FIGURE=<bust,waist,hips,thighs,calves>: the body shape the stockings stretch over
        if (const char *f = getenv("FIGURE"); f && figure::parse(f, shape))
            for (int i = 0; i < kLegRings; i++)
                job->rings[(size_t)i] *= (float)figure::leg_growth(shape, kRingY[i], kRingR[i]);
    }
    std::map<std::string, std::shared_ptr<const LabelMask>> masks;
    MaskOf mask_of = [&](const std::string &file) {
        if (!masks.count(file)) {
            std::vector<uint8_t> data;
            LabelMask m;
            bool okay = slurp((std::string(argv[4]) + "/" + file).c_str(), data) && mask_read(data.data(), data.size(), m);
            masks[file] = okay ? std::make_shared<const LabelMask>(m) : nullptr;
        }
        return masks[file];
    };
    std::vector<ArcEntry> entries = arc_entries(arc.data(), arc.size());
    std::map<size_t, TexturePaint> plan;
    for (size_t i = 0; i < entries.size(); i++) {
        if (entries[i].type != kTexType)
            continue;
        TexturePaint p;
        auto t = tints.find(lower(entries[i].path));
        if (t != tints.end())
            p.tinted = true, memcpy(p.tint, t->second.data(), sizeof p.tint);
        for (const PartUse &u : texture_uses(defs, states, entries[i].path, true)) {
            PaintLayer l;
            if (!u.mask.empty() && !(l.mask = mask_of(u.mask)))
                return fprintf(stderr, "cannot read mask %s\n", u.mask.c_str()), 1;
            l.label = u.label, l.opacity = u.opacity, l.base = u.base;
            for (int k = 0; k < 3; k++)
                l.rgb[k] = (uint8_t)(u.rgb[k] * 255 + 0.5f);
            p.layers.push_back(l);
        }
        for (size_t k = 0; k < legs.textures.size(); k++) {
            const PartTexture &t = legs.textures[k];
            StockingMap map;
            if (!stocking_map_of(legs, k, entries[i].path, stocking.debug, map) || !(stocking.on || stocking.debug))
                continue;
            p.map = map;
            std::string at = std::string(argv[4]) + "/" + t.mask;
            std::string mid = legs.crotches[k].empty() ? std::string() : std::string(argv[4]) + "/" + legs.crotches[k];
            p.legs = [at, mid](LegCoords &c, LegCoords &crotch) {
                std::vector<uint8_t> data, more;
                return slurp(at.c_str(), data) && leg_coords_read(data, c) && (mid.empty() || (slurp(mid.c_str(), more) && leg_coords_read(more, crotch)));
            };
            p.stocking = job;
        }
        StockingMap map;
        if (const StockingData::BodyMap *b = covers_body(stocking) ? body_map_of(legs, entries[i].path, stocking.debug, map) : nullptr) {
            stocking_lib::Ini patterns, cuts;
            std::vector<uint8_t> text;
            if (slurp((lib + "/patterns.ini").c_str(), text))
                patterns.parse(std::string(text.begin(), text.end()));
            if (slurp((lib + "/cuts.ini").c_str(), text))
                cuts.parse(std::string(text.begin(), text.end()));
            LibReader read = [&](const std::string &path, std::vector<uint8_t> &out) { return slurp((lib + "/" + path).c_str(), out); };
            auto body = std::make_shared<StockingBodyJob>();
            std::string why;
            if (!stocking_body_job(stocking, legs, patterns, cuts, read, *body, why))
                return fprintf(stderr, "stockings: body: %s\n", why.c_str()), 1;
            std::string at = std::string(argv[4]) + "/" + b->coords;
            p.map = map, p.body = body;
            p.bodyMap = [at](LegCoords &c) {
                std::vector<uint8_t> data;
                return slurp(at.c_str(), data) && leg_coords_read(data, c);
            };
        }
        if (p.any())
            plan[i] = p;
    }
    const char *wearer = getenv("WEARER"); // WEARER=Helena.Usa: its Fit= lines
    const std::string in = lower(argv[2]);
    const bool head = in.find("head", in.find_last_of('/') + 1) != std::string::npos; // its head's parts
    hide_plan(entries, hidden_maps(defs, states, head, mask_of), plan, setMrl, moved_maps(defs, states, wearer ? wearer : ""));
    std::map<size_t, ArcReplacement> replaced;
    if (entries.empty() || !recolor_entries(entries, plan, [&](const ArcEntry &e, std::vector<uint8_t> &o) { return unpack(arc, e, o); }, replaced))
        return fprintf(stderr, "cannot recolor\n"), 1;
    FILE *f = fopen(argv[3], "wb");
    bool okay = f && arc_rebuild(
                         entries, replaced,
                         [&](size_t at, size_t n, std::vector<uint8_t> &b) { return b.assign(arc.data() + at, arc.data() + at + n), true; },
                         [&](const uint8_t *p, size_t n) { return fwrite(p, 1, n, f) == n; });
    if (f)
        fclose(f);
    for (const auto &p : plan)
        printf("painted %s: %d layers%s%s\n", entries[p.first].path.c_str(), (int)p.second.layers.size(), p.second.tinted ? " + tint" : "",
               p.second.legs ? (p.second.map == StockingMap::Specular ? " + stocking gloss" : p.second.map == StockingMap::Normal ? " + stocking relief" : " + stockings") : "");
    return okay ? 0 : 1;
}

// The name a file has on disk, found without regard to case (the game's files are mixed case), or empty.
static std::string case_of(const std::string &folder, const std::string &name) {
    std::string out;
    if (DIR *d = opendir(folder.c_str())) {
        while (dirent *e = readdir(d))
            if (lower(e->d_name) == name)
                out = e->d_name;
        closedir(d);
    }
    return out;
}
static int costumes(int argc, char **argv) {
    if (argc < 3)
        return fprintf(stderr, "usage: parts_host costumes <DX9 folder> [character ...]\n"), 2;
    std::string folder = argv[2];
    for (int c = 0; c < kCharacters; c++) {
        bool wanted = argc == 3;
        for (int i = 3; i < argc; i++)
            wanted = wanted || lower(argv[i]) == lower(kCharacterInfo[c].key);
        for (int i = 0; wanted && i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            std::set<std::string> keys;
            int found = 0;
            for (const CostumeArchive &a : costume_archives(c, id)) {
                std::vector<uint8_t> arc;
                bool okay = false;
                for (const char *sub : {"/", "/../../../nativePC_dlc/arc/DX9/"}) {
                    std::string spelled = case_of(folder + sub, a.file);
                    if ((okay = !spelled.empty() && slurp((folder + sub + spelled).c_str(), arc)))
                        break;
                }
                if (!okay)
                    continue;
                found++;
                for (const ArcEntry &e : arc_entries(arc.data(), arc.size()))
                    if (e.type == kTexType && !part_key(e.path).empty() && (!a.borrowed || head_part(part_key(e.path))))
                        keys.insert(part_label(part_key(e.path)));
            }
            printf("%s.%s (%d archives):", kCharacterInfo[c].key, kCharacterInfo[c].costumes[i].suffix, found);
            const char *sep = " ";
            for (const std::string &k : keys)
                printf("%s%s", sep, k.c_str()), sep = ", ";
            printf("\n");
        }
    }
    return 0;
}


// Each line of the input is a material: its dry and its wet numbers as its file has them (7 each: how much of the color, the shine, its power),
// whether the game puts blood on it, whether it draws a wet shine, and after tabs the paths of its color and detail maps.
// Out go its wet numbers as the ASI has them. For `start`, the numbers it has instead of its dry ones where the game has skin shine so;
// each line then goes on, after tabs, with the material's name and the path of the model it is on.
static int wet_numbers(wet::Start start = wet::kDry) {
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream in(line);
        wet::Look has[2]; // dry, wet
        wet::Maps maps;
        for (wet::Look &l : has)
            for (float *n : {l.color, l.color + 1, l.color + 2, l.shine, l.shine + 1, l.shine + 2, &l.power})
                in >> *n;
        in >> maps.blood >> maps.shine;
        if (!in || in.get() != '\t' || !std::getline(in, maps.color, '\t'))
            return fprintf(stderr, "not a material: %s\n", line.c_str()), 1;
        std::getline(in, maps.detail, '\t');
        wet::Look l = wet::unsaid(has[0], has[1]) ? wet::soaked(has[0], has[1], maps) : has[1];
        if (start != wet::kDry) { // as soak() of src/wet.cpp
            uint32_t name = 0;
            std::string model;
            if (!(in >> name) || in.get() != '\t' || !std::getline(in, model))
                return fprintf(stderr, "no name and model: %s\n", line.c_str()), 1;
            if (name == 0x8b17c5ba || name == 0xd8647d36) // Helena's and Sherry's in cutscenes, whose faces the figure screen of our outfits has
                name = wet::kLips;
            const bool dry = l.color[0] < has[0].color[0] || (start == wet::kFaceAndSoftSkin && wet::dry_hands(model.c_str()));
            l = wet::turned(has[0], has[0], l, 0, dry ? wet::kFromDry : wet::skin_from(start, maps, name));
        }
        printf("%.9g %.9g %.9g %.9g %.9g %.9g %.9g\n", l.color[0], l.color[1], l.color[2], l.shine[0], l.shine[1], l.shine[2], l.power);
    }
    return 0;
}

// How a character's skin shines in some chapters: the same in all of them, whatever the state of the costume there. kDry: in none.
static wet::Start shining(const std::string &character) {
    for (int c = 0; c < kCharacters; c++)
        for (int k = 0; character == kCharacterInfo[c].key && k < 16; k++) // the costume's set and its state
            if (const wet::Start s = wet::start_of(c, k / 4, k % 4); s != wet::kDry && s != wet::kAll)
                return s;
    return wet::kDry;
}

// library <folder>: fabrics and patterns with the numbers they start at, the bands with those that apply to them, the
// necklines; the panel's rules (stockings_panel.cpp) and its Korean labels.
bool uiKorean = true;
static std::string number_json(const char *key, const std::string &label, float low, float high, float value) {
    char text[256];
    snprintf(text, sizeof text, "{\"key\":\"%s\",\"label\":\"%s\",\"low\":%g,\"high\":%g,\"value\":%g}", key, tr(label.c_str()), low, high, value);
    return text;
}
static int library(const std::string &folder) {
    std::vector<uint8_t> text;
    stocking_lib::Ini patterns, cuts;
    if (!slurp((folder + "/patterns.ini").c_str(), text))
        return fprintf(stderr, "cannot read %s/patterns.ini\n", folder.c_str()), 1;
    patterns.parse(std::string(text.begin(), text.end()));
    if (!slurp((folder + "/cuts.ini").c_str(), text))
        return fprintf(stderr, "cannot read %s/cuts.ini\n", folder.c_str()), 1;
    cuts.parse(std::string(text.begin(), text.end()));
    const char *comma = "";
    printf("{\"below\":%g,\"fabrics\":[", kThighBelowHem);
    for (const std::string &n : stocking_lib::pattern_names(patterns, true)) {
        printf("%s{\"name\":\"%s\",\"denier\":%g,\"stretch\":%g,\"gloss\":%g}", comma, n.c_str(), patterns.num(n, "Denier", 0),
               std::clamp(patterns.num(n, "Stretch", kStretchNew), 0.0f, kStretchMax), patterns.num(n, "Gloss", 1));
        comma = ",";
    }
    printf("],\"patterns\":[");
    comma = "";
    for (const std::string &n : stocking_lib::pattern_names(patterns, false)) {
        printf("%s{\"name\":\"%s\",\"depth\":%g}", comma, n.c_str(), std::clamp(patterns.num(n, "Depth", 1), 0.0f, kDepthMax));
        comma = ",";
    }
    printf("],\"bands\":[");
    comma = "";
    for (bool tights : {false, true})
        for (const std::string &n : stocking_lib::cut_names(cuts, tights)) {
            const auto &section = cuts.sections.find(n)->second;
            const std::string piece = cuts.get(n, "Piece").find("bow") != std::string::npos ? "bow" : "clasp";
            std::string numbers;
            for (const CutNumber &k : kCutNumbers) {
                if ((!section.count(k.key) && (!*k.when || !section.count(k.when))) || (!strcmp(k.key, "BandAt") && !tights))
                    continue;
                std::string label = k.label;
                if (size_t at = label.find("piece"); at != std::string::npos)
                    label.replace(at, 5, piece);
                numbers += (numbers.empty() ? "" : ",") + number_json(k.key, label, k.low, k.high, std::clamp(cuts.num(n, k.key, k.fallback), k.low, k.high));
            }
            printf("%s{\"name\":\"%s\",\"tights\":%s,\"numbers\":[%s]}", comma, n.c_str(), tights ? "true" : "false", numbers.c_str());
            comma = ",";
        }
    printf("],\"necks\":[");
    comma = "";
    for (const body::KindInfo &k : body::kKinds) {
        std::string numbers = *k.key ? number_json("", k.value, k.low, k.high, k.fallback) : "";
        for (int e = 0; e < k.extras; e++)
            numbers += "," + number_json("", k.extra[e].label, k.extra[e].low, k.extra[e].high, k.extra[e].fallback);
        printf("%s{\"key\":\"%s\",\"label\":\"%s\",\"sleeves\":%s,\"numbers\":[%s]}", comma, k.key, tr(k.label), k.sleeves ? "true" : "false", numbers.c_str());
        comma = ",";
    }
    printf("]}\n");
    return 0;
}

int main(int argc, char **argv) {
    std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "compose")
        return compose(argc, argv);
    if (mode == "key") { // part_key of each path, one per line (tools/re6_parts.py uses the C++ rule)
        for (int i = 2; i < argc; i++)
            printf("%s\n", part_key(argv[i]).c_str());
        return 0;
    }
    if (mode == "archives") { // every costume's archives, for tools/re6_parts.py: key suffix file borrowed
        for (int c = 0; c < kCharacters; c++)
            for (int i = 0; i < kCharacterInfo[c].costumeCount; i++)
                for (const CostumeArchive &a : costume_archives(c, kCharacterInfo[c].costumes[i].id))
                    printf("%s %s %s %d\n", kCharacterInfo[c].key, kCharacterInfo[c].costumes[i].suffix, a.file.c_str(), a.borrowed);
        return 0;
    }
    if (mode == "costumes") // the parts the panel lists per costume (the same rule as costume_parts), from a folder
        return costumes(argc, argv);
    if (mode == "wet")
        return wet_numbers();
    if (mode == "shine" && argc == 3) {
        const wet::Start start = shining(argv[2]);
        return start == wet::kDry ? 0 : wet_numbers(start);
    }
    if (mode == "library" && argc == 3)
        return library(argv[2]);
    if (mode == "stocking" && argc == 3) {
        StockingLook look;
        if (!stocking_parse(argv[2], look))
            return fprintf(stderr, "bad stockings %s\n", argv[2]), 1;
        return printf("%s\n", stocking_format(look).c_str()), 0;
    }
    if (mode != "list" && mode != "check")
        return fprintf(stderr, "usage: parts_host compose|list|check|wet|shine|stocking|library ...\n"), 2;
    int bad = 0, checked = 0;
    for (int i = 2; i < argc; i++) {
        std::vector<uint8_t> arc, tex;
        if (!slurp(argv[i], arc))
            return fprintf(stderr, "cannot read %s\n", argv[i]), 1;
        std::set<std::string> parts;
        for (const ArcEntry &e : arc_entries(arc.data(), arc.size())) {
            std::string key = part_key(e.path);
            if (e.type != kTexType || key.empty())
                continue;
            parts.insert(part_label(key));
            if (mode == "check") {
                TexInfo t;
                bool okay = unpack(arc, e, tex) && tex_parse(tex.data(), tex.size(), t);
                checked++;
                if (!okay)
                    bad++, printf("BAD %s %s\n", argv[i], e.path.c_str());
            }
        }
        if (mode == "list") {
            const char *slash = strrchr(argv[i], '/');
            printf("%s:", slash ? slash + 1 : argv[i]);
            for (const std::string &p : parts)
                printf(" %s", p.c_str());
            printf("\n");
        }
    }
    if (mode == "check")
        printf("%d part textures checked, %d bad\n", checked, bad);
    return bad ? 1 : 0;
}

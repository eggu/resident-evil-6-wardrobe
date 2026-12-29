// RE6 costume data and the pure rules of RE6 Wardrobe (no Windows calls; tests/test_costumes.cpp runs them on the host).
//
// BH6.exe registers one player class per costume, id = 0x1000000 | character << 8 | costume (0x14745xx), and creates
// the player from the cGameInfo slot's character and costume bytes (0x592be0). The head, hand and accessory classes
// (0x8/0x9/0xa/0xb000000 | same low bits) follow the body class's id (0xacb864). Each class loads the archive of its
// own name, nativePC\arc\DX9\<class>.arc.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

struct CostumeInfo {
    uint8_t id;          // costume byte; 0x10-0x12 are the extra (Omake) costumes
    const char *suffix;  // class / archive name suffix
    uint16_t models[3];  // body, right hand, left hand model numbers: data\chara\pl\plCC00\model\pl<NNNN>; 0 = unknown
};
struct CharacterInfo {
    const char *key;     // INI key and display name
    const char *name;    // name inside the class names (uPl00<name><suffix>)
    int costumeCount;
    CostumeInfo costumes[8];
};
static const int kCharacters = 8;
static const uint8_t kGameDefault = 0xff; // story choice: keep what the stage table gives
// From the class registrations (0x1474550..0x1475050) and the archives in nativePC\arc\DX9 / nativePC_dlc.
static const CharacterInfo kCharacterInfo[kCharacters] = {
    {"Leon", "Leon", 5, {{0x00, "Usa", {0, 1, 2}}, {0x01, "Asia", {10, 11, 12}}, {0x10, "Omake00", {90, 91, 92}}, {0x11, "Omake01", {70, 71, 72}}, {0x12, "Omake02", {80, 81, 82}}}},
    {"Helena", "Helena", 6, {{0x00, "Usa", {100, 101, 102}}, {0x01, "Asia", {110, 111, 112}}, {0x02, "Debola", {120, 111, 112}}, {0x10, "Omake00", {190, 191, 192}}, {0x11, "Omake01", {170, 171, 172}}, {0x12, "Omake02", {180, 181, 182}}}},
    {"Chris", "Chris", 6, {{0x00, "Asia", {200, 201, 202}}, {0x01, "Europe", {210, 211, 212}}, {0x02, "Bad", {220, 221, 222}}, {0x10, "Omake00", {290, 291, 292}}, {0x11, "Omake01", {270, 271, 272}}, {0x12, "Omake02", {280, 281, 282}}}},
    {"Piers", "Piers", 7, {{0x00, "Asia", {300, 301, 302}}, {0x01, "Europe", {310, 311, 312}}, {0x02, "Personal", {320, 321, 322}}, {0x03, "Canon", {330, 321, 322}}, {0x10, "Omake00", {390, 391, 392}}, {0x11, "Omake01", {370, 371, 372}}, {0x12, "Omake02", {380, 381, 382}}}},
    {"Jake", "Jake", 7, {{0x00, "Europe", {400, 401, 402}}, {0x01, "Monitor", {410, 411, 412}}, {0x02, "Asia", {420, 421, 422}}, {0x03, "Snow", {430, 401, 402}}, {0x10, "Omake00", {490, 491, 492}}, {0x11, "Omake01", {470, 471, 472}}, {0x12, "Omake02", {480, 481, 482}}}},
    {"Sherry", "Sherry", 7, {{0x00, "Europe", {500, 501, 502}}, {0x01, "Monitor", {510, 511, 512}}, {0x02, "Asia", {520, 521, 522}}, {0x03, "Snow", {540, 501, 502}}, {0x10, "Omake00", {590, 591, 592}}, {0x11, "Omake01", {570, 571, 572}}, {0x12, "Omake02", {580, 581, 582}}}},
    {"Ada", "Ada", 6, {{0x00, "A", {600, 601, 602}}, {0x01, "B", {610, 611, 612}}, {0x02, "Carla", {620, 621, 622}}, {0x10, "Omake00", {690, 691, 692}}, {0x11, "Omake01", {670, 671, 672}}, {0x12, "Omake02", {680, 681, 682}}}},
    {"Agent", "Helper", 2, {{0x00, "Normal", {0, 0, 0}}, {0x02, "02", {0, 0, 0}}}}, // Helper02 comes with the DLC folder
};

inline std::string lower(std::string s) {
    for (char &ch : s)
        ch = (char)tolower((unsigned char)ch);
    return s;
}
inline const CostumeInfo *find_costume(int character, uint8_t id) {
    if (character < 0 || character >= kCharacters)
        return nullptr;
    const CharacterInfo &c = kCharacterInfo[character];
    for (int i = 0; i < c.costumeCount; i++)
        if (c.costumes[i].id == id)
            return &c.costumes[i];
    return nullptr;
}
// ponytail: extras are labeled by their file suffix until the in-game names are confirmed.
inline std::string costume_label(int character, uint8_t id) {
    const CostumeInfo *c = find_costume(character, id);
    if (!c)
        return "?";
    if (id >= 0x10)
        return "Extra " + std::to_string(id - 0x10 + 1) + " (" + c->suffix + ")";
    return c->suffix;
}
// The costume byte the game should use: the story choice when that class exists for the character, else the game's.
inline uint8_t resolve_costume(int character, uint8_t gameCostume, uint8_t choice) {
    return choice != kGameDefault && find_costume(character, choice) ? choice : gameCostume;
}
// Helena with Deborah on her back (Leon's chapter 2, stage 209 alone): Deborah is part of this costume's body model (pl0120,
// with bones, a chain and a class of its own), so any other costume in its place leaves her out.
inline bool carries_deborah(int character, uint8_t stage) { return character == 1 && stage == 0x02; }
// Whether a stage's shader package ("s0209.arc") is hers or one of the two before it (1), or another stage's (0); -1: no
// stage's. The game's stage table (0x1789858): Leon's chapter 2 is 210, 200, 201, 202, 279, 209, 203; the other 2xx are
// his chapter 3 (204, 206, 250) and Ada's (207, 203, 272).
inline int deborah_stage(const std::string &package) {
    if (package.size() != 9 || package[0] != 's' || package.compare(5, 4, ".arc") || package.find_first_not_of("0123456789", 1) != 5 || !package.compare(1, 2, "00"))
        return -1;
    const std::string stage = package.substr(1, 4);
    return stage == "0202" || stage == "0279" || stage == "0209";
}
// The costume whose clothes and looks one shows: the one with Deborah those of the story's choice, when `dressed`.
inline uint8_t clothes_of(int character, uint8_t costume, bool dressed, uint8_t chosen) {
    return dressed && carries_deborah(character, costume) && find_costume(character, chosen) ? chosen : costume;
}
// A costume loaded only because the stage names it, while the character wears another one: a cutscene takes its face.
inline bool stage_only(int character, int costume, uint8_t stage, uint8_t choice) {
    return stage != kGameDefault && costume == stage && resolve_costume(character, stage, choice) != stage;
}
inline uint32_t class_id(int character, uint8_t costume) { return 0x1000000u | (uint32_t)character << 8 | costume; }

// INI value of a story choice: "Game" or the suffix ("Omake01"). Unknown values keep the game's costume.
inline uint8_t parse_choice(int character, const std::string &value) {
    if (character >= 0 && character < kCharacters)
        for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
            if (lower(value) == lower(kCharacterInfo[character].costumes[i].suffix))
                return kCharacterInfo[character].costumes[i].id;
    return kGameDefault;
}
inline std::string format_choice(int character, uint8_t choice) {
    const CostumeInfo *c = find_costume(character, choice);
    return c ? c->suffix : "Game";
}

// ---- Costume archives ----
inline bool ends_with_nocase(const std::string &s, const std::string &tail) {
    return s.size() >= tail.size() && lower(s.substr(s.size() - tail.size())) == lower(tail);
}
// A file name of a player costume archive: "uPl00LeonOmake01.arc", "uPl00HeadLeonOmake01.arc", "uPl01HandLeftHelenaUsa.arc".
// uPlTexCC..arc (the default costumes' texture sets) count for character CC with costume -1 (every costume).
struct ArchiveName {
    int character = -1;
    int costume = -1; // costume byte, -1 for uPlTex
};
inline ArchiveName parse_archive(const std::string &fileName) {
    ArchiveName out;
    if (!ends_with_nocase(fileName, ".arc"))
        return out;
    std::string base = fileName.substr(0, fileName.size() - 4);
    std::string low = lower(base);
    if (low.compare(0, 6, "upltex") == 0 && low.size() >= 8 && isdigit((unsigned char)low[6]) && isdigit((unsigned char)low[7])) {
        int c = (low[6] - '0') * 10 + (low[7] - '0');
        if (c < kCharacters)
            out.character = c;
        return out;
    }
    if (low.size() < 6 || low.compare(0, 3, "upl") || !isdigit((unsigned char)low[3]) || !isdigit((unsigned char)low[4]))
        return out;
    int c = (low[3] - '0') * 10 + (low[4] - '0');
    if (c >= kCharacters)
        return out;
    std::string rest = low.substr(5);
    for (const char *part : {"handleft", "handright", "achead", "head"}) // no character name starts with these
        if (rest.compare(0, strlen(part), part) == 0) {
            rest = rest.substr(strlen(part));
            break;
        }
    std::string name = lower(kCharacterInfo[c].name);
    if (rest.compare(0, name.size(), name))
        return out;
    rest = rest.substr(name.size());
    for (int i = 0; i < kCharacterInfo[c].costumeCount; i++)
        if (rest == lower(kCharacterInfo[c].costumes[i].suffix)) {
            out.character = c;
            out.costume = kCharacterInfo[c].costumes[i].id;
        }
    return out;
}
// Whose costume an archive is, to name it: a texture set's is the one of its digit ("uPlTex0600_1.arc": Ada's 0).
inline ArchiveName archive_owner(const std::string &fileName) {
    ArchiveName a = parse_archive(fileName);
    if (a.character >= 0 && a.costume < 0 && fileName.size() > 8 && find_costume(a.character, (uint8_t)(fileName[8] - '0')))
        a.costume = fileName[8] - '0';
    return a;
}

// Whole-body models only a cutscene has (its event archive carries them): Jake e4210, Sherry hurt in e3070 and in a shirt
// in e3300. The chosen costume's body takes their place, as a stage costume's does. Leon's pl0003 (e4160, a head) and
// Ada's pl0624 (e1160 and others, part of a body) stay.
struct CutsceneBody {
    int character;
    int model;
};
static const CutsceneBody kCutsceneBodies[] = {{4, 450}, {5, 530}, {5, 550}};
// What a mod says of itself in its modinfo.ini, for the panel.
struct ModAbout {
    std::string author = {}, version = {}, description = {};
};
// A mod variant: one folder of costume archives inside Wardrobe\_mods. Files: lower-case file name -> full path.
struct Variant {
    std::string name;
    std::map<std::string, std::wstring> files;
    std::string folder = {}; // its path below _mods ("Pirate Leon"), the name before a modinfo.ini named it
    std::string wears = {};  // modinfo.ini Wears=: other characters' costumes its body fits (outfit.h outfit_wears)
    bool stockings = false;  // modinfo.ini Stockings=yes: the costume's own legs and their maps are kept, its stocking data fits
    std::string look = {};   // modinfo.ini Stocking=: a look ([Stockings] format) put on when the mod is chosen and no stockings are worn
    std::string body = {};   // modinfo.ini Body=Sherry: the woman whose figure it is made on; other wearers get it fitted to theirs (fit.h)
    bool tuckHair = false;   // modinfo.ini Tuckhair=yes: another wearer's hair goes inside its collar or scarf (outfit_model.h tuck_hair)
    std::string figure = {}; // modinfo.ini Figure=150,95,105,110,100: the body shape it is worn with until another is set for it (figure.h)
    std::string hair = {};   // modinfo.ini Hair=27,28,34 [opacity in %]: the wearer's hair color until her Hair part is set by hand (outfit_hair)
    int wet = -1;            // modinfo.ini Wetness=40: how wet it looks until its slider is moved, in %; -1: as the wearer's other clothes
    std::vector<std::pair<std::string, std::string>> parts = {}, tints = {}; // modinfo.ini Part.<name>=, Tint.<texture>=, as in a saved preset: until set by hand
    ModAbout about = {}; // of the nearest modinfo.ini, which most mods have above their nativePC folder
};
inline bool variant_covers(const Variant &v, int character, int costume) {
    for (const auto &f : v.files) {
        ArchiveName a = parse_archive(f.first);
        if (a.character == character && a.costume == costume)
            return true;
    }
    return false;
}
// Display name of a variant folder from its path below _mods: "Pirate Leon\nativePC\arc\DX9" -> "Pirate Leon".
inline std::string variant_name(std::string relative) {
    for (const char *tail : {"\\arc\\dx9", "\\nativepc", "\\nativepc_dlc"})
        while (ends_with_nocase(relative, tail))
            relative.resize(relative.size() - strlen(tail));
    return relative.empty() ? "(mods folder)" : relative;
}
// The INI sections kept for the panel, parts.cpp and outfit.cpp: any other is gone after the next save.
inline bool kept_section(const std::string &name) {
    std::string low = lower(name);
    for (const char *own : {"panel", "preset", "preset shuffle off", "preset removed", "stocking preset", "stocking shuffle off", "shuffle off", "outfit", "wear", "wet", "figure", "figures", "briefs", "stockings"})
        if (low == own)
            return true;
    return low.compare(0, 6, "parts ") == 0 || low.compare(0, 5, "tint ") == 0;
}
// The entry `step` (-1, 1) from `at` in a list of `count`, around its ends.
inline size_t step_choice(size_t at, size_t count, int step) { return count ? (at + (step < 0 ? count - 1 : 1)) % count : 0; }
// "(shuffle)" as a costume's mod: another of its mods or the game's own ("original") at every load (RE5 Wardrobe),
// kept in [Mods]; a mod or "original" can be left out ([Shuffle off]). It draws outfits too (another costume's mod, or a
// costume of the game's): kShuffleOutfit and the [Outfit] value in its pool; the one drawn stands in [Outfit], as one chosen.
static const char *const kModShuffle = "(shuffle)", *const kModOriginal = "original", *const kShuffleOutfit = "<outfit> ";
inline bool shuffle_outfit(const std::string &entry) { return entry.compare(0, strlen(kShuffleOutfit), kShuffleOutfit) == 0; }
// How often each costume came on, for the shuffles: its body archive was opened, or its player was made with the archive
// the game still had (a checkpoint started again reads only the archives that changed). An open and the player made after
// it are one load.
struct CostumeLoads {
    std::map<int, unsigned> count;
    std::set<int> opened; // and its player not made yet
    void open(int costume) { count[costume]++, opened.insert(costume); }
    void made(int costume) { count[costume] += opened.erase(costume) ? 0 : 1; }
    unsigned of(int costume) const {
        auto it = count.find(costume);
        return it == count.end() ? 0 : it->second;
    }
};
// The selection worn: a shuffled costume wears the mod drawn for it, or the game's files before the first draw.
inline std::map<int, std::string> worn_selection(const std::map<int, std::string> &chosen, const std::map<int, std::string> &drawn) {
    std::map<int, std::string> out;
    for (const auto &c : chosen) {
        auto d = drawn.find(c.first);
        if (c.second != kModShuffle)
            out.insert(c);
        else if (d != drawn.end() && d->second != kModOriginal)
            out[c.first] = d->second;
    }
    return out;
}
// The "key = value" lines of a modinfo.ini (UTF-8 or UTF-16 LE).
inline std::vector<std::pair<std::string, std::string>> modinfo_rows(std::string text) {
    std::vector<std::pair<std::string, std::string>> rows;
    if (text.size() >= 2 && (uint8_t)text[0] == 0xff && (uint8_t)text[1] == 0xfe) { // UTF-16 LE: the ASCII bytes
        std::string narrow;
        for (size_t i = 2; i < text.size(); i += 2)
            narrow += text[i];
        text = narrow;
    }
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0)
        text.erase(0, 3);
    for (size_t at = 0; at < text.size();) {
        size_t end = std::min(text.find('\n', at), text.size()), eq = text.find('=', at);
        std::string k = eq < end ? text.substr(at, eq - at) : "";
        k.erase(0, k.find_first_not_of(" \t")), k.erase(k.find_last_not_of(" \t") + 1);
        if (eq < end) {
            std::string v;
            for (char c : text.substr(eq + 1, end - eq - 1))
                if ((uint8_t)c >= 0x20)
                    v += c;
            v.erase(0, v.find_first_not_of(' ')), v.erase(v.find_last_not_of(' ') + 1);
            rows.emplace_back(k, v);
        }
        at = end + 1;
    }
    return rows;
}
// One line's value, empty without one.
inline std::string modinfo_value(const std::string &text, const std::string &key) {
    for (const auto &r : modinfo_rows(text))
        if (lower(r.first) == key)
            return r.second;
    return {};
}
// A modinfo.ini's version as it is shown: "version: 1" and "1" as "v1", "v1.0" and "Alpha" as they are.
inline std::string modinfo_version(std::string text) {
    if (lower(text.substr(0, 7)) == "version")
        text.erase(0, text.find_first_not_of(": \t", 7));
    return !text.empty() && isdigit((unsigned char)text[0]) ? "v" + text : text;
}
// "40" or "40 %" as 0 to 100, -1 for anything else.
inline int percent_value(const std::string &text) {
    int percent;
    char sign = '%', tail;
    const int read = sscanf(text.c_str(), "%d %c %c", &percent, &sign, &tail);
    return (read == 1 || read == 2) && sign == '%' ? std::clamp(percent, 0, 100) : -1;
}
// A Fluffy Mod Manager option's name from its modinfo.ini ("name=", led by "addonfor=" when there is one; UTF-8 or
// UTF-16 text), or empty (RE5 Wardrobe mod_packages.h).
inline std::string modinfo_name(const std::string &text) {
    auto value = [&](const char *key) { return modinfo_value(text, key); };
    std::string name = value("name"), addon = value("addonfor");
    return !name.empty() && !addon.empty() ? addon + " - " + name : name;
}
// A mod dressing more costumes than this is a game-wide pack (texture packs): left out, installed as its readme says.
static const size_t kModWideCostumes = 8;
inline size_t costumes_dressed(const std::vector<Variant> &variants) {
    std::vector<std::pair<int, int>> seen;
    for (const Variant &v : variants)
        for (const auto &f : v.files) {
            ArchiveName a = parse_archive(f.first);
            std::pair<int, int> key{a.character, a.costume};
            if (a.character >= 0 && std::find(seen.begin(), seen.end(), key) == seen.end())
                seen.push_back(key);
        }
    return seen.size();
}
// Selected mod per costume: (character << 8 | costume) -> variant name. Returns lower-case file name -> path to serve.
// A variant's uPlTex archives are served while it is selected for any costume of that character.
inline std::map<std::string, std::wstring> build_redirects(const std::vector<Variant> &variants, const std::map<int, std::string> &selection) {
    std::map<std::string, std::wstring> out;
    for (const auto &s : selection)
        for (const Variant &v : variants)
            if (v.name == s.second)
                for (const auto &f : v.files) {
                    ArchiveName a = parse_archive(f.first);
                    if (a.character == s.first >> 8 && (a.costume == (s.first & 0xff) || a.costume < 0))
                        out[f.first] = f.second;
                }
    return out;
}
// The character whose campaign head `path` is (pl0003, pl0013, pl0103 ... pl0603), or -1. These models have no materials of
// their own: the game sets data\\chara\\pl\\plCC00\\model\\plCC<set>3_<n>, chosen by the costume the player wears (0xaa8480).
inline int stage_head(const std::string &path) {
    static const char kPrefix[] = "data\\chara\\pl\\pl";
    const size_t n = sizeof kPrefix - 1;
    if (path.size() != n + 17 || lower(path.substr(0, n)) != kPrefix || lower(path.substr(n + 4, 9)) != "\\model\\pl")
        return -1;
    const std::string folder = path.substr(n, 4), number = path.substr(n + 13, 4);
    for (char ch : folder + number)
        if (!isdigit((unsigned char)ch))
            return -1;
    const int character = atoi(folder.c_str()) / 100, model = atoi(number.c_str());
    return character < 7 && (model == character * 100 + 3 || model == 13) && folder.compare(2, 2, "00") == 0 && model / 100 == character ? character : -1;
}
// Carla wears Ada's third costume: another person, in some scenes beside Ada (e4070); she keeps her own body and head.
inline bool is_carla(int character, int costume) { return character == 6 && costume == 2; }
// Cutscenes (event files) name the stage costume's body and hand models by path, "data\\chara\\pl\\pl0500\\model\\pl0500".
// With a costume chosen for that character, the same part of the chosen costume is loaded instead. Empty: unchanged.
// choice(character) gives the story choice (kGameDefault: none).
template <typename Choice> inline std::string chosen_model_path(const std::string &path, Choice choice) {
    static const char kPrefix[] = "data\\chara\\pl\\pl";
    const size_t n = sizeof kPrefix - 1;
    if (path.size() != n + 4 + 13 || lower(path.substr(0, n)) != kPrefix || lower(path.substr(n + 4, 9)) != "\\model\\pl")
        return {};
    std::string folder = path.substr(n, 4), number = path.substr(n + 13, 4);
    for (char ch : folder + number)
        if (!isdigit((unsigned char)ch))
            return {};
    int character = (folder[0] - '0') * 10 + (folder[1] - '0'), model = atoi(number.c_str());
    if (character >= kCharacters || folder.compare(2, 2, "00"))
        return {};
    const CostumeInfo *chosen = find_costume(character, choice(character));
    if (!chosen || !chosen->models[0])
        return {};
    if (character == 6 && model / 10 == 62) // Carla: another person, in some scenes beside Ada (e4070); keeps her own costume
        return {};
    for (const CutsceneBody &b : kCutsceneBodies)
        if (b.character == character && b.model == model) {
            char out[16];
            snprintf(out, sizeof out, "%04d", chosen->models[0]);
            return path.substr(0, n + 13) + out;
        }
    const CharacterInfo &c = kCharacterInfo[character];
    for (int i = 0; i < c.costumeCount; i++)
        for (int part = 0; part < 3; part++)
            if (c.costumes[i].models[part] == model && c.costumes[i].id != chosen->id) {
                char out[16];
                snprintf(out, sizeof out, "%04d", chosen->models[part]);
                return path.substr(0, n + 13) + out;
            }
    return {};
}

// The file name of a path the game opens, if it is a costume archive under the game's data folders.
inline std::string game_archive(const std::string &path) {
    std::string low = lower(path);
    if (low.find("nativepc") == std::string::npos) // redirected files are opened past the hook, so mods never match
        return {};
    size_t slash = low.find_last_of("\\/");
    std::string file = slash == std::string::npos ? low : low.substr(slash + 1);
    return parse_archive(file).character >= 0 ? file : std::string();
}

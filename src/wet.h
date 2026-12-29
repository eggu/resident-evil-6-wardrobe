// Wet clothes (wet.cpp), the part without the game: what water makes of a material that does not say it, a material as
// wet as the Wetness slider has it, and the joints the game forgets to wet. Pure: tests/test_wet.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>

namespace wet {
// What a stage's shaders take of a material's numbers ($Globals): how much of its map's color, the shine's color and its
// power, each once dry and once wet; a point is drawn with the two mixed by how wet the bones are that it hangs on.
struct Look {
    float color[3], shine[3], power;
    bool operator==(const Look &o) const { return !memcmp(this, &o, sizeof o); }
};
static const unsigned kColor[2] = {0, 56}, kShine[2] = {36, 60}, kPower[2] = {39, 64}, kNumbers = 65; // dry, wet; how many there have to be
inline Look look(const float *numbers, bool wet) {
    Look l;
    memcpy(l.color, numbers + kColor[wet], sizeof l.color), memcpy(l.shine, numbers + kShine[wet], sizeof l.shine), l.power = numbers[kPower[wet]];
    return l;
}
inline void put(float *numbers, bool wet, const Look &l) {
    memcpy(numbers + kShine[wet], l.shine, sizeof l.shine), numbers[kPower[wet]] = l.power, memcpy(numbers + kColor[wet], l.color, sizeof l.color);
}
inline Look mixed(const Look &dry, const Look &wet, float by) { // as the shaders mix them
    Look l;
    for (int i = 0; i < 3; i++)
        l.color[i] = dry.color[i] + (wet.color[i] - dry.color[i]) * by, l.shine[i] = dry.shine[i] + (wet.shine[i] - dry.shine[i]) * by;
    l.power = dry.power + (wet.power - dry.power) * by;
    return l;
}
static const float kDampShine = 1, kDampPower = 200, kSoftShine = 0.7f, kSoftPower = 100;
inline Look damp(const Look &dry, const Look &wet, float shine = kDampShine, float power = kDampPower);
enum From { kFromDry, kFromDamp, kFromSoft, kFroms };
// The numbers to write where the dry ones are, for the slider at `percent`: from the dry ones on, or from damp() for clothes a
// character comes in wet with. Only over the file's own and what was written there, in this stage or the one before (the game
// keeps a costume's materials). It sets either kind itself at times, a scene's light or a burnt body, and that stays as it is.
inline Look turned(const Look &now, const Look &dry, const Look &wet, int percent, From start = kFromDry) {
    static const int kFrom[] = {0, 3, 7}; // the color; the shine and its power
    static_assert(sizeof(Look) == 7 * sizeof(float), "seven numbers");
    float n[7], w[7];
    memcpy(n, &now, sizeof n), memcpy(w, &wet, sizeof w);
    const auto between = [&](const Look &from, int kind) { // a whole percent of the way from there to wet
        float d[7];
        memcpy(d, &from, sizeof d);
        const auto same = [&](int at) {
            const Look l = mixed(from, wet, at / 100.0f);
            return !memcmp((const char *)&l + kFrom[kind] * sizeof(float), n + kFrom[kind], (kFrom[kind + 1] - kFrom[kind]) * sizeof(float));
        };
        int most = kFrom[kind]; // the number that tells best how far it was moved
        for (int i = most + 1; i < kFrom[kind + 1]; i++)
            most = std::abs(w[i] - d[i]) > std::abs(w[most] - d[most]) ? i : most;
        const float by = w[most] != d[most] ? (n[most] - d[most]) / (w[most] - d[most]) : 0;
        return same(0) || (by > 0 && by < 1.01f && same((int)(by * 100 + 0.5f)));
    };
    const Look froms[kFroms] = {dry, damp(dry, wet), damp(dry, wet, kSoftShine, kSoftPower)}, want = mixed(froms[start], wet, percent / 100.0f);
    for (int kind = 0; kind < 2; kind++)
        if (std::any_of(froms, froms + kFroms, [&](const Look &from) { return between(from, kind); }))
            memcpy(n + kFrom[kind], (const char *)&want + kFrom[kind] * sizeof(float), (kFrom[kind + 1] - kFrom[kind]) * sizeof(float));
    Look to;
    memcpy(&to, n, sizeof to);
    return to;
}

// Whose model a file is: "data\\chara\\pl\\pl0500\\...", "data\\event\\face\\pl0500\\...", or -1.
static const char *const kEventFace = "data\\event\\face\\pl0";
inline bool event_face(const char *path) { return !strncmp(path, kEventFace, strlen(kEventFace)); }
inline int character_of(const char *path) {
    for (const char *folder : {"data\\chara\\pl\\pl0", kEventFace})
        if (const size_t n = strlen(folder); !strncmp(path, folder, n))
            return path[n] >= '0' && path[n] <= '7' && path[n + 1] == '0' && path[n + 2] == '0' && path[n + 3] == '\\' ? path[n] - '0' : -1;
    return -1;
}

// The costume a model is of, by its number: the tens (pl0590: 9), or -1 where it does not tell: a cutscene's face, and the heads and hands that a
// character's story costumes share (pl0103, pl0401). Carla has hers: she can be on the stage with Ada.
inline int costume_tens(const char *path, bool &body) {
    body = false;
    static const size_t kNumber = strlen("data\\chara\\pl\\pl0500"); // where "\\model\\pl0590" starts
    if (event_face(path) || character_of(path) < 0 || strncmp(path + kNumber, "\\model\\pl0", 10))
        return -1;
    const char *n = path + kNumber + 10; // "590"
    if (n[0] != path[17] || n[1] < '0' || n[1] > '9' || n[2] < '0' || n[2] > '9' || n[3])
        return -1;
    body = n[2] == '0';
    return body || n[1] >= '7' || (n[0] == '6' && n[1] == '2') ? n[1] - '0' : -1;
}

// ---- What a material is, for one that does not say how it is wet ----
// By the names of its maps and how it shines dry, as the game's own materials with wet numbers are: cloth soaks and
// darkens; skin, leather, metal and all that shines when dry keep their color; eyes and glass stay as they are.
// How much of its color soaked cloth keeps: the game's dark cloth .2, its one light piece (Helena's shirt) .4, as our own outfits.
static const float kSoaked = 0.4f, kShines = 8, kFaceShines = 5, kShinePower = 800;
struct Maps {
    std::string color, detail; // names
    bool blood;                // whether the game puts blood on it: on skin and clothes, not on gloves or shoes
    bool shine;                // whether a wet shine is drawn at all (FSpecular2Map); hair, lashes, some gloves and a cutscene's faces only have a wet color
};
inline std::string stem(std::string path) { // "...\pl0510_21_body_BM" -> "body_bm"
    path = path.substr(path.find_last_of('\\') + 1);
    for (char &c : path)
        c = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    size_t at = 0;
    for (size_t end; (end = path.find('_', at)) != std::string::npos && end - at <= 8; at = end + 1) { // the model's name, the map's number
        const std::string word = path.substr(at, end - at);
        if (word.compare(0, 2, "pl") && word.compare(0, 2, "em") && word.compare(0, 2, "wd") && word.find_first_not_of("0123456789") != std::string::npos)
            break;
    }
    const size_t name = path.find_first_not_of("0123456789", at); // "05arm"
    return name == std::string::npos ? "" : path.substr(name);
}
inline bool has(const std::string &name, std::initializer_list<const char *> words) {
    return std::any_of(words.begin(), words.end(), [&](const char *w) { return name.find(w) != std::string::npos; });
}
inline bool starts(const std::string &name, std::initializer_list<const char *> words) {
    return std::any_of(words.begin(), words.end(), [&](const char *w) { return name.compare(0, strlen(w), w) == 0; });
}
inline bool see_through(const std::string &name) { return has(name, {"eye", "glass", "lens", "umi", "earlight"}); }
inline bool is_face(const std::string &name) { return has(name, {"face"}) || starts(name, {"head"}); }
// The outfits of our own, those from RE5 too, have skin under the game's names only.
inline bool is_skin(const Maps &maps) {
    const std::string name = stem(maps.color), file = maps.color.substr(maps.color.find_last_of('\\') + 1);
    return !see_through(name) && !starts(file, {"wd"}) && (maps.detail.empty() || has(stem(maps.detail), {"skin"})) &&
           (is_face(name) || (maps.blood && (has(name, {"skin"}) || (starts(name, {"hand", "arm", "leg", "body"}) && !starts(name, {"armor"})))));
}
inline Look soaked(const Look &dry, const Look &had, const Maps &maps) { // had: what it says; some have a wet shine and no color
    const std::string name = stem(maps.color), file = maps.color.substr(maps.color.find_last_of('\\') + 1);
    // The outfits of our own have a weave on all that is cloth; those from RE5 ("wd5_pl0200_12arm", a sleeve) none.
    const bool ours = starts(file, {"wd"}), re5 = starts(file, {"wd5_"}), woven = !maps.detail.empty();
    const bool face = is_face(name), skin = is_skin(maps);
    if (see_through(name) || (!maps.shine && !maps.blood && !face && (!re5 || has(name, {"hair"})))) // RE5's tops with holes in them have neither
        return dry;
    const bool garment = has(name, {"jacket", "coat", "stole", "pants", "bottom", "botom", "cloth", "robe", "dress", "vest", "skirt", "denim", "inner", "hood", "sode", "suit"});
    const bool leather = has(file, {"wd5_pl0100_05A", "wd5_pl0600_04A", "wd5_pl0d00_05A"}); // Sheva's "arm": her boots, belts and bracelets
    const bool cloth = !skin && !leather && (woven || (ours && !re5 ? has(name, {"fur"})
                                                        : garment || std::min({dry.shine[0], dry.shine[1], dry.shine[2]}) < 0.19f ||
                                                              starts(name, {"hand", "glove", "globe"}) || (re5 && (has(name, {"arm", "body", "skin", "leg"}) || has(file, {"em8500_04"})))));
    const float left = cloth ? kSoaked : 1;
    const bool own = maps.shine && (had.shine[0] || had.shine[1] || had.shine[2]);
    const float shines = face ? kFaceShines : kShines;
    Look l = own ? had : maps.shine || skin ? Look{{}, {shines, shines, shines}, kShinePower} : dry; // skin without a wet shine: for the slider
    for (int i = 0; i < 3; i++)
        l.color[i] = dry.color[i] * left; // some maps are drawn twice as light as they are
    return l;
}
// Whether a file leaves out how wet its material is: it would turn black, or what shines dry (some eyes and boots of the game's) would shine no more.
inline bool unsaid(const Look &dry, const Look &wet) {
    const auto none = [](const float *c) { return c[0] == 0 && c[1] == 0 && c[2] == 0; };
    return none(wet.color) || (none(wet.shine) && !none(dry.shine));
}

// ---- Clothes a character comes in wet with ----
// Leon and Helena start 2-2 wet through, before any water: the game gives their first costumes other material files there
// (pl0000_1, pl0100_1), whose dry numbers are a wet cloth's. Other clothes have no such files. In those of the game skin and
// leather keep their color and shine 1 at a power of 200; cloth has .5 to .8 of its color and about three times its shine.
static const float kDamp = 0.7f, kDampCloth = 0.4f;
inline Look damp(const Look &dry, const Look &wet, float shine, float power) { // never past what water makes of it; what water leaves alone stays
    Look l = dry;
    const bool cloth = wet.color[0] < dry.color[0] || wet.color[1] < dry.color[1] || wet.color[2] < dry.color[2];
    for (int i = 0; i < 3; i++) {
        l.color[i] = cloth ? std::max(dry.color[i] * kDamp, std::min(dry.color[i], wet.color[i])) : dry.color[i];
        l.shine[i] = std::max(dry.shine[i], std::min(wet.shine[i], cloth ? std::clamp(dry.shine[i] * 3, kDampCloth, shine) : shine));
    }
    l.power = std::max(dry.power, std::min(wet.power, power));
    return l;
}
// Whether this is the skin in one of those files, by its numbers and by whose map it has: all in such a file is right as it is.
inline bool damp_skin(const Look &dry) { return dry.shine[0] == kDampShine && dry.shine[1] == kDampShine && dry.shine[2] == kDampShine && dry.power == kDampPower; }
inline bool first_costume(const std::string &map, int character) { // "...\\pl0100_70body_d1_BM"
    const size_t name = map.find_last_of('\\') + 1;
    return map.compare(name, 5, std::string("pl0") + (char)('0' + character) + '0') == 0;
}
// In other stages only a character's skin shines so, and the clothes are dry: always the face, but not its lips; of Jake and Sherry arms
// and hands as much, of Helena less, of Leon and Piers not at all. `set`, `state`: whose files (pl0110_2) the costume the stage is played in has there.
enum Start : int { kDry, kFace, kFaceAndSoftSkin, kSkin, kAll };
inline Start start_of(int character, int set, int state) {
    static const struct { int character, set, state; Start how; } kStarts[] = {
        {0, 0, 1, kAll}, {1, 0, 1, kAll}, {0, 1, 2, kFace}, {0, 1, 3, kFace}, {1, 1, 2, kFaceAndSoftSkin}, {1, 1, 3, kFaceAndSoftSkin},
        {3, 0, 1, kFace}, {3, 0, 2, kFace}, {4, 2, 1, kSkin}, {4, 2, 3, kSkin}, {5, 2, 1, kSkin}, {5, 2, 3, kSkin}};
    for (const auto &s : kStarts)
        if (s.character == character && s.set == set && s.state == state)
            return s.how;
    return kDry;
}
// The hands of Helena's costume of those stages, which the game leaves as they are.
inline bool dry_hands(const char *path) { return strstr(path, "\\pl0111") || strstr(path, "\\pl0112"); }
static const uint32_t kLips = 0x38b07114; // the name of their material, of others' too where it is no face
inline From skin_from(Start start, const Maps &maps, uint32_t name) {
    if (!is_skin(maps))
        return kFromDry;
    if (is_face(stem(maps.color)))
        return name == kLips ? kFromDry : kFromDamp;
    return start == kSkin ? kFromDamp : start == kFaceAndSoftSkin ? kFromSoft : kFromDry;
}

// ---- The joints ----
// The game wets a body by lists of joints (0x5eadc0): the right thigh is in none of them, nor is what only some bodies
// have, the bones of a skirt or a coat. They are as wet as the bone they hang from.
static const unsigned kJoint = 0xa0, kParentIndex = 0x91, kId = 0x93, kAmount = 0x9c;
inline bool listed(uint8_t id) {
    return (id >= 1 && id <= 8) || (id >= 10 && id <= 13) || (id >= 15 && id <= 19) || (id >= 21 && id <= 23) || (id >= 62 && id <= 73);
}
inline void hand_down(uint8_t *joints, uint32_t count) { // a parent comes before its children
    for (uint32_t i = 0; i < count; i++) {
        uint8_t *j = joints + i * kJoint;
        if (!listed(j[kId]) && j[kParentIndex] < i)
            j[kAmount] = joints[j[kParentIndex] * kJoint + kAmount];
    }
}
} // namespace wet

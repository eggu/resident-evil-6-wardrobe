// A costume's part data (Wardrobe\_parts\<Character>\<Costume>\parts.ini, tools/re6_parts.py) and the panel's state of
// each part, as RE5 Wardrobe keeps them. Pure: tests/test_part_data.cpp.
//
// parts.ini: [part name]
//   Default=r,g,b                                 the color the panel starts with
//   Texture=<game path> [<mask file> [<label>]]   one per texture; no mask: the whole texture, else its texels of that
//                                                 label (1 when not given); the mask is a file beside parts.ini
//   Group=<part name>                             a member of a group: a section with no Texture lines that sets all
//                                                 its members at once; a member's own saved state wins over the group's.
//                                                 With Hide=1 or Move= of its own it does that too, for the member that has them
//   Alias=<name>                                  the 0.2.0 Parts tab's name for it (its [Parts] lines move here)
//   Hide=1                                        the panel can hide the meshes drawn with its textures
//   Hide=head                                     the same, for those of the head's archives (a costume's own hat): by itself under an outfit
//                                                 with something of its own there (Move=), until the part's row says otherwise
//   Hide=face                                     and what is on the face (glasses, an eye patch): never by itself
//   Hide=cover                                    and one with no whole hair or face under it: only while the outfit's is seen in its place
//                                                 (of two parts of one map that can each be hidden, each hides its own label's meshes)
//   Hidden=1                                      a part that can be hidden starts hidden, until its row says otherwise (a group's: its members)
//   Move=x,y,z                                    and this one move them (a hat): the point they turn and grow round, cm
//   Fit=<Character[.Costume]> <up,ahead,tilt,size>  where they sit on that wearer (none: where they were made)
// The panel's state, [Parts <Character>/<Costume>] <part name> = on|off r,g,b [opacity%] [at=up,ahead,tilt,size] [hide].
// A costume mod's modinfo.ini can bring such a row (Part.<name>=, as in a saved preset): the part's state while it has none.
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

struct PartTexture {
    std::string path, mask;
    int label = 1;
};
// How far a part that can be moved is off its place: cm up and ahead, degrees tilted back, percent of its size.
struct PartPlace {
    float up = 0, ahead = 0, tilt = 0, size = 100;
    bool none() const { return up == 0 && ahead == 0 && tilt == 0 && size == 100; }
};
static const float kPlaceShift = 3, kPlaceTilt = 15, kPlaceSize = 10; // what the panel offers, both ways
static const float kPlaceFar = 300, kFitShift = 50, kFitSize = 500; // more than these in a parts.ini is a slip: that line is not taken (cm, cm, %)
struct PartDef {
    std::string name, group, alias;
    std::vector<PartTexture> textures;
    float color[3] = {0.5f, 0.5f, 0.5f};
    bool hideable = false; // Hide=1: the panel can hide the meshes drawn with its textures (Sherry Monitor's top)
    bool onHead = false;   // Hide=head, face or cover: its meshes are the head archives', not the body's
    bool stays = false;    // Hide=face: under an outfit's hat too
    bool covers = false;   // Hide=cover (parts.h hidden_maps)
    bool away = false;     // hidden until its row says otherwise: an outfit has something in its place (outfit_parts), or Hidden=1
    bool movable = false;  // Move=: and move them
    float pivot[3] = {0, 0, 0};
    std::string start; // the row the worn mod brings (start_parts), empty: none
    std::vector<std::pair<std::string, PartPlace>> fits; // Fit=: "Helena" or "Helena.Usa" -> its place on her
};
static const char *const kSkinGroup = "skin"; // RE5: the skin parts, shown only while the costume is the game's own

inline std::string part_trim(const std::string &s) {
    size_t a = 0, b = s.size();
    while (a < b && isspace((unsigned char)s[a]))
        a++;
    while (b > a && isspace((unsigned char)s[b - 1]))
        b--;
    return s.substr(a, b - a);
}
inline std::vector<std::string> split_words(const std::string &s) {
    std::vector<std::string> out;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && isspace((unsigned char)s[i]))
            i++;
        size_t start = i;
        while (i < s.size() && !isspace((unsigned char)s[i]))
            i++;
        if (i > start)
            out.push_back(s.substr(start, i - start));
    }
    return out;
}
// "r,g,b" (0..255) as a color 0..1; false for anything else.
inline bool parse_rgb255(const char *text, float rgb[3]) {
    int v[3];
    char tail;
    if (sscanf(text, "%d,%d,%d%c", &v[0], &v[1], &v[2], &tail) != 3)
        return false;
    for (int i = 0; i < 3; i++)
        rgb[i] = (v[i] < 0 ? 0 : v[i] > 255 ? 255 : v[i]) / 255.0f;
    return true;
}
inline std::string format_rgb255(const float rgb[3]) {
    char text[32];
    snprintf(text, sizeof text, "%d,%d,%d", (int)(rgb[0] * 255 + 0.5f), (int)(rgb[1] * 255 + 0.5f), (int)(rgb[2] * 255 + 0.5f));
    return text;
}
inline bool part_place_parse(const char *text, PartPlace &p) {
    float v[4];
    char tail;
    if (sscanf(text, "%f,%f,%f,%f%c", &v[0], &v[1], &v[2], &v[3], &tail) != 4 || !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) || !std::isfinite(v[3]))
        return false;
    p.up = v[0], p.ahead = v[1], p.tilt = v[2], p.size = v[3];
    return true;
}
inline std::string part_place_format(const PartPlace &p) {
    char text[64];
    snprintf(text, sizeof text, "%g,%g,%g,%g", p.up, p.ahead, p.tilt, p.size);
    return text;
}
inline std::vector<PartDef> parts_parse(const std::string &text) {
    std::vector<PartDef> out;
    for (size_t pos = 0; pos < text.size();) {
        size_t end = text.find('\n', pos);
        end = end == std::string::npos ? text.size() : end;
        std::string line = part_trim(text.substr(pos, end - pos));
        pos = end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
        if (line[0] == '[') {
            size_t close = line.find(']');
            PartDef p;
            p.name = part_trim(line.substr(1, close == std::string::npos ? std::string::npos : close - 1));
            if (!p.name.empty())
                out.push_back(p);
            continue;
        }
        size_t eq = line.find('=');
        if (out.empty() || eq == std::string::npos)
            continue;
        std::string key = part_trim(line.substr(0, eq)), value = part_trim(line.substr(eq + 1));
        for (char &c : key)
            c = (char)tolower((unsigned char)c);
        if (key == "texture") {
            std::vector<std::string> words = split_words(value);
            if (words.empty())
                continue;
            PartTexture t;
            t.path = words[0];
            if (words.size() > 1)
                t.mask = words[1];
            if (words.size() > 2)
                t.label = atoi(words[2].c_str());
            if (!t.mask.empty() && (t.label < 1 || t.label > 255 || t.mask.find_first_of("\\/:") != std::string::npos))
                continue; // a mask is a file beside parts.ini, nothing else
            out.back().textures.push_back(t);
        } else if (key == "default")
            parse_rgb255(value.c_str(), out.back().color);
        else if (key == "group")
            out.back().group = value;
        else if (key == "alias")
            out.back().alias = value;
        else if (key == "hide")
            out.back().covers = value == "cover", out.back().stays = value == "face", out.back().onHead = value == "head" || out.back().stays || out.back().covers,
            out.back().hideable = value == "1" || (out.back().onHead && !out.back().covers);
        else if (key == "hidden")
            out.back().away = value == "1";
        else if (key == "move") {
            float *v = out.back().pivot;
            char tail;
            out.back().movable = sscanf(value.c_str(), "%f,%f,%f%c", &v[0], &v[1], &v[2], &tail) == 3 && std::fabs(v[0]) <= kPlaceFar && std::fabs(v[1]) <= kPlaceFar && std::fabs(v[2]) <= kPlaceFar;
        } else if (key == "fit") {
            std::vector<std::string> words = split_words(value);
            PartPlace p;
            if (words.size() == 2 && words[1].back() == '%')
                words[1].pop_back();
            if (words.size() == 2 && part_place_parse(words[1].c_str(), p) && std::fabs(p.up) <= kFitShift && std::fabs(p.ahead) <= kFitShift && std::fabs(p.tilt) <= 180 && p.size > 0 && p.size <= kFitSize)
                out.back().fits.emplace_back(words[0], p);
        }
    }
    for (PartDef &d : out) // Hidden= is of parts that can be hidden, and a group's row stands for its members
        d.away = d.hideable && (d.away || std::any_of(out.begin(), out.end(), [&](const PartDef &g) { return g.away && g.hideable && g.textures.empty() && g.name == d.group; }));
    return out;
}
// An outfit's parts (parts.cpp part_defs): the receiver's and the donor's merged by name (their textures together),
// the donor's masks under `donorMasks` (its folder from the receiver's), each kept when one of its textures is in
// `worn` (lower-case paths of the archives worn: the receiver's head, the donor's body), then as parts_shown keeps them.
// What the receiver has on the head goes when the donor brings something for it; the donor's own is not worn at all.
inline std::vector<PartDef> parts_shown(const std::vector<PartDef> &defs);
inline std::string part_low(std::string path) {
    for (char &c : path)
        c = (char)tolower((unsigned char)c);
    return path;
}
inline bool part_worn(const PartTexture &t, const std::set<std::string> &worn) { return worn.count(part_low(t.path)) > 0; }
inline std::vector<PartDef> outfit_parts(const std::vector<PartDef> &own, const std::vector<PartDef> &donor, const std::string &donorMasks,
                                         const std::set<std::string> &worn) {
    std::vector<PartDef> all;
    const bool crowned = std::any_of(donor.begin(), donor.end(), [](const PartDef &q) { return q.movable; });
    auto named = [&](const std::string &name) { return std::any_of(donor.begin(), donor.end(), [&](const PartDef &q) { return q.name == name && !q.onHead; }); };
    std::set<std::string> hats; // the maps of what the receiver has on the head: her body's meshes of them are not worn
    for (const PartDef &p : own)
        for (const PartTexture &t : p.textures)
            if (p.onHead)
                hats.insert(part_low(t.path));
    for (int side = 0; side < 2; side++)
        for (PartDef p : side ? donor : own) {
            if (side && p.onHead)
                continue;
            if (!side && p.onHead) {
                p.hideable = p.hideable || crowned, p.away = p.away || (crowned && !p.stays);
                p.name = named(p.name) ? "costume " + p.name : p.name;
            } else if (!side && !p.textures.empty()) {
                p.textures.erase(std::remove_if(p.textures.begin(), p.textures.end(), [&](const PartTexture &t) { return hats.count(part_low(t.path)) > 0; }), p.textures.end());
                if (p.textures.empty())
                    continue;
            }
            auto on = [&](const PartDef &m) { return std::any_of(m.textures.begin(), m.textures.end(), [&](const PartTexture &t) { return part_worn(t, worn); }); };
            if (!side && !on(p) && std::none_of(own.begin(), own.end(), [&](const PartDef &m) { return p.textures.empty() && m.group == p.name && on(m); }))
                continue; // not worn now, nor any member of it: a donor's part of its name starts with its own color
            for (PartTexture &t : p.textures)
                t.mask = side && !t.mask.empty() ? donorMasks + t.mask : t.mask;
            auto same = std::find_if(all.begin(), all.end(), [&](const PartDef &q) { return q.name == p.name; });
            if (same != all.end()) {
                same->textures.insert(same->textures.end(), p.textures.begin(), p.textures.end());
                same->hideable = same->hideable || p.hideable, same->away = same->away || p.away;
                same->group = p.group.empty() ? same->group : p.group;
                if (p.movable)
                    same->movable = true, std::copy(p.pivot, p.pivot + 3, same->pivot), same->fits = p.fits;
            }
            else
                all.push_back(p);
        }
    std::vector<PartDef> kept;
    for (const PartDef &p : all) {
        bool on = p.textures.empty(); // a group's own row: parts_shown keeps it when a member stays
        for (const PartTexture &t : p.textures)
            on = on || part_worn(t, worn);
        if (on)
            kept.push_back(p);
    }
    return parts_shown(kept);
}
// The parts the panel shows: those with textures, and the groups at least one of them names (in file order); a
// repeated name keeps its first section.
inline std::vector<PartDef> parts_shown(const std::vector<PartDef> &defs) {
    std::vector<PartDef> out;
    for (const PartDef &d : defs) {
        bool named = false, seen = false;
        for (const PartDef &m : defs)
            named = named || (!m.textures.empty() && m.group == d.name);
        for (const PartDef &o : out)
            seen = seen || o.name == d.name;
        if (!seen && (!d.textures.empty() || named))
            out.push_back(d);
    }
    return out;
}

// ---- The panel's order ----
// What kind of thing a part is, told from its name, so that the panel shows the parts of a kind together.
enum PartKind { kClothes, kHeadwear, kTrims, kMetal, kGear, kShoes, kUnderwear, kBody, kPartKinds };
static const char *const kPartKindNames[kPartKinds] = {"Clothes", "Headwear", "Trims", "Metal and gems", "Gear", "Shoes and gloves", "Underwear and tights", "Body"};
inline PartKind part_kind(const std::string &name) {
    static const struct {
        const char *start; // of a word of the name; the first word known decides ("jacket body": clothes)
        PartKind kind;
    } known[] = {
        {"hat", kHeadwear}, {"cape", kClothes}, {"cap", kHeadwear}, {"headband", kHeadwear}, {"kasa", kHeadwear}, {"crown", kHeadwear}, {"antler", kHeadwear},
        {"bun", kHeadwear}, {"ear", kHeadwear}, {"glasses", kHeadwear}, {"sunglasses", kHeadwear},
        {"jacket", kClothes}, {"bodysuit", kClothes}, {"dress", kClothes}, {"armor", kGear},
        {"trim", kTrims}, {"edge", kTrims}, {"cord", kTrims}, {"lace", kTrims}, {"cross", kTrims}, {"flower", kTrims}, {"feather", kTrims}, {"rose", kTrims}, {"white", kTrims},
        {"logo", kTrims}, {"emblem", kTrims}, {"patch", kTrims}, {"neckline", kTrims}, {"garter", kTrims}, {"ribbon", kTrims}, {"band", kTrims},
        {"gold", kMetal}, {"silver", kMetal}, {"metal", kMetal}, {"gem", kMetal}, {"light", kMetal}, {"glass", kMetal}, {"plate", kMetal}, {"necklace", kMetal}, {"pearl", kMetal}, {"stud", kMetal}, {"accessor", kMetal},
        {"gear", kGear}, {"equipment", kGear}, {"holster", kGear}, {"strap", kGear}, {"harness", kGear}, {"belt", kGear}, {"pouch", kGear}, {"gun", kGear},
        {"knife", kGear}, {"katana", kGear}, {"sword", kGear}, {"soubi", kGear}, {"goods", kGear},
        {"shoe", kShoes}, {"boot", kShoes}, {"heel", kShoes}, {"sock", kShoes}, {"footwear", kShoes}, {"sandal", kShoes}, {"glove", kShoes},
        {"bracelet", kMetal}, {"bra", kUnderwear}, {"brief", kUnderwear}, {"tights", kUnderwear},
        {"skin", kBody}, {"body", kBody}, {"eye", kBody}, {"hair", kBody}, {"face", kBody}, {"head", kBody}, {"hand", kBody}, {"leg", kBody}, {"arm", kBody},
        {"beard", kBody}, {"tear", kBody},
    };
    if (name == "arm bands")
        return kTrims;
    if (name.compare(0, 5, "hair ") == 0 || name == "eye patch") // what is worn in the hair, not the hair
        return kHeadwear;
    for (const std::string &word : split_words(name))
        for (const auto &k : known)
            if (word.compare(0, strlen(k.start), k.start) == 0)
                return k.kind;
    return kClothes;
}

// ---- The panel's state ----
inline std::string parts_section(const std::string &character, const std::string &costume) { return "Parts " + character + "/" + costume; }
inline bool part_state_parse(const char *text, bool &on, float rgb[3], float *opacity = nullptr, bool *hidden = nullptr, PartPlace *place = nullptr) {
    std::vector<std::string> words = split_words(text);
    bool hide = words.size() > 2 && words.back() == "hide"; // a trailing word: the part's meshes hidden
    if (hide)
        words.pop_back();
    PartPlace at;
    if (words.size() > 2 && words.back().compare(0, 3, "at=") == 0) { // and before it: where they are moved to
        if (!part_place_parse(words.back().c_str() + 3, at))
            return false;
        at.up = std::clamp(at.up, -kPlaceShift, kPlaceShift), at.ahead = std::clamp(at.ahead, -kPlaceShift, kPlaceShift);
        at.tilt = std::clamp(at.tilt, -kPlaceTilt, kPlaceTilt), at.size = std::clamp(at.size, 100 - kPlaceSize, 100 + kPlaceSize);
        words.pop_back();
    }
    if (words.size() < 2 || words.size() > 3 || (words[0] != "on" && words[0] != "off") || !parse_rgb255(words[1].c_str(), rgb))
        return false;
    int percent = 100;
    char tail;
    if (words.size() == 3 && (sscanf(words[2].c_str(), "%d%c", &percent, &tail) != 1 || percent < 0 || percent > 100))
        return false;
    on = words[0] == "on";
    if (opacity)
        *opacity = percent / 100.0f;
    if (hidden)
        *hidden = hide;
    if (place)
        *place = at;
    return true;
}
inline std::string part_state_format(bool on, const float rgb[3], float opacity = 1, bool hidden = false, const PartPlace &place = PartPlace()) {
    int percent = (int)(opacity * 100 + 0.5f);
    return std::string(on ? "on " : "off ") + format_rgb255(rgb) + (percent < 100 ? " " + std::to_string(percent < 0 ? 0 : percent) : "") + (place.none() ? "" : " at=" + part_place_format(place)) +
           (hidden ? " hide" : "");
}
// A 0.2.0 [Parts] line, "Character.Costume.Part" = "r,g,b": its section and state; the part is renamed to the data's
// part whose Alias (or name) matches, ignoring case and '_' against ' '. False when it does not read.
inline bool part_line_migrate(const std::string &key, const std::string &value, std::string &character, std::string &costume,
                              std::string &part, std::string &state) {
    size_t a = key.find('.'), b = a == std::string::npos ? a : key.find('.', a + 1);
    float rgb[3];
    if (b == std::string::npos || b + 1 >= key.size() || !parse_rgb255(value.c_str(), rgb))
        return false;
    character = key.substr(0, a), costume = key.substr(a + 1, b - a - 1), part = key.substr(b + 1);
    state = part_state_format(true, rgb);
    return true;
}
inline bool part_name_matches(const PartDef &d, const std::string &old) {
    auto norm = [](std::string s) {
        for (char &c : s)
            c = c == '_' ? ' ' : (char)tolower((unsigned char)c);
        return s;
    };
    return norm(d.alias) == norm(old) || norm(d.name) == norm(old);
}

// ---- What a texture shows ----
// A part's state in the panel.
struct PartState {
    bool on = false;
    float rgb[3] = {0.5f, 0.5f, 0.5f}, opacity = 1;
    bool hidden = false; // a hideable part's meshes not drawn
    PartPlace place;     // a movable one's moved, from where they sit on the wearer
};
// Where a part goes on a wearer ("Helena.Usa"): her own Fit, else her character's, and the panel's place on top of it.
inline PartPlace part_place(const PartDef &d, const PartState &s, const std::string &wearer) {
    PartPlace fit, out;
    if (!d.movable)
        return out;
    for (const std::string &name : {wearer.substr(0, wearer.find('.')), wearer})
        for (const auto &f : d.fits)
            fit = f.first == name ? f.second : fit;
    out.up = fit.up + s.place.up, out.ahead = fit.ahead + s.place.ahead, out.tilt = fit.tilt + s.place.tilt, out.size = fit.size * s.place.size / 100;
    return out;
}
// A part's state with no row: as the worn mod has it, else off, at its default color, and drawn unless an outfit has something in its place.
inline PartState part_default(const PartDef &d) {
    PartState s, own;
    std::copy(d.color, d.color + 3, s.rgb);
    s.hidden = d.away;
    if (d.start.empty() || !part_state_parse(d.start.c_str(), own.on, own.rgb, &own.opacity, &own.hidden, &own.place))
        return s;
    own.hidden = own.hidden && d.hideable;
    own.place = d.movable ? own.place : PartPlace();
    return own;
}
// Whether a part looks other than that; a color it does not show is no change.
inline bool part_changed(const PartDef &d, const PartState &now) {
    PartState own = part_default(d);
    if (!own.on && !now.on)
        std::copy(now.rgb, now.rgb + 3, own.rgb), own.opacity = now.opacity;
    return part_state_format(now.on, now.rgb, now.opacity, now.hidden, now.place) != part_state_format(own.on, own.rgb, own.opacity, own.hidden, own.place);
}
// The rows a mod brings (part name, row) onto its parts; a group's row stands for its members, as the player's does.
inline void start_parts(std::vector<PartDef> &defs, const std::vector<std::pair<std::string, std::string>> &rows) {
    for (PartDef &d : defs)
        for (const std::string &name : {d.group, d.name})
            for (const auto &r : rows)
                if (!name.empty() && part_low(r.first) == part_low(name))
                    d.start = r.second;
}
// The states from a costume's INI rows (name, value): a part's own row, else its group's (RE5's rule), else part_default.
// `hair`: the row a worn mod brings for the wearer's hair, while she has none.
static const char *const kHairPart = "hair";
inline std::vector<PartState> part_states_from(const std::vector<PartDef> &defs, const std::vector<std::pair<std::string, std::string>> &rows, const std::string &hair = {}) {
    auto row = [&](const std::string &name) -> const std::string * {
        for (const auto &r : rows)
            if (r.first == name)
                return &r.second;
        return nullptr;
    };
    std::vector<PartState> out;
    for (const PartDef &d : defs) {
        PartState s = part_default(d);
        const std::string *text = row(d.name);
        if (!text && !d.group.empty())
            text = row(d.group);
        if (!text && !hair.empty() && d.name == kHairPart)
            text = &hair;
        if (text && !part_state_parse(text->c_str(), s.on, s.rgb, &s.opacity, &s.hidden, &s.place))
            s = part_default(d);
        s.hidden = (text == &hair ? part_default(d).hidden : s.hidden) && d.hideable; // that row is only of its color
        s.place = d.movable ? s.place : PartPlace();
        out.push_back(s);
    }
    return out;
}
// The states of a costume of which nothing is worn but its hair: a cutscene's face, of the one worn (`from`, its states `now`),
// takes its hair from it. Empty: the worn one's hair has no color, or this one has no such part.
inline std::vector<PartState> hair_states(const std::vector<PartDef> &from, const std::vector<PartState> &now, const std::vector<PartDef> &to) {
    std::vector<PartState> out(to.size());
    bool any = false;
    for (size_t i = 0; i < from.size() && i < now.size(); i++)
        for (size_t k = 0; k < to.size(); k++)
            if (from[i].name == kHairPart && to[k].name == kHairPart && now[i].on && now[i].opacity > 0)
                out[k] = now[i], out[k].hidden = false, out[k].place = PartPlace(), any = true;
    return any ? out : std::vector<PartState>();
}
// The row a reset leaves for a part: none (empty), or its default's while its group has a row, which would otherwise
// stand for it again.
inline std::string part_reset_row(const PartDef &d, const std::vector<std::pair<std::string, std::string>> &rows) {
    const PartState s = part_default(d);
    for (const auto &r : rows)
        if (!d.group.empty() && r.first == d.group)
            return part_state_format(s.on, s.rgb, s.opacity, s.hidden, s.place);
    return {};
}
// The layers a texture gets from the parts that use it, in data order: a part that is on with some opacity.
struct PartUse {
    std::string mask;
    int label = 1;
    float rgb[3];
    float opacity;
    float base; // the part's mean lightness (its Default color)
};
inline std::vector<PartUse> texture_uses(const std::vector<PartDef> &defs, const std::vector<PartState> &states, const std::string &path,
                                         bool withSkin) {
    std::vector<PartUse> out;
    for (size_t i = 0; i < defs.size() && i < states.size(); i++) {
        const PartState &s = states[i];
        if (!s.on || s.opacity <= 0 || (!withSkin && (defs[i].group == kSkinGroup || defs[i].name == kSkinGroup)))
            continue;
        for (const PartTexture &t : defs[i].textures) {
            if (t.path.size() != path.size())
                continue;
            bool same = true;
            for (size_t k = 0; k < path.size() && same; k++)
                same = tolower((unsigned char)t.path[k]) == tolower((unsigned char)path[k]);
            if (same)
                out.push_back(PartUse{t.mask, t.label, {s.rgb[0], s.rgb[1], s.rgb[2]}, s.opacity,
                                      defs[i].color[0] * 0.3f + defs[i].color[1] * 0.59f + defs[i].color[2] * 0.11f});
        }
    }
    return out;
}

// A costume's part data (Wardrobe\_parts\<Character>\<Costume>\parts.ini, tools/re6_parts.py) and the panel's state of
// each part, as RE5 Wardrobe keeps them. Pure: tests/test_part_data.cpp.
//
// parts.ini: [part name]
//   Default=r,g,b                                 the color the panel starts with
//   Texture=<game path> [<mask file> [<label>]]   one per texture; no mask: the whole texture, else its texels of that
//                                                 label (1 when not given); the mask is a file beside parts.ini
//   Group=<part name>                             a member of a group: a section with no Texture lines that sets all
//                                                 its members at once; a member's own saved state wins over the group's
//   Alias=<name>                                  the 0.2.0 Parts tab's name for it (its [Parts] lines move here)
// The panel's state, [Parts <Character>/<Costume>] <part name> = on|off r,g,b [opacity%].
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

struct PartTexture {
    std::string path, mask;
    int label = 1;
};
struct PartDef {
    std::string name, group, alias;
    std::vector<PartTexture> textures;
    float color[3] = {0.5f, 0.5f, 0.5f};
    bool hideable = false; // Hide=1: the panel can hide the meshes drawn with its textures (Sherry Monitor's top)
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
            out.back().hideable = value == "1";
    }
    return out;
}
// An outfit's parts (parts.cpp part_defs): the receiver's and the donor's merged by name (their textures together),
// the donor's masks under `donorMasks` (its folder from the receiver's), each kept when one of its textures is in
// `worn` (lower-case paths of the archives worn: the receiver's head, the donor's body), then as parts_shown keeps them.
inline std::vector<PartDef> parts_shown(const std::vector<PartDef> &defs);
inline bool part_worn(const PartTexture &t, const std::set<std::string> &worn) {
    std::string low = t.path;
    for (char &c : low)
        c = (char)tolower((unsigned char)c);
    return worn.count(low) > 0;
}
inline std::vector<PartDef> outfit_parts(const std::vector<PartDef> &own, const std::vector<PartDef> &donor, const std::string &donorMasks,
                                         const std::set<std::string> &worn) {
    std::vector<PartDef> all;
    for (int side = 0; side < 2; side++)
        for (PartDef p : side ? donor : own) {
            if (!side && !p.textures.empty() && std::none_of(p.textures.begin(), p.textures.end(), [&](const PartTexture &t) { return part_worn(t, worn); }))
                continue; // not worn now: a donor's part of its name starts with its own color
            for (PartTexture &t : p.textures)
                t.mask = side && !t.mask.empty() ? donorMasks + t.mask : t.mask;
            auto same = std::find_if(all.begin(), all.end(), [&](const PartDef &q) { return q.name == p.name; });
            if (same != all.end()) {
                same->textures.insert(same->textures.end(), p.textures.begin(), p.textures.end());
                same->hideable = same->hideable || p.hideable;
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

// ---- The panel's state ----
inline std::string parts_section(const std::string &character, const std::string &costume) { return "Parts " + character + "/" + costume; }
inline bool part_state_parse(const char *text, bool &on, float rgb[3], float *opacity = nullptr, bool *hidden = nullptr) {
    std::vector<std::string> words = split_words(text);
    bool hide = words.size() > 2 && words.back() == "hide"; // a trailing word: the part's meshes hidden
    if (hide)
        words.pop_back();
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
    return true;
}
inline std::string part_state_format(bool on, const float rgb[3], float opacity = 1, bool hidden = false) {
    int percent = (int)(opacity * 100 + 0.5f);
    return std::string(on ? "on " : "off ") + format_rgb255(rgb) + (percent < 100 ? " " + std::to_string(percent < 0 ? 0 : percent) : "") + (hidden ? " hide" : "");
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
};
// The states from a costume's INI rows (name, value): a part's own row, else its group's (RE5's rule), else off at its
// default color.
inline std::vector<PartState> part_states_from(const std::vector<PartDef> &defs, const std::vector<std::pair<std::string, std::string>> &rows) {
    auto row = [&](const std::string &name) -> const std::string * {
        for (const auto &r : rows)
            if (r.first == name)
                return &r.second;
        return nullptr;
    };
    std::vector<PartState> out;
    for (const PartDef &d : defs) {
        PartState s;
        for (int i = 0; i < 3; i++)
            s.rgb[i] = d.color[i];
        const std::string *text = row(d.name);
        if (!text && !d.group.empty())
            text = row(d.group);
        if (text && !part_state_parse(text->c_str(), s.on, s.rgb, &s.opacity, &s.hidden))
            s = PartState(), s.rgb[0] = d.color[0], s.rgb[1] = d.color[1], s.rgb[2] = d.color[2];
        s.hidden = s.hidden && d.hideable;
        out.push_back(s);
    }
    return out;
}
// The row a reset leaves for a part: none (empty), or "off <default>" while its group has a row, which would otherwise
// stand for it again.
inline std::string part_reset_row(const PartDef &d, const std::vector<std::pair<std::string, std::string>> &rows) {
    for (const auto &r : rows)
        if (!d.group.empty() && r.first == d.group)
            return part_state_format(false, d.color);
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

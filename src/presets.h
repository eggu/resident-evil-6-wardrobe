// A costume's named presets (Wardrobe\_presets\<Character>\<Costume>.ini, one section each): every choice made for
// the costume. Its Parts and Tint rows as the INI keeps them, in RE5 Wardrobe's format (Format=2, Part.<name>=,
// Tint.<texture>=) and clipboard envelope, its stockings (Stocking=, the [Stockings] row: stockings.h), and its mod,
// outfit, figure, briefs and wear (Mod=, Outfit=, Figure=, Briefs=, Wear=: the INI values, or original / own / plain / own / game). A preset
// without one of those (an older one, a sample) leaves it as it is. An RE5 preset's Stockings= (RE5's own spec) and
// Glasses= are read and dropped. Pure: tests/test_part_data.cpp.
#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "outfit.h"
#include "part_data.h"
#include "stockings.h"
#include "tints.h"

struct PresetSnapshot {
    std::vector<std::string> parts, tints; // "name=value" lines of [Parts ...] and [Tint ...]
    std::string stocking;                  // the [Stockings] row, empty: none
    std::optional<std::string> mod, outfit, figure, briefs, wear; // unset: not in the preset (left as it is)
};
static const char *const kPresetModOriginal = "original", *const kPresetOwnOutfit = "own", *const kPresetPlainFigure = "plain", *const kPresetOwnBriefs = "own",
                         *const kPresetGameWear = "game";
// Whether the costume (now) looks other than the preset (saved): the choices the preset lacks do not count.
inline bool preset_differs(const PresetSnapshot &saved, const PresetSnapshot &now) {
    auto other = [](const std::optional<std::string> &a, const std::optional<std::string> &b) { return a && a != b; };
    return saved.parts != now.parts || saved.tints != now.tints || saved.stocking != now.stocking || other(saved.mod, now.mod) ||
           other(saved.outfit, now.outfit) || other(saved.figure, now.figure) || other(saved.briefs, now.briefs) || other(saved.wear, now.wear);
}
inline bool preset_decode(const std::vector<std::string> &lines, PresetSnapshot &out) {
    out = {};
    bool format = false;
    for (const auto &line : lines) {
        std::string key, value;
        if (!ini_pair(line, key, value))
            return false;
        float rgb[3], color[3], brightness, opacity;
        bool on;
        if (key == "Format") {
            if (value != "2")
                return false;
            format = true;
        } else if (key == "Stockings" || key == "Glasses") { // an RE5 preset's: nothing to do in RE6
            continue;
        } else if (key == "Mod" || key == "Outfit" || key == "Figure" || key == "Briefs" || key == "Wear") { // checked when applied
            if (value.empty())
                return false;
            (key == "Mod" ? out.mod : key == "Outfit" ? out.outfit : key == "Figure" ? out.figure : key == "Briefs" ? out.briefs : out.wear) = value;
        } else if (key == "Stocking") {
            StockingLook look;
            if (!stocking_parse(value, look))
                return false;
            out.stocking = value;
        }
        else if (key.compare(0, 5, "Part.") == 0 && key.size() > 5 && part_state_parse(value.c_str(), on, rgb, &opacity))
            out.parts.push_back(key.substr(5) + "=" + value);
        else if (key.compare(0, 5, "Tint.") == 0 && key.size() > 5 && tint_controls_parse(value, color, brightness, rgb, &opacity))
            out.tints.push_back(key.substr(5) + "=" + value);
        else
            return false;
    }
    return format;
}
inline std::vector<std::string> preset_encode(const PresetSnapshot &s) {
    std::vector<std::string> lines = {"Format=2"};
    for (auto [key, value] : {std::pair{"Mod", &s.mod}, {"Outfit", &s.outfit}, {"Figure", &s.figure}, {"Briefs", &s.briefs}, {"Wear", &s.wear}})
        if (*value)
            lines.push_back(std::string(key) + "=" + **value);
    for (const auto &v : s.parts)
        lines.push_back("Part." + v);
    for (const auto &v : s.tints)
        lines.push_back("Tint." + v);
    if (!s.stocking.empty())
        lines.push_back("Stocking=" + s.stocking);
    return lines;
}
// A look saved on one costume (from) as another of the same character (to) wears it: "own" clothes are those of `from`,
// so they become an outfit there, and an outfit of `to` becomes its own. A mod with a body for `to` too is worn as its own
// version. The other way round it is the same rule (Save on a shared preset). `hasBody(mod, costume)`: installed, with that body.
template <typename HasBody> inline PresetSnapshot preset_worn_on(PresetSnapshot s, int character, uint8_t from, uint8_t to, HasBody hasBody) {
    if (from == to || (!s.mod && !s.outfit)) // without clothes of its own (an older preset): over what is worn
        return s;
    std::string mod = s.mod.value_or(kPresetModOriginal), outfit = s.outfit.value_or(kPresetOwnOutfit);
    if (outfit == kPresetOwnOutfit && mod == kModShuffle) // each costume shuffles its own mods
        return s;
    if (outfit == kPresetOwnOutfit)
        outfit = outfit_format(character, from) + (mod == kPresetModOriginal ? "" : "@" + mod);
    s.mod = kPresetModOriginal, s.outfit = outfit;
    int donor;
    uint8_t costume;
    const std::string worn = outfit_mod_of(outfit);
    if (outfit_parse(outfit, donor, costume) && donor == character && (worn.empty() ? costume == to : hasBody(worn, to)))
        s.mod = worn.empty() ? kPresetModOriginal : worn, s.outfit = kPresetOwnOutfit;
    return s;
}
// A name for a section of the presets file and an entry of the combo.
inline bool preset_name_valid(const std::string &name) {
    return !name.empty() && name[0] != ' ' && name[0] != '(' && name.size() < 64 && name.find_first_of("[]=\r\n") == std::string::npos;
}
// "(shuffle)": another preset at every load of the costume (RE5); shown in the list, kept in [Preset] like a name.
static const char *const kPresetShuffle = "(shuffle)";
// A load since the last look (CostumeLoads): draw. The first look only takes the count (the INI has the last game's draw),
// and so does the open figure loaded again to show a change made in the panel (reload): the look chosen there stays.
inline bool preset_shuffle_due(bool seen, unsigned before, unsigned now, bool reload) { return seen && now != before && !reload; }
// "Random": one of the presets, never the one shown now when there are two or more; empty without presets.
inline std::string preset_random(const std::vector<std::string> &list, const std::string &shown, unsigned draw) {
    if (list.empty())
        return "";
    size_t now = std::find(list.begin(), list.end(), shown) - list.begin();
    if (list.size() == 1)
        return list[0];
    size_t pick = draw % (list.size() - (now < list.size() ? 1 : 0));
    return list[now < list.size() && pick >= now ? pick + 1 : pick];
}
// Clipboard envelope around the same settings used by saved presets.
inline constexpr std::string_view kPresetShareHeader = "RE6 Wardrobe preset 1";
inline constexpr size_t kPresetShareLimit = 65536;
struct SharedPreset {
    std::string costume, name;
    PresetSnapshot look;
};
inline std::string preset_share_encode(const SharedPreset &preset) {
    std::string text = std::string(kPresetShareHeader) + "\nCostume=" + preset.costume + "\nName=" + preset.name + "\n";
    for (const auto &line : preset_encode(preset.look))
        text += line + "\n";
    return text;
}
inline bool preset_share_decode(std::string_view text, SharedPreset &out) {
    if (text.size() > kPresetShareLimit)
        return false;
    auto next = [&]() {
        size_t end = text.find('\n');
        auto line = text.substr(0, end);
        text.remove_prefix(end == text.npos ? text.size() : end + 1);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        return line;
    };
    if (next() != kPresetShareHeader)
        return false;
    auto costume = next(), name = next();
    if (costume.substr(0, 8) != "Costume=" || costume.size() == 8 || name.substr(0, 5) != "Name=")
        return false;
    SharedPreset parsed;
    parsed.costume = std::string(costume.substr(8));
    parsed.name = std::string(name.substr(5));
    auto printable = [](std::string_view line) { return std::none_of(line.begin(), line.end(), [](unsigned char c) { return c < 32 || c == 127; }); };
    if (!printable(parsed.costume) || !printable(parsed.name) || !preset_name_valid(parsed.name) || parsed.name.back() == ' ')
        return false;
    std::vector<std::string> lines;
    size_t sectionSize = 1;
    while (!text.empty()) {
        auto line = next();
        if (!printable(line))
            return false;
        // Part and Tint keys become INI rows in the active settings: no section or comment starts.
        if ((line.substr(0, 5) == "Part." || line.substr(0, 5) == "Tint.") && (line.size() <= 5 || std::string_view(" [;#").find(line[5]) != std::string_view::npos))
            return false;
        sectionSize += line.size() + 1;
        if (sectionSize > 32766)
            return false;
        lines.emplace_back(line);
    }
    if (!preset_decode(lines, parsed.look))
        return false;
    out = std::move(parsed);
    return true;
}

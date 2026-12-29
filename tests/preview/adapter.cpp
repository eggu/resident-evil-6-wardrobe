// Stand-ins for what the game side gives the Wardrobe panel, for common/imgui-panel-preview:
//   preview.sh <this mod> [--shot]
// Seeded like a play session: Helena's Extra 1 chosen and wearing Sherry's Extra 1 body with a camisole body stocking,
// a figure shape, and two Helena figures. The settings live in a map (no INI file); the part and stocking data are the
// repo's own (data/Wardrobe/_parts, _stockings_lib).
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include "figure.h"
#include "imgui.h"
#include "outfit.h"
#include "preview.h"
#include "briefs.h"
#include "stocking_lib.h"
#include "wardrobe.h"

const char *const kVersion = "0.12.2";

static std::map<std::string, std::map<std::string, std::string>> ini = {
    {"Story", {{"Leon", "Usa"}, {"Helena", "Omake00"}, {"Sherry", "Omake00"}, {"Ada", "A"}}},
    {"Outfit", {{"Helena.Omake00", "Sherry.Omake00"}, {"Ada.A", "Ada.B@WD-CP11 Crimson Thorn Dress"}}},
    {"Mods", {{"Helena.Usa", "WD-CP13 Scarlet Kunoichi Outfit"}, {"Helena.Debola", "(shuffle)"}, {"Ada.B", "WD-CP11 Crimson Thorn Dress"}}},
    {"Parts Helena/Omake01", {{"hair", "on 200,40,40 100"}}},
    {"Preset", {{"Helena/Omake02", "Violet night"}}},
    {"Figure", {{"Helena.Omake00", "120,95,125,110,90"}}},
    {"Figures", {{"01.Helena", "Omake00"}}},
    {"Stockings", {{"Helena/Omake00", "on 215,203,203 20 tights m=ultra+sheer p=fishnet c=249,10,10 g=0.86 st=0.80 sx=1.00 b=1 n=cami,0.40,1.70,2.00 B=sheer;;10,10,10;10,10,10;25;-1.00;1.00;0;1.00"}}},
    {"Panel", {{"Character", "Helena"}, {"Costume", "Omake00"}}}, // PREVIEW_COLUMN, PREVIEW_COSTUME: another cell (preview_draw)
};
extern int modKind, partsKind, stockingKind; // the editors' own choices: PREVIEW_KIND
static std::string read_text(const std::string &path) {
    std::ifstream f(path, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

// ---- Settings ----
void log_line(const char *) {}
bool readable(const void *p, size_t) { return p != nullptr; }
const char *panel_key_name() { return "F8"; }
static int waiting = kKeyNone;
void start_binding(int k) { waiting = k; }
int binding_key() { return waiting; }
bool binding_key_taken() { return false; }
void turn_off_key(int) {}
const char *figure_key_name(int step) { return step < 0 ? "-" : "="; }
static bool tone = true, deborah = true;
bool deborah_outfit() { return deborah; }
void set_deborah_outfit(bool on) { deborah = on; }
static int toneBrightness = 35;
bool tone_enabled() { return tone; }
void set_tone_enabled(bool on) { tone = on; }
int tone_brightness() { return toneBrightness; }
void set_tone_brightness(int p) { toneBrightness = p; }
std::wstring game_folder() { return L"/tmp/wardrobe-preview/"; }
void save_settings() {}
std::string utf8(const std::wstring &w) { return std::string(w.begin(), w.end()); }
IniRows ini_rows(const std::string &section) {
    IniRows out;
    for (const auto &kv : ini[section])
        out.push_back(kv);
    return out;
}
std::string ini_get(const std::string &section, const std::string &key) {
    auto s = ini.find(section);
    if (s == ini.end())
        return "";
    auto k = s->second.find(key);
    return k == s->second.end() ? "" : k->second;
}
void ini_put(const std::string &section, const std::string &key, const std::string *value) {
    if (value)
        ini[section][key] = *value;
    else
        ini[section].erase(key);
}
void ini_replace(const std::string &section, const IniRows &rows) {
    ini[section].clear();
    for (const auto &r : rows)
        ini[section][r.first] = r.second;
}

// ---- Costumes and the game ----
static uint8_t choice_of(int c) {
    const CostumeInfo *info = nullptr;
    std::string v = ini_get("Story", kCharacterInfo[c].key);
    for (int i = 0; i < kCharacterInfo[c].costumeCount; i++)
        if (v == kCharacterInfo[c].costumes[i].suffix)
            info = &kCharacterInfo[c].costumes[i];
    return info ? info->id : kGameDefault;
}
uint8_t story_choice(int c) { return choice_of(c); }
uint8_t saved_story_choice(int c) { return choice_of(c); }
void set_story_choice(int c, uint8_t costume) {
    const CostumeInfo *info = find_costume(c, costume);
    ini["Story"][kCharacterInfo[c].key] = info ? info->suffix : "Game";
}
bool story_shaders_ready() { return true; }
static bool approx;
bool shaders_approx() { return approx; }
int story_shaders_missing() { return getenv("PREVIEW_NO_SHADERS") ? 102 : 0; }
GameView game_view() {
    GameView v;
    v.valid = v.story = true;
    v.slots[0] = {0, 0x10}, v.slots[1] = {1, 0x10};
    for (int i = 2; i < 8; i++)
        v.slots[i] = {0xff, 0xff};
    return v;
}
std::vector<std::pair<int, uint8_t>> shown_costumes() { return {{0, 0x10}, {1, 0x10}}; }
std::string shader_rows_status() { return "on: 128 rows made"; }
std::string fallback_tone_status() { return "on"; }
void scan_mods() {}
std::vector<Variant> mod_variants() { // each dresses one costume
    static const struct { const char *name; int character; uint8_t costume; } kMods[] = {
        {"WD-CP05B Golden Cross Dress", 1, 0x00}, {"WD-CP06 Azure Phoenix Dress", 1, 0x00}, {"WD-CP11 Crimson Thorn Dress", 6, 0x01}, {"WD-CP13 Scarlet Kunoichi Outfit", 1, 0x00},
        {"WD-CP15 Ivory Rider Outfit", 1, 0x00}, {"WD-CP17 Scarlet Pilot Suit", 1, 0x00}, {"WD-CP19 Amber Trial Suit", 1, 0x02}, {"WD-NK01 Vermilion Ranger Uniform", 1, 0x02},
        {"WD-NK04 Indigo Vanguard Uniform", 1, 0x00}, {"WD-NK06 Ivory Admiral Uniform", 1, 0x00}, {"WD-NK14 Ice Rose Dress", 1, 0x10}, {"WD-NK16 Snow Express Coat", 1, 0x01}};
    std::vector<Variant> out;
    for (const auto &m : kMods) {
        Variant v;
        v.name = m.name, v.files[body_archive(m.character, m.costume)] = L"x";
        v.about = {"RE6 Wardrobe", "v1.0.0", "A black dress with gold vines, red roses and a red-lined train. Hide the boots under Parts to show the heels and legs."}, v.figure = "150,95,105,110,100", v.hair = "27,28,34";
        out.push_back(v);
    }
    return out;
}
Variant mod_variant(const std::string &name) {
    for (const Variant &v : mod_variants())
        if (v.name == name)
            return v;
    return {};
}
std::string seen_mod(int, uint8_t) { return {}; }
std::map<int, std::string> mod_choices() {
    std::map<int, std::string> out;
    for (const auto &r : ini["Mods"])
        for (int c = 0; c < kCharacters; c++)
            if (const size_t dot = r.first.find('.'); r.first.substr(0, dot) == kCharacterInfo[c].key)
                out[c << 8 | parse_choice(c, r.first.substr(dot + 1))] = r.second;
    return out;
}
std::map<int, std::string> mod_draws() { return {{1 << 8 | 2, "WD-CP19 Amber Trial Suit"}}; }
void set_mod_selection(int c, uint8_t costume, const std::string &name) {
    const std::string key = std::string(kCharacterInfo[c].key) + "." + format_choice(c, costume);
    if (name.empty())
        ini["Mods"].erase(key);
    else
        ini["Mods"][key] = name;
}
void rebuild_redirects() {}
std::vector<std::string> recent_loads() { return {"upl01helenaomake00.arc <- upl01helenaomake00.outfit.cc0cadc6.arc"}; }
unsigned costume_loads(int, uint8_t) { return 1; }
bool archives_quiet(unsigned) { return true; }
static std::set<std::string> leftOut{"original"};
std::set<std::string> shuffle_left_out(int, uint8_t) { return leftOut; }
void set_in_shuffle(int, uint8_t, const std::vector<std::string> &entries, bool on) {
    for (const std::string &e : entries)
        on ? (void)leftOut.erase(e) : (void)leftOut.insert(e);
}
std::string look_tag(int, uint8_t) { return ""; }
bool live_ready() { return true; }

// ---- Parts and stockings (the repo's data) ----
static std::map<int, std::vector<PartDef>> defs;
static std::map<int, StockingData> legs;
static stocking_lib::Ini patterns, cuts;
static const std::string kData = "data/Wardrobe/";
static std::string folder_of(int c, uint8_t costume) {
    const CostumeInfo *info = find_costume(c, costume);
    return kData + "_parts/" + kCharacterInfo[c].key + "/" + (info ? info->suffix : "") + "/";
}
static void owner(int &c, uint8_t &costume) {
    int d;
    uint8_t dc;
    if (outfit_choice(c, costume, d, dc))
        c = d, costume = dc;
}
const std::vector<PartDef> *part_defs(int c, uint8_t costume) {
    int id = c << 8 | costume;
    if (!defs.count(id))
        defs[id] = parts_shown(parts_parse(read_text(folder_of(c, costume) + "parts.ini")));
    return defs[id].empty() ? nullptr : &defs[id];
}
std::vector<PartState> part_states(int c, uint8_t costume) {
    const std::vector<PartDef> *d = part_defs(c, costume);
    const CostumeInfo *info = find_costume(c, costume);
    return d && info ? part_states_from(*d, ini_rows(parts_section(kCharacterInfo[c].key, info->suffix)), outfit_hair(c, costume)) : std::vector<PartState>();
}
std::vector<std::string> costume_textures(int c, uint8_t costume) {
    std::vector<std::string> out;
    if (const std::vector<PartDef> *d = part_defs(c, costume))
        for (const PartDef &p : *d)
            for (const PartTexture &t : p.textures)
                out.push_back(t.path);
    return out;
}
void parts_blink(int, uint8_t, const std::string &) {}
void parts_changed() {}
void parts_clear_cache() {}
static int cacheMb = 2048;
void set_cache_limit_mb(int mb) { cacheMb = mb; }
int cache_limit_mb() { return cacheMb; }
int cache_used_mb() { return 912; }
int cache_chosen_mb() { return 640; }
std::string parts_status() { return "3 archives recoloured"; }
bool parts_progress(const char *&step, float &done, int &character, int &costume) {
    return step = "Saving for later loads", done = 0.42f, character = 5, costume = 0x10, getenv("PREVIEW_PROGRESS") != nullptr;
}
bool stockings_left_out() { return getenv("PREVIEW_NO_STOCKINGS") != nullptr; }
const StockingData *stocking_data(int c, uint8_t costume) {
    if (stockings_left_out())
        return nullptr;
    owner(c, costume);
    int id = c << 8 | costume;
    if (!legs.count(id) && !stocking_data_parse(read_text(folder_of(c, costume) + "stockings.ini"), legs[id]))
        return legs.erase(id), nullptr;
    return &legs[id];
}
static std::string stocking_key(int c, uint8_t costume) {
    const CostumeInfo *info = find_costume(c, costume);
    return std::string(kCharacterInfo[c].key) + "/" + (info ? info->suffix : "");
}
StockingLook stocking_look(int c, uint8_t costume) {
    StockingLook l;
    stocking_parse(ini_get("Stockings", stocking_key(c, costume)), l);
    return l;
}
void set_stocking_look(int c, uint8_t costume, const StockingLook &l) { ini["Stockings"][stocking_key(c, costume)] = stocking_format(l); }
static void load_lib() {
    if (patterns.sections.empty())
        patterns.parse(read_text(kData + "_stockings_lib/patterns.ini")), cuts.parse(read_text(kData + "_stockings_lib/cuts.ini"));
}
std::vector<std::string> stocking_library(int kind) {
    load_lib();
    return kind >= 2 ? stocking_lib::cut_names(cuts, kind == 3) : stocking_lib::pattern_names(patterns, kind == 0);
}
std::map<std::string, std::string> stocking_cut_section(const std::string &cut) {
    load_lib();
    auto it = cuts.sections.find(cut);
    return it == cuts.sections.end() ? std::map<std::string, std::string>() : it->second;
}
float stocking_library_denier(const std::string &m) { return load_lib(), patterns.num(m, "Denier", 0); }
float stocking_library_stretch(const std::string &m) { return load_lib(), patterns.num(m, "Stretch", kStretchNew); }
float stocking_library_depth(const std::string &p) { return load_lib(), patterns.num(p, "Depth", 1); }
float stocking_library_gloss(const std::string &m) { return load_lib(), m.empty() ? 0.78f : patterns.num(m, "Gloss", 1); }
static bool stripes;
bool stockings_debug() { return stripes; }
void set_stockings_debug(bool on) { stripes = on; }

// ---- Outfits, figure shapes, wear ----
std::vector<std::pair<int, uint8_t>> outfit_donors(int c, uint8_t costume) {
    std::vector<std::pair<int, uint8_t>> out;
    for (const OutfitPair &p : kOutfitPairs)
        if (p.character == c && p.costume == costume)
            out.push_back({p.donorCharacter, p.donorCostume});
    return out;
}
bool outfit_choice(int c, uint8_t costume, int &donor, uint8_t &donorCostume, std::string *mod) {
    const CostumeInfo *info = find_costume(c, costume);
    std::string v = info ? ini_get("Outfit", std::string(kCharacterInfo[c].key) + "." + info->suffix) : "";
    if (mod)
        *mod = outfit_mod_of(v);
    return info && outfit_parse(v, donor, donorCostume);
}
bool outfit_from_mod(int, uint8_t) { return false; }
bool mod_brings_parts(int, uint8_t) { return false; }
bool figure_reloaded() { return false; }
bool briefs_worn(int, uint8_t, briefs::Steps &) { return false; }
briefs::Look briefs_choice(int, uint8_t) { return {}; }
void set_briefs_choice(int, uint8_t, const briefs::Look &) {}
bool stockings_fit(int, uint8_t) { return true; }
std::vector<ModDonor> outfit_mod_donors(int c, uint8_t costume) {
    std::vector<ModDonor> out;
    for (const Variant &v : mod_variants())
        for (int k = 0; k < kCharacters; k++)
            for (int i = 0; i < kCharacterInfo[k].costumeCount; i++)
                if (const uint8_t id = kCharacterInfo[k].costumes[i].id; (k == 1 || k == 5 || k == 6) == (c == 1 || c == 5 || c == 6) && !(k == c && id == costume) && v.files.count(body_archive(k, id)))
                    out.push_back({k, id, v.name});
    return out;
}
void set_outfit_choice(int c, uint8_t costume, int donor, uint8_t donorCostume, const std::string &mod) {
    const CostumeInfo *info = find_costume(c, costume);
    std::string key = std::string(kCharacterInfo[c].key) + "." + (info ? info->suffix : "");
    if (donor < 0)
        ini["Outfit"].erase(key);
    else
        ini["Outfit"][key] = outfit_value(donor, donorCostume, mod);
}
std::string outfit_status() { return "1 chosen, 1 ready"; }
std::string outfit_hair(int c, uint8_t) { return c == 1 || c == 5 ? "on 27,28,34" : ""; } // Helena's (the one the pictures show) and Sherry's outfits bring one
figure::Figure figure_default(int c, uint8_t costume, std::string *key) {
    const CostumeInfo *info = find_costume(c, costume);
    if (key)
        *key = std::string(kCharacterInfo[c].key) + "." + (info ? info->suffix : "");
    return {};
}
figure::Figure figure_choice(int c, uint8_t costume) {
    figure::Figure f;
    const CostumeInfo *info = find_costume(c, costume);
    figure::parse(ini_get("Figure", std::string(kCharacterInfo[c].key) + "." + (info ? info->suffix : "")), f);
    return f;
}
void put_figure_choice(int c, uint8_t costume, const figure::Figure &f) { set_figure_choice(c, costume, f); }
void set_figure_choice(int c, uint8_t costume, const figure::Figure &f) {
    const CostumeInfo *info = find_costume(c, costume);
    ini["Figure"][std::string(kCharacterInfo[c].key) + "." + (info ? info->suffix : "")] = figure::format(f);
}
std::vector<int> wear_states(int c, uint8_t) { return c == 1 ? std::vector<int>{0, 1, 2} : std::vector<int>(); }
std::string wear_blocked(int, uint8_t) { return ""; }
bool wet_ready() { return true; }
static int wetPercent = 40;
int wetness(int, uint8_t, int *brought) {
    if (brought)
        *brought = 40;
    return wetPercent;
}
void set_wetness(int, uint8_t, int percent) { wetPercent = percent; }
static bool wetAutomatic = true;
bool wet_automatic() { return wetAutomatic; }
void set_wet_automatic(bool on) { wetAutomatic = on; }
IniRows outfit_tint_rows(int, uint8_t) { return {}; }
bool wear_choice(int, uint8_t, int &) { return false; }
void set_wear_choice(int, uint8_t, int) {}
std::string wear_status() { return "none chosen"; }

// ---- Figures ----
bool figures_ready() { return true; }
std::vector<std::array<int, 3>> figure_players() { // as the game has them
    static const uint8_t kShipped[][4] = {{0, 0, 0, 0}, {1, 1, 0, 0}, {14, 1, 0, 0}, {50, 1, 1, 0}, {57, 1, 0x10, 0}, {64, 1, 0x11, 0}, {71, 1, 0x12, 0}, {6, 6, 0, 0}, {7, 6, 2, 0}, {55, 6, 0x10, 0}, {5, 5, 0, 0}, {18, 5, 1, 0}, {4, 4, 0, 0}};
    std::vector<std::array<int, 3>> out;
    for (const auto &r : kShipped)
        out.push_back({r[0], r[1], r[2]});
    return out;
}
static std::map<int, int> figureTo = {{57, 0x00}};
int figure_choice(int figure, int) { return figureTo.count(figure) ? figureTo[figure] : -1; }
void set_figure_choice(int figure, int, int costume) {
    if (costume < 0)
        figureTo.erase(figure);
    else
        figureTo[figure] = costume;
}
bool figure_can_wear(int, int, int costume, std::string &why) { return costume != 0x02 || (why = "no material Hair_2", false); }
std::string figure_status() { return "1 chosen, 1 ready"; }
void figure_viewer_reload(int, uint8_t) {}
std::vector<std::pair<int, uint8_t>> figure_open_worn() { return {}; }
std::map<int, std::string> mod_selection() { return {}; }
int figure_open() { return getenv("PREVIEW_NO_FIGURE") ? -1 : 57; }
static bool autoRotate = true;
bool figure_auto_rotate() { return autoRotate; }
void set_figure_auto_rotate(bool on) { autoRotate = on; }
static bool cloth = true;
bool figure_cloth() { return cloth; }
void set_figure_cloth(bool on) { cloth = on; }
static float rotateSpeed = 1, rotateDelay = 10;
float figure_rotate_speed() { return rotateSpeed; }
float figure_rotate_delay() { return rotateDelay; }
void set_figure_rotate(float speed, float delay) { rotateSpeed = speed, rotateDelay = delay; }

// the whole tab in one shot: the panel opens at 520x440 and scrolls in game. Korean: the language is "auto" and the
// host's Windows language Korean, so the panel follows the font the host has for that shot (in game Hangul is merged
// into the default font; here it is a font of its own).
static bool hangul;
bool korean_font_ready() { return hangul; }
void preview_draw(bool korean) {
    static bool first = true;
    if (first) {
        first = false;
        if (const char *v = getenv("PREVIEW_COLUMN")) // Preset, Mod, Shape, Parts, Stockings
            ini["Panel"]["Column"] = v;
        if (const char *v = getenv("PREVIEW_COSTUME"))
            ini["Panel"]["Costume"] = v;
        if (const char *v = getenv("PREVIEW_CHARACTER"))
            ini["Panel"]["Character"] = v;
        if (const char *v = getenv("PREVIEW_KIND"))
            modKind = partsKind = stockingKind = atoi(v);
    }
    // PREVIEW_CLICK="2:329,196;340,250 4:60,331": in the second shot of a run a click at each of two places, as its picture shows them, then in the fourth
    static int frames;
    const int shot = frames / 8 + 1, step = frames++ % 8;
    std::istringstream groups(getenv("PREVIEW_CLICK") ? getenv("PREVIEW_CLICK") : "");
    for (std::string group; groups >> group;) {
        float at[4];
        const int read = sscanf(group.c_str(), "%*d:%f,%f;%f,%f", at, at + 1, at + 2, at + 3), click = step / 3;
        if (atoi(group.c_str()) != shot || read < click * 2 + 2)
            continue;
        ImGui::GetIO().AddMousePosEvent(at[click * 2] + 12, at[click * 2 + 1] + 12); // seen by the next frame
        if (step % 3)
            ImGui::GetIO().AddMouseButtonEvent(0, step % 3 == 1);
    }
    hangul = korean && preview_korean_font();
    if (hangul)
        ImGui::PushFont(preview_korean_font());
    draw_panel();
    if (hangul)
        ImGui::PopFont();
    ImGui::SetWindowSize("RE6 Wardrobe (F8)###wardrobe", ImVec2(getenv("PREVIEW_WIDTH") ? (float)atoi(getenv("PREVIEW_WIDTH")) : 620, getenv("PREVIEW_HEIGHT") ? (float)atoi(getenv("PREVIEW_HEIGHT")) : 900));
}

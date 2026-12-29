// The Wardrobe tab: one character's costumes in a table, a column for each thing chosen for them (costume preset, mod or
// outfit, body shape, parts, stockings), what is as the game has it dimmed. The cell clicked is edited under the table:
// the mod and the shape here, the others in presets_panel.cpp, parts_panel.cpp and stockings_panel.cpp. Also the keys
// that change an open figure's mod.
#include "wardrobe.h"
#include "briefs.h"
#include "figure.h"
#include "wear.h"
#include <algorithm>
#include <cfloat>
#include <cstdio>
#include "imgui.h"
#include "ui_flow.h"
#include "ui_text.h"

static int panelCharacter = -1, panelCostume = 0, panelColumn = kColumnMod; // [Panel] Character, Costume, Column
int modKind; // the mod editor's list: 0 costume mods, 1 the game's costumes (tests/preview sets it)
bool wardrobeAsked;

std::string costume_name(int character, uint8_t costume) {
    return std::string(kCharacterInfo[character].key) + " " + costume_label(character, costume);
}
std::string costume_short(int character, uint8_t costume) { // "Extra 1": without the file's name for it
    const std::string label = costume_label(character, costume);
    return label.substr(0, label.find(" ("));
}
static void remember_panel() {
    static const char *const kNames[kColumns] = {"Preset", "Mod", "Shape", "Parts", "Stockings"};
    const std::string character = kCharacterInfo[panelCharacter].key, costume = kCharacterInfo[panelCharacter].costumes[panelCostume].suffix, column = kNames[panelColumn];
    ini_put("Panel", "Character", &character);
    ini_put("Panel", "Costume", &costume);
    ini_put("Panel", "Column", &column);
    save_settings();
}
static int costume_index(int character, uint8_t costume) {
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        if (kCharacterInfo[character].costumes[i].id == costume)
            return i;
    return 0;
}
static void open_worn_list() { // the mod editor's list that has what the costume wears
    int donor;
    uint8_t donorCostume;
    std::string mod;
    modKind = outfit_choice(panelCharacter, kCharacterInfo[panelCharacter].costumes[panelCostume].id, donor, donorCostume, &mod) && mod.empty();
}
static void last_choice() { // of the last session
    const std::string character = lower(ini_get("Panel", "Character")), column = lower(ini_get("Panel", "Column"));
    panelCharacter = 0;
    for (int c = 0; c < kCharacters; c++)
        if (character == lower(kCharacterInfo[c].key))
            panelCharacter = c;
    panelCostume = costume_index(panelCharacter, parse_choice(panelCharacter, ini_get("Panel", "Costume")));
    panelColumn = column == "preset" ? kColumnPreset : column == "shape" ? kColumnShape : column == "parts" ? kColumnParts : column == "stockings" ? kColumnStockings : kColumnMod;
    open_worn_list();
}
void open_costume(int character, uint8_t costume) {
    panelCharacter = character, panelCostume = costume_index(character, costume);
    open_worn_list();
    remember_panel();
    wardrobeAsked = true;
    opened();
}

// ---- Choosing a costume's mod: the editor's list, and the keys for the figure viewer ----
static std::string other_label(const std::vector<ModDonor> &others, const ModDonor &d) { // with the costume it was made for only where a mod dresses several
    bool several = std::count_if(others.begin(), others.end(), [&](const ModDonor &o) { return o.mod == d.mod; }) > 1;
    return several ? d.mod + " (" + costume_name(d.character, d.costume) + ")" : d.mod;
}
static std::string chosen_mod(int character, uint8_t id) { // as in the INI: kModOriginal, "(shuffle)" or a mod
    const std::map<int, std::string> selection = mod_choices();
    auto it = selection.find(character << 8 | id);
    return it == selection.end() ? kModOriginal : it->second;
}
// A mod's own stockings come with it and go with it, unless others are worn or they were changed.
void dress_legs(int character, uint8_t id, const std::string &name) {
    int donor;
    uint8_t donorCostume;
    std::string from;
    const bool shuffling = chosen_mod(character, id) == kModShuffle;
    if (!outfit_choice(character, id, donor, donorCostume, &from) || from.empty()) {
        const std::map<int, std::string> worn = mod_selection(); // a shuffle's: the one it drew
        if (auto it = worn.find(character << 8 | id); it != worn.end())
            from = it->second;
    }
    const bool unknown = shuffling && from.empty() && !mod_draws().count(character << 8 | id); // what the last game drew: one of the costume's own mods
    StockingLook look = stocking_look(character, id), own;
    bool changed = false;
    const std::vector<Variant> variants = mod_variants();
    for (const Variant &v : variants)
        if ((v.name == from || (unknown && variant_covers(v, character, id))) && look.on && stocking_parse(v.look, own) && stocking_format(own) == stocking_format(look))
            look.on = false, changed = true;
    for (const Variant &v : variants)
        if (v.name == name && !look.on && stocking_parse(v.look, own) && own.on)
            look = own, changed = true;
    if (!changed)
        return;
    set_stocking_look(character, id, look);
    stockings_panel_reload();
    parts_changed();
}
// An outfit goes: its body would hide the mod's.
static void choose_mod(int character, uint8_t id, const std::string &name) {
    int donor;
    uint8_t donorCostume;
    dress_legs(character, id, name);
    if (outfit_choice(character, id, donor, donorCostume))
        set_outfit_choice(character, id, -1, 0);
    set_mod_selection(character, id, name);
    save_settings();
    figure_viewer_reload(character, id); // a mod that changes more than textures shows on an open figure when it loads again
    rebuild_redirects();
}
static void choose_other(int character, uint8_t id, const ModDonor &m) {
    dress_legs(character, id, m.mod);
    if (chosen_mod(character, id) != kModOriginal) // the outfit replaces the body; the costume's own mod would only add its sets
        set_mod_selection(character, id, "");
    set_outfit_choice(character, id, m.character, m.costume, m.mod);
    rebuild_redirects();
}
static std::string noteText; // what the keys chose, shown for a moment (render thread)
static DWORD noteAt;
static const DWORD kNoteTime = 2500;
// The entry before or after the one worn in the Mod list (without "(shuffle)"), for the costume the open figure shows:
// the panel's when the figure wears it, else its first. Nothing without an open figure.
void step_figure_mod(int step) {
    uiKorean = want_korean(); // the panel may not have been opened yet
    const auto shown = figure_open_worn();
    if (shown.empty())
        return;
    int c = shown[0].first;
    uint8_t id = shown[0].second;
    for (const auto &w : shown)
        if (w.first == panelCharacter && w.second == kCharacterInfo[w.first].costumes[panelCostume].id)
            c = w.first, id = w.second;
    std::vector<std::string> own{kModOriginal};
    for (const Variant &v : mod_variants())
        if (variant_covers(v, c, id))
            own.push_back(v.name);
    const std::vector<ModDonor> others = outfit_mod_donors(c, id);
    int donor = -1;
    uint8_t donorCostume = 0;
    std::string worn;
    size_t at = 0;
    if (outfit_choice(c, id, donor, donorCostume, &worn) && !worn.empty()) {
        for (size_t i = 0; i < others.size(); i++)
            if (others[i].mod == worn && others[i].character == donor && others[i].costume == donorCostume)
                at = own.size() + i;
    } else {
        const std::map<int, std::string> drawn = mod_selection(); // a shuffle's: the one it drew
        auto it = drawn.find(c << 8 | id);
        at = it == drawn.end() ? 0 : (size_t)(std::find(own.begin(), own.end(), it->second) - own.begin()) % own.size();
    }
    const size_t count = own.size() + others.size(), next = step_choice(at, count, step);
    noteText = costume_name(c, id) + ": ";
    noteAt = GetTickCount();
    if (count < 2) {
        noteText += T("no other mod", "다른 모드 없음");
        return;
    }
    if (next < own.size())
        choose_mod(c, id, next ? own[next] : "");
    else
        choose_other(c, id, others[next - own.size()]);
    presets_check(); // it may not be the costume the panel watches
    noteText += (!next ? T("original", "원본") : next < own.size() ? own[next] : other_label(others, others[next - own.size()])) +
                "  (" + std::to_string(next + 1) + "/" + std::to_string(count) + ")";
}
bool note_showing() { return !noteText.empty() && GetTickCount() - noteAt < kNoteTime; }
void draw_note() {
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(screen.x / 2, screen.y * 0.9f), ImGuiCond_Always, ImVec2(0.5f, 1));
    ImGui::SetNextWindowBgAlpha(0.75f);
    if (ImGui::Begin("##modnote", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_AlwaysAutoResize |
                                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav))
        ImGui::TextUnformatted(noteText.c_str());
    ImGui::End();
}
static std::string wear_label(int state) { return state == 0 ? std::string(T("clean", "깨끗함")) : T("damage ", "손상 ") + std::to_string(state); }

// ---- The table's cells ----
// What a costume wears in place of its own: an outfit (another costume's body, a mod's or the game's), its own mod under it.
static std::string worn_text(int character, uint8_t id) {
    int donor = -1, state;
    uint8_t donorCostume = 0;
    std::string mod, text, own = chosen_mod(character, id);
    if (outfit_choice(character, id, donor, donorCostume, &mod))
        text = mod.empty() ? std::string(kCharacterInfo[donor].key) + " " + costume_short(donor, donorCostume) : other_label(outfit_mod_donors(character, id), {donor, donorCostume, mod});
    if (own == kModShuffle) { // and what it drew for the next load
        const std::map<int, std::string> drawn = mod_draws();
        if (auto next = drawn.find(character << 8 | id); text.empty() && next != drawn.end())
            text = next->second == kModOriginal ? T("original", "원본") : next->second;
        return T("shuffled", "섞기") + (text.empty() ? "" : ": " + text);
    }
    if (own != kModOriginal)
        text += (text.empty() ? "" : " + ") + own;
    if (text.empty() && wear_choice(character, id, state))
        text = std::string(T("original", "원본")) + " (" + wear_label(state) + ")";
    return text;
}
static bool wears_own(int character, uint8_t id) { // the game's own body: its skin and data are known
    return chosen_mod(character, id) == kModOriginal || mod_brings_parts(character, id);
}
static CostumeLook look_now(int character, uint8_t id) {
    CostumeLook look;
    auto put = [&](int column, const std::string &text, const char *plain) { look.plain[column] = text.empty(), look.text[column] = text.empty() ? plain : text; };
    put(kColumnPreset, preset_shown(character, id), T("none", "없음"));
    put(kColumnMod, worn_text(character, id), T("original", "원본"));
    briefs::Steps steps;
    const bool shaped = figure::shapeable(character) && !(figure_choice(character, id) == figure_default(character, id)),
               briefs = briefs_worn(character, id, steps) && !(steps.within(briefs_choice(character, id)) == steps.own);
    put(kColumnShape, shaped || briefs ? T("changed", "조정됨") : "", figure::shapeable(character) ? T("normal", "기본") : "-");
    const int parts = parts_set(character, id, wears_own(character, id)) + tints_set(character, id);
    put(kColumnParts, parts ? std::to_string(parts) + T(" set", "개") : "", T("normal", "기본"));
    put(kColumnStockings, stockings_shown(character, id), stocking_data(character, id) && stockings_fit(character, id) ? T("none", "없음") : "-");
    return look;
}
// Kept for a second, or until something is clicked: a row asks for every mod and the INI's rows.
static std::map<int, CostumeLook> looks;
const CostumeLook &costume_look(int character, uint8_t costume) {
    auto it = looks.find(character << 8 | costume);
    return it != looks.end() ? it->second : looks[character << 8 | costume] = look_now(character, costume);
}
void costume_looks_frame() { // before the panel is drawn
    static DWORD at;
    static bool clicked, korean;
    if (clicked || korean != uiKorean || GetTickCount() - at > 1000)
        looks.clear(), at = GetTickCount(), korean = uiKorean;
    clicked = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
}

// ---- The mod's editor ----
static void wear_row(int character, uint8_t id) {
    const std::vector<int> states = wear_states(character, id);
    if (states.empty() || !begin_rows("wear"))
        return;
    const std::string blocked = wear_blocked(character, id);
    labeled_row(T("Wear", "손상"));
    if (!blocked.empty())
        ImGui::TextDisabled("%s", blocked.c_str());
    else {
        int state = -1, chosen = 0;
        const bool set = wear_choice(character, id, state);
        std::vector<std::string> labels{T("game", "게임대로")};
        for (int n : states)
            chosen = set && n == state ? (int)labels.size() : chosen, labels.push_back(wear_label(n));
        const int clicked = choice_buttons("wear", labels, chosen);
        if (clicked >= 0)
            set_wear_choice(character, id, clicked ? states[clicked - 1] : -1);
    }
    hint(T("game: torn and dirtied as the story goes. clean or a damage level: the same in every chapter.",
           "게임대로: 이야기에 따라 찢어지고 더러워집니다. 깨끗함이나 손상 단계: 모든 챕터에서 같습니다."));
    ImGui::EndTable();
}
// While shuffling: a box before each entry says whether the shuffle draws it.
static void shuffle_box(int character, uint8_t id, const std::string &entry, const std::set<std::string> &leftOut) {
    bool on = !leftOut.count(entry);
    if (ImGui::Checkbox("##inShuffle", &on))
        set_in_shuffle(character, id, {entry}, on);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Shuffled in. Untick to leave it out.", "섞을 때 나옵니다. 빼려면 체크를 끄세요."));
    ImGui::SameLine();
}
// Both lists give the entries they show, as the shuffle knows them.
static std::vector<std::string> game_costume_list(int character, uint8_t id, const std::vector<std::pair<int, uint8_t>> &donors, int worn) { // worn: the donor's place, -1: its own, -2: shuffled
    std::vector<std::string> names{T("own clothes", "원래 옷")}, entries{kModOriginal};
    for (const auto &d : donors)
        names.push_back(costume_name(d.first, d.second)), entries.push_back(kShuffleOutfit + outfit_value(d.first, d.second, ""));
    const bool shuffling = chosen_mod(character, id) == kModShuffle;
    if (!begin_list("costumes", widest(names), (int)names.size(), shuffling ? ImGui::GetFrameHeightWithSpacing() : 0))
        return entries;
    const std::set<std::string> leftOut = shuffling ? shuffle_left_out(character, id) : std::set<std::string>();
    for (int i = 0; i < (int)names.size(); i++) {
        ImGui::TableNextColumn();
        ImGui::PushID(i);
        if (shuffling)
            shuffle_box(character, id, entries[i], leftOut);
        if (list_entry(names[i].c_str(), i == worn + 1) && i != worn + 1) {
            if (shuffling) // it ends, and what it drew goes
                choose_mod(character, id, "");
            set_outfit_choice(character, id, i ? donors[i - 1].first : -1, i ? donors[i - 1].second : 0);
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Wears that costume's body (clothes); the head, hands and voice stay.", "그 의상의 몸(옷)을 입습니다. 머리, 손, 목소리는 그대로입니다."));
        ImGui::PopID();
    }
    end_list();
    return entries;
}
// What a mod says of itself and brings along (modinfo.ini), and the costume it replaces when it was not made to be worn
// by others; nothing when there is nothing to say. After list_entry, whose tooltip holds a name that is cut off.
static void mod_tooltip(const Variant &v, const std::string &madeFor) {
    std::vector<std::string> lines;
    std::string about = v.about.description;
    if (size_t end = 600; about.size() > end) { // a whole UTF-8 letter last
        while (end && ((unsigned char)about[end] & 0xc0) == 0x80)
            end--;
        about = about.substr(0, end) + "...";
    }
    if (!about.empty())
        lines.push_back(about);
    std::string by = v.about.author, brings;
    if (!v.about.version.empty())
        by += (by.empty() ? "" : ", ") + v.about.version;
    if (!by.empty())
        lines.push_back(T("By ", "제작: ") + by);
    if (v.wears.empty() && !madeFor.empty())
        lines.push_back(T("Made for ", "원래 의상: ") + madeFor);
    const std::pair<bool, const char *> own[] = {{!v.look.empty(), T("stockings", "스타킹")}, {!v.figure.empty(), T("body shape", "체형")}, {!v.hair.empty(), T("hair color", "머리 색")},
                                                 {!v.parts.empty() || !v.tints.empty(), T("part colors", "파츠 색")}, {v.wet >= 0, T("wetness", "젖음")}};
    for (const auto &b : own)
        if (b.first)
            brings += (brings.empty() ? "" : ", ") + std::string(b.second);
    if (!brings.empty())
        lines.push_back(T("Comes with its own ", "함께 적용: ") + brings);
    if (lines.empty() || !ImGui::BeginTooltip())
        return;
    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 24);
    for (const std::string &line : lines)
        ImGui::TextUnformatted(line.c_str());
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
// The costume's own mods, then those of the character's other costumes and other characters' that fit: worn as an
// outfit (outfit.cpp).
static std::vector<std::string> mod_list(int character, uint8_t id, const std::vector<ModDonor> &others, const ModDonor &worn) {
    const std::string current = chosen_mod(character, id);
    const bool shuffling = current == kModShuffle;
    const std::vector<Variant> all = mod_variants();
    std::vector<std::string> own{kModOriginal}, names{T("original", "원본")};
    for (const Variant &v : all)
        if (variant_covers(v, character, id))
            own.push_back(v.name), names.push_back(v.name);
    std::vector<std::string> entries = own;
    for (const ModDonor &m : others)
        names.push_back(other_label(others, m)), entries.push_back(kShuffleOutfit + outfit_value(m.character, m.costume, m.mod));
    if (!begin_list("mods", widest(names), (int)names.size(), shuffling ? ImGui::GetFrameHeightWithSpacing() : 0))
        return entries;
    const std::set<std::string> leftOut = shuffling ? shuffle_left_out(character, id) : std::set<std::string>();
    for (size_t i = 0; i < names.size(); i++) {
        ImGui::TableNextColumn();
        ImGui::PushID((int)i);
        if (shuffling)
            shuffle_box(character, id, entries[i], leftOut);
        if (i < own.size()) {
            const bool is = current == own[i] && worn.character < 0; // under an outfit it is hidden: a click takes the outfit off
            if (list_entry(names[i].c_str(), is) && !is)
                choose_mod(character, id, i ? own[i] : "");
        } else {
            const ModDonor &m = others[i - own.size()];
            const bool is = worn.mod == m.mod && worn.character == m.character && worn.costume == m.costume;
            if (list_entry(names[i].c_str(), is) && !is)
                choose_other(character, id, m);
        }
        const std::string &mod = i < own.size() ? own[i] : others[i - own.size()].mod;
        if (const auto v = std::find_if(all.begin(), all.end(), [&](const Variant &o) { return o.name == mod; }); v != all.end() && ImGui::IsItemHovered())
            mod_tooltip(*v, i < own.size() ? "" : costume_name(others[i - own.size()].character, others[i - own.size()].costume));
        ImGui::PopID();
    }
    end_list();
    return entries;
}
// Another of the ticked entries of both lists at every load. Over the list, whose length would hide it below. 1, 0: every
// entry of the list shown is to be ticked or unticked, -1: not asked.
static int shuffle_check(int character, uint8_t id) {
    const std::string current = chosen_mod(character, id);
    bool shuffling = current == kModShuffle;
    if (ImGui::Checkbox(T("Shuffle at every load###shuffle", "로드마다 섞기###shuffle"), &shuffling)) {
        const std::map<int, std::string> drawn = mod_draws();
        auto now = drawn.find(character << 8 | id);
        int donor;
        uint8_t donorCostume;
        if (!shuffling && outfit_choice(character, id, donor, donorCostume)) // off: what it drew stays
            set_mod_selection(character, id, ""), save_settings(), rebuild_redirects();
        else
            choose_mod(character, id, shuffling ? kModShuffle : now == drawn.end() || now->second == kModOriginal ? "" : now->second);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("At every load of the costume another of the ticked costume mods and game costumes.", "의상을 불러올 때마다 의상 모드와 게임 의상 가운데 체크한 것 하나를 입습니다."));
    int asked = -1;
    if (current != kModShuffle)
        return asked;
    for (const bool on : {true, false}) {
        const char *label = on ? T("Tick all", "모두 체크") : T("Untick all", "모두 해제");
        flow(button_width(label));
        if (ImGui::Button(label))
            asked = on;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("The entries of the list below. The other list keeps its ticks.", "아래 목록의 항목만 바꿉니다. 다른 목록의 체크는 그대로입니다."));
    }
    return asked;
}
static void mod_editor(int character, uint8_t id) {
    ModDonor worn{-1, 0, ""};
    const bool dressed = outfit_choice(character, id, worn.character, worn.costume, &worn.mod);
    const std::vector<std::pair<int, uint8_t>> donors = outfit_donors(character, id);
    const bool shuffling = chosen_mod(character, id) == kModShuffle; // no entry is the chosen one then
    const std::vector<ModDonor> others = outfit_mod_donors(character, id);
    if (!donors.empty()) {
        if (const int kind = choice_buttons("kind", {T("Costume mods", "의상 모드"), T("Game costumes", "게임 의상")}, modKind); kind >= 0)
            modKind = kind, opened();
        flow(ImGui::GetFrameHeight() * 2 + button_width(T("Shuffle at every load", "로드마다 섞기")));
    }
    const std::vector<Variant> all = mod_variants();
    const bool several = shuffling || !donors.empty() || !others.empty() || std::any_of(all.begin(), all.end(), [&](const Variant &v) { return variant_covers(v, character, id); });
    const int tick = several ? shuffle_check(character, id) : -1;
    std::vector<std::string> entries;
    if (modKind && !donors.empty()) {
        const auto at = std::find(donors.begin(), donors.end(), std::make_pair(worn.character, worn.costume));
        entries = game_costume_list(character, id, donors, shuffling ? -2 : dressed && worn.mod.empty() && at != donors.end() ? (int)(at - donors.begin()) : -1);
    } else {
        entries = mod_list(character, id, others, dressed && !shuffling ? worn : ModDonor{-1, 0, ""});
        if (ImGui::Button(T("Rescan", "다시 찾기")))
            scan_mods();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Reads Wardrobe\\_mods again: put each extracted costume mod folder there.", "Wardrobe\\_mods를 다시 읽습니다. 압축을 푼 의상 모드 폴더를 그곳에 넣으세요."));
    }
    if (tick >= 0)
        set_in_shuffle(character, id, entries, tick > 0);
    wear_row(character, id);
}

// ---- The body shape's editor: the outfit's bust, waist, hips, thighs and calves in percent, and a mod's briefs ----
static figure::Figure editing;    // on the sliders: saved, and the body composed again, when one is let go
static std::string editingFor;    // the [Figure] row on them: another costume or mod has another
static figure::Figure editingOwn; // the shape it has with none set
void figure_panel_reload() { editingFor.clear(); } // a preset set the figure
static void shape_rows(int character, uint8_t costume) {
    std::string key;
    const figure::Figure own = figure_default(character, costume, &key);
    if (editingFor != key || !(editingOwn == own))
        editing = figure_choice(character, costume), editingFor = key, editingOwn = own;
    const char *labels[figure::kAxes] = {T("Bust", "가슴"), T("Waist", "허리"), T("Hips", "엉덩이"), T("Thighs", "허벅지"), T("Calves", "종아리")};
    for (int i = 0; i < figure::kAxes; i++) {
        int &value = *editing.at(i);
        labeled_row(labels[i]);
        ImGui::PushID(i);
        ImGui::SliderInt("##axis", &value, figure::kMin, figure::kMax[i], "%d %%", ImGuiSliderFlags_AlwaysClamp);
        value = (value + figure::kStep / 2) / figure::kStep * figure::kStep;
        if (ImGui::IsItemDeactivatedAfterEdit() && !(editing == figure_choice(character, costume)))
            set_figure_choice(character, costume, editing); // the body is composed again: once per change
        ImGui::PopID();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Shapes the body and its clothes together. Shows soon after you let go.", "몸과 옷을 함께 바꿉니다. 슬라이더를 놓으면 곧 보입니다."));
    }
    if (editing == own && !own.plain())
        labeled_row(""), ImGui::TextDisabled("%s", T("This mod's own shape", "이 모드의 기본 체형"));
}
// Briefs: how high they sit and how wide their side straps are, for a mod that brings the steps (briefs.h).
static void briefs_rows(int character, uint8_t costume) {
    briefs::Steps steps;
    if (!briefs_worn(character, costume, steps))
        return;
    static briefs::Look moving;
    static int movingFor = -1;
    int id = character << 8 | costume;
    const briefs::Look saved = steps.within(briefs_choice(character, costume));
    briefs::Look look = movingFor == id ? moving : saved;
    bool held = false;
    auto slide = [&](const char *label, const char *name, int &value, int top, const char *hint) {
        labeled_row(label);
        ImGui::SliderInt(name, &value, 1, top, "%d", ImGuiSliderFlags_AlwaysClamp);
        held |= ImGui::IsItemActive();
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", hint);
    };
    slide(T("Briefs height", "팬티 높이"), "##briefsHeight", look.height, steps.heights,
          T("From the hips (1) up to the waist. Shows on the costume worn soon after you let go.", "골반(1)부터 허리까지. 슬라이더를 놓으면 입고 있는 의상에 곧 보입니다."));
    slide(T("Side straps", "옆끈 두께"), "##briefsStrap", look.strap, steps.straps,
          T("From a thin string (1) to a wide side. Shows on the costume worn soon after you let go.", "얇은 끈(1)부터 넓은 옆면까지. 슬라이더를 놓으면 입고 있는 의상에 곧 보입니다."));
    if (held)
        moving = look, movingFor = id;
    else if (movingFor == id || !(look == saved)) {
        movingFor = -1;
        if (!(look == saved)) // the body is composed again: once per change
            set_briefs_choice(character, costume, look == steps.own ? briefs::Look() : look);
    }
}
static void shape_editor(int character, uint8_t id) {
    if (!figure::shapeable(character))
        return ImGui::TextDisabled("%s", T("Body shape is for Helena, Sherry and Ada.", "체형은 헬레나, 셰리, 에이다만 바꿀 수 있습니다."));
    if (!begin_rows("shape"))
        return;
    shape_rows(character, id);
    briefs_rows(character, id);
    ImGui::EndTable();
}

// ---- The tab ----
// Wetness: how wet the character looks, with any costume on but a mod that brings its own; saved when the slider is let go.
static void wet_row(int character, uint8_t costume) {
    int brought, percent = wetness(character, costume, &brought);
    labeled_row(T("Wetness", "젖음"));
    if (ImGui::SliderInt("##wet", &percent, 0, 100, percent == brought ? T("%d %% (this mod's own)", "%d %% (모드 기본값)") : "%d %%", ImGuiSliderFlags_AlwaysClamp))
        set_wetness(character, costume, percent);
    if (ImGui::IsItemDeactivatedAfterEdit())
        save_settings();
    if (!ImGui::IsItemHovered())
        return;
    const std::string of = brought < 0 ? T("with every costume of this character, except mods with a wetness of their own", "자기 젖음 값이 있는 모드를 뺀 이 캐릭터의 모든 의상에 적용됩니다")
                                       : std::string(T("with this mod only, which starts at ", "이 모드에만 적용됩니다. 모드 기본값은 ")) + std::to_string(brought) + T(" %", " %입니다");
    ImGui::SetTooltip(T("How wet the clothes and skin look everywhere, %s. Shows at once.\n0 %%: only where the game wets them, as in Leon's chapter 2.",
                        "옷과 피부가 젖어 보이는 정도입니다. %s. 어디서나 바로 보입니다.\n0 %%: 레온 챕터 2처럼 게임이 적시는 곳에서만 젖습니다."), of.c_str());
}
static const char *column_name(int column) {
    const char *names[kColumns] = {T("Preset", "프리셋"), T("Mod, outfit", "모드·옷"), T("Shape", "체형"), T("Parts", "파츠"), T("Stockings", "스타킹")};
    return names[column];
}
// A cell of a table to click: what is as the game has it dimmed, the whole text on hover where it is cut off.
bool table_cell(const char *id, const std::string &text, bool plain, bool chosen) {
    ImGui::TableNextColumn();
    const std::string shown = cut_to(text, ImGui::GetContentRegionAvail().x);
    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0, 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(plain ? ImGuiCol_TextDisabled : ImGuiCol_Text));
    const bool clicked = ImGui::Selectable((shown + "###" + id).c_str(), chosen, 0, ImVec2(0, ImGui::GetFrameHeight()));
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
    if (shown != text && ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", text.c_str());
    return clicked;
}
static void choose_cell(int costume, int column) {
    panelCostume = costume, panelColumn = column;
    open_worn_list();
    remember_panel();
    opened();
}
static void costume_table() {
    const CharacterInfo &info = kCharacterInfo[panelCharacter];
    if (!ImGui::BeginTable("costumes", 1 + kColumns, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_NoSavedSettings))
        return;
    static const float kWidths[kColumns] = {19, 32, 11, 10, 17};
    ImGui::TableSetupColumn(T("Costume", "의상"), 0, 11);
    for (int k = 0; k < kColumns; k++)
        ImGui::TableSetupColumn(column_name(k), 0, kWidths[k]);
    ImGui::TableHeadersRow();
    for (int i = 0; i < info.costumeCount; i++) {
        const uint8_t id = info.costumes[i].id;
        const CostumeLook &look = costume_look(panelCharacter, id);
        ImGui::PushID(id);
        ImGui::TableNextRow();
        if (table_cell("costume", costume_short(panelCharacter, id), false, false))
            choose_cell(i, panelColumn);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", costume_name(panelCharacter, id).c_str());
        for (int k = 0; k < kColumns; k++) {
            ImGui::PushID(k);
            if (table_cell("cell", look.text[k], look.plain[k], i == panelCostume && k == panelColumn))
                choose_cell(i, k);
            ImGui::PopID();
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
}
// Back to how the game has it: what the open column holds, for this costume.
static void reset_cell(int character, uint8_t id) {
    if (panelColumn == kColumnMod) {
        choose_mod(character, id, "");
        set_wear_choice(character, id, -1);
    } else if (panelColumn == kColumnShape) {
        set_figure_choice(character, id, figure_default(character, id));
        set_briefs_choice(character, id, briefs::Look());
        figure_panel_reload();
    } else if (panelColumn == kColumnParts)
        parts_reset(character, id);
    else
        stockings_reset(character, id);
}
static void editor_title(int character, uint8_t id) {
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s %s: %s", kCharacterInfo[character].key, costume_short(character, id).c_str(), column_name(panelColumn));
    ImGui::SameLine();
    const char *note = T("shows at once", "바로 보임"), *more = T("On the costume worn now, once its files are made.", "지금 입은 의상에, 파일을 만드는 대로 보입니다.");
    if (panelColumn == kColumnPreset)
        note = T("changes the whole row", "이 줄 전체가 바뀜"), more = T("Mod or outfit, shape, wear, parts, tints and stockings together.", "모드나 옷, 체형, 손상, 파츠, 틴트, 스타킹이 함께 바뀝니다.");
    else if (panelColumn == kColumnMod || !live_ready())
        note = T("from the next load", "다음 로드부터 보임"), more = T("Shows the next time the game loads the costume (checkpoint, continue or chapter). A mod that changes only textures shows at once.",
                                                                      "게임이 다음에 의상을 불러올 때 보입니다(체크포인트, 이어하기, 챕터). 텍스처만 바꾸는 모드는 바로 보입니다.");
    else if (panelColumn == kColumnStockings)
        note = T("shows after Apply", "적용을 누르면 보임"), more = T("A preset shows at once.", "프리셋은 고르면 바로 보입니다.");
    ImGui::TextDisabled("%s", note);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", more);
    if (panelColumn == kColumnPreset)
        return;
    const char *reset = T("Reset###reset", "원래대로###reset");
    flow(button_width(reset));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - button_width(reset)));
    // parts and tints reset apart, and stockings taken off keep their settings: a plain cell may still have some
    ImGui::BeginDisabled(panelColumn == kColumnStockings ? !stockings_editable(character, id) : panelColumn != kColumnParts && costume_look(character, id).plain[panelColumn]);
    if (ImGui::Button(reset))
        reset_cell(character, id);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", T("Only what is shown here, for this costume.", "여기 보이는 것만, 이 의상만 처음 상태로 돌립니다."));
}
void wardrobe_tab() {
    if (panelCharacter < 0)
        last_choice();
    std::vector<std::string> characters;
    for (const CharacterInfo &c : kCharacterInfo)
        characters.push_back(c.key);
    if (const int c = choice_buttons("character", characters, panelCharacter); c >= 0)
        panelCharacter = c, choose_cell(0, panelColumn);
    if (wet_ready() && begin_rows("wetness")) {
        wet_row(panelCharacter, kCharacterInfo[panelCharacter].costumes[panelCostume].id);
        ImGui::EndTable();
    }
    const uint8_t id = kCharacterInfo[panelCharacter].costumes[panelCostume].id;
    presets_watch(panelCharacter, id);
    costume_table();
    const uint8_t now = kCharacterInfo[panelCharacter].costumes[panelCostume].id; // a click in the table
    ImGui::PushID(panelCharacter << 8 | now);
    ImGui::PushID(panelColumn);
    editor_title(panelCharacter, now);
    if (panelColumn == kColumnPreset)
        presets_draw(panelCharacter, now);
    else if (panelColumn == kColumnMod)
        mod_editor(panelCharacter, now);
    else if (panelColumn == kColumnShape)
        shape_editor(panelCharacter, now);
    else if (panelColumn == kColumnParts)
        parts_draw(panelCharacter, now, wears_own(panelCharacter, now));
    else
        stockings_draw(panelCharacter, now, stockings_fit(panelCharacter, now));
    ImGui::PopID();
    ImGui::PopID();
}

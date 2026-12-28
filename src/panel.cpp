// The F8 panel: the Wardrobe tab (character, costume, mod, preset, parts, tint), story costumes and status.
#include "wardrobe.h"
#include "shader_pack.h"
#include "briefs.h"
#include "figure.h"
#include "figures.h"
#include <cstdio>
#include <algorithm>
#include <cfloat>
#include "imgui.h"
#include "ui_flow.h"
#include "ui_text.h"


// ---- Language ([Panel] Language: en, ko, auto = the Windows language; Korean needs the Hangul font) ----
bool uiKorean;
static int language = -1; // 0 en, 1 ko, 2 auto
static int read_language() {
    std::string v = lower(ini_get("Panel", "Language"));
    return v == "en" ? 0 : v == "ko" ? 1 : 2;
}
static bool want_korean() {
    if (language < 0)
        language = read_language();
    return korean_font_ready() && (language == 1 || (language == 2 && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN));
}
static void language_row() {
    ImGui::SeparatorText(T("Language", "언어"));
    int was = language;
    ImGui::RadioButton("English", &language, 0);
    ImGui::SameLine();
    if (korean_font_ready())
        ImGui::RadioButton("한국어", &language, 1);
    else
        ImGui::TextDisabled("(no Korean font)");
    ImGui::SameLine();
    ImGui::RadioButton(T("Windows language", "Windows 언어"), &language, 2);
    if (language != was) {
        std::string v = language == 0 ? "en" : language == 1 ? "ko" : "auto";
        ini_put("Panel", "Language", &v);
        save_settings();
    }
}

// "Extra 1 (Omake00)  [Red Dress]" when a costume mod is selected for that costume.
static std::string costume_with_mod(const std::map<int, std::string> &mods, int c, uint8_t id) {
    auto it = mods.find(c << 8 | id);
    return costume_label(c, id) + (it == mods.end() ? "" : "  [" + it->second + "]");
}

// Costumes tab (RE5 Wardrobe's Costumes tab, with what was the Story costumes tab): the costume each character wears in
// the campaigns, cutscenes included (their models follow the choice: costumes.h chosen_model_path). RE5's other rows
// have no RE6 counterpart yet: the figure viewer's figures (fig00..fig77 carry their own copies of some costumes'
// models) are not dressed.
// Figures: the costume each figure of the figure viewer shows, per figure and character (figures.cpp). A costume a
// figure cannot wear (a material the figure names is not in it) is grayed out, with why on hover.
// The viewer's idle spin: on or off, how fast, and how long after the player let go. In the Costumes tab and, while a figure is open, above the tabs.
static void rotate_controls(const char *label) {
    bool spin = figure_auto_rotate();
    if (ImGui::Checkbox(label, &spin)) {
        set_figure_auto_rotate(spin);
        save_settings();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: a figure stays as you turned it in the viewer.", "끄면 뷰어에서 피규어가 돌려 둔 방향 그대로 있습니다."));
    ImGui::SameLine();
    bool cloth = figure_cloth();
    if (ImGui::Checkbox(T("Cloth sways###cloth", "천 흔들림###cloth"), &cloth))
        set_figure_cloth(cloth), save_settings();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: an outfit's cloth hangs still as the figure turns.", "끄면 피규어를 돌려도 의상의 천이 늘어진 채 가만히 있습니다."));
    if (!spin)
        return;
    float speed = figure_rotate_speed(), delay = figure_rotate_delay();
    ImGui::PushID(label);
    ImGui::SetNextItemWidth(fit(200));
    bool changed = ImGui::SliderFloat(T("Rotation speed###speed", "회전 속도###speed"), &speed, figures::kSpeedMin, figures::kSpeedMax, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    bool done = ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("1.00x: as the game turns it.", "1.00x: 게임 원래 속도입니다."));
    ImGui::SetNextItemWidth(fit(200));
    changed |= ImGui::SliderFloat(T("Starts after###delay", "시작까지 대기###delay"), &delay, 0, figures::kDelayMax, T("%.0f s", "%.0f초"), ImGuiSliderFlags_AlwaysClamp);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("How long after you last turned the figure it starts to turn by itself. The game waits 10 seconds.",
                                  "피규어에서 손을 뗀 뒤 스스로 돌기 시작할 때까지의 시간입니다. 게임 기본값은 10초입니다."));
    ImGui::PopID();
    if (changed)
        set_figure_rotate(speed, delay);
    if (done)
        save_settings();
}
static void figures_section() {
    ImGui::SeparatorText(T("Figures", "피규어"));
    if (!figures_ready()) {
        ImGui::TextDisabled("%s", T("Not available with this version of the game.", "이 게임 버전에서는 쓸 수 없습니다."));
        return;
    }
    ImGui::TextWrapped("%s", T("The costume each figure shows, with its mod, outfit and look. A figure open in the viewer loads again to show it.",
                                "피규어마다 보여 줄 의상입니다. 그 의상의 모드, 옷, 꾸밈이 함께 나옵니다. 뷰어에 열린 피규어는 다시 불러와 보여 줍니다."));
    int open = figure_open();
    if (open >= 0)
        ImGui::Text(T("Open now: figure %02d", "지금 열린 피규어: %02d"), open);
    ImGui::BeginDisabled(!story_shaders_ready()); // another costume may need shaders the viewer's package lacks
    static std::map<int, std::map<int, std::string>> cannot; // (figure << 8 | character) -> costume -> why (render thread)
    if (ImGui::BeginTable("figures", 2, ImGuiTableFlags_SizingStretchProp)) {
        for (const auto &v : figure_players()) {
            int figure = v[0], c = v[1], shipped = v[2], choice = figure_choice(figure, c);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::AlignTextToFramePadding();
            if (figure == open)
                ImGui::TextColored(ImGui::GetStyle().Colors[ImGuiCol_PlotHistogram], T("%02d  %s  (open)", "%02d  %s  (열림)"), figure, kCharacterInfo[c].key);
            else
                ImGui::Text("%02d  %s", figure, kCharacterInfo[c].key);
            ImGui::TableNextColumn();
            ImGui::PushID(figure << 8 | c);
            ImGui::SetNextItemWidth(-1);
            std::string game = T("as the game has it (", "게임 그대로 (") + costume_label(c, (uint8_t)shipped) + ")";
            if (ImGui::BeginCombo("##figure", choice < 0 ? game.c_str() : costume_label(c, (uint8_t)choice).c_str())) {
                if (ImGui::Selectable(game.c_str(), choice < 0) && choice >= 0)
                    set_figure_choice(figure, c, -1);
                std::map<int, std::string> &no = cannot[figure << 8 | c];
                bool checked = !no.empty() || cannot.count(-(figure << 8 | c));
                for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
                    int id = kCharacterInfo[c].costumes[i].id;
                    if (id == shipped)
                        continue;
                    std::string why;
                    if (!checked && !figure_can_wear(figure, c, id, why)) // the first time the list opens
                        no[id] = why;
                    bool off = no.count(id) > 0;
                    ImGui::BeginDisabled(off);
                    if (ImGui::Selectable(costume_label(c, (uint8_t)id).c_str(), choice == id) && choice != id)
                        set_figure_choice(figure, c, id);
                    ImGui::EndDisabled();
                    if (off && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
                        ImGui::SetTooltip(T("This figure cannot wear it: %s.", "이 피규어에는 입힐 수 없습니다: %s."), no[id].c_str());
                }
                cannot[-(figure << 8 | c)]; // checked
                ImGui::EndCombo();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndDisabled();
    ImGui::TextDisabled(T("Figures: %s", "피규어: %s"), figure_status().c_str());
    if (lower(figure_key_name(-1)) != "off" && lower(figure_key_name(1)) != "off")
        ImGui::TextWrapped(T("With a figure open, %s and %s put on the previous and the next mod in its costume's Mod list.",
                             "피규어가 열려 있을 때 %s 키와 %s 키로 그 의상의 이전/다음 모드를 입힙니다."), figure_key_name(-1), figure_key_name(1));
    rotate_controls(T("Auto-rotate figures###figspin2", "피규어 자동 회전###figspin2"));
}
static void costumes_tab() {
    ImGui::SeparatorText(T("Campaigns and cutscenes", "캠페인과 컷신"));
    ImGui::TextWrapped("%s", T("The costume each character wears in the campaigns, with the mod, outfit and look chosen for it in the "
                               "Wardrobe tab; cutscenes show it too. It shows from the next chapter, checkpoint or continue.",
                               "캠페인에서 캐릭터마다 입을 의상입니다. 옷장 탭에서 고른 모드, 옷, 꾸밈이 함께 나오고 컷신에도 나옵니다. "
                               "다음 챕터, 체크포인트, 이어하기부터 보입니다."));
    bool ready = story_shaders_ready();
    if (story_shaders_missing()) {
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(1, 0.75f, 0.3f, 1), T("Needs the Ultimate Shader Pack (%d of %d stages missing).", "Ultimate Shader Pack이 필요합니다 (스테이지 %d/%d개 없음)."), story_shaders_missing(),
                           kStagePackageCount);
        ImGui::TextWrapped("%s", T("Without it, a costume from another chapter uses approximate shaders: some surfaces may shine or light "
                                   "differently. Install the Ultimate Shader Pack (Nexus Mods, Resident Evil 6 mod 730) with Fluffy Mod "
                                   "Manager, then press Check again.",
                                   "없으면 다른 챕터의 의상에 근사 셰이더를 씁니다. 일부 면의 광택이나 조명이 다를 수 있습니다. Ultimate "
                                   "Shader Pack(Nexus Mods, Resident Evil 6 모드 730)을 Fluffy Mod Manager로 설치한 뒤 다시 확인을 누르세요."));
        if (ImGui::Button(T("Check again", "다시 확인")))
            scan_mods();
    }
    ImGui::Spacing();
    ImGui::BeginDisabled(!ready);
    if (!ImGui::BeginTable("story", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::EndDisabled();
        return;
    }
    std::map<int, std::string> mods = mod_choices();
    for (int c = 0; c < kCharacters; c++) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(kCharacterInfo[c].key);
        ImGui::TableNextColumn();
        uint8_t choice = saved_story_choice(c);
        std::string current = choice == kGameDefault ? T("Game default", "게임 기본") : costume_with_mod(mods, c, choice);
        ImGui::PushID(c);
        ImGui::SetNextItemWidth(-1);
        if (ImGui::BeginCombo("##costume", current.c_str())) {
            if (ImGui::Selectable(T("Game default", "게임 기본"), choice == kGameDefault)) {
                set_story_choice(c, kGameDefault);
                save_settings();
            }
            for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
                uint8_t id = kCharacterInfo[c].costumes[i].id;
                if (ImGui::Selectable(costume_with_mod(mods, c, id).c_str(), choice == id)) {
                    set_story_choice(c, id);
                    save_settings();
                }
            }
            ImGui::EndCombo();
        }
        ImGui::PopID();
    }
    ImGui::EndTable();
    ImGui::EndDisabled();
    figures_section();
}

// ---- The Wardrobe tab (RE5 Wardrobe's flow): character, costume and its mod at the top; the sections under them
// (Preset, Parts, Tint) edit that costume's look. ----
static int panelCharacter = -1, panelCostume = 0; // [Panel] Character, Costume
static void panel_row(const char *label) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
}
static void remember_panel() {
    std::string character = kCharacterInfo[panelCharacter].key, costume = kCharacterInfo[panelCharacter].costumes[panelCostume].suffix;
    ini_put("Panel", "Character", &character);
    ini_put("Panel", "Costume", &costume);
    save_settings();
}
// Outfit: another costume's body (dress) on this costume; its head, hands and voice stay. Only for costumes with a
// checked donor (or, Developer tab, any candidate).
static std::string costume_name(int character, uint8_t costume) {
    return std::string(kCharacterInfo[character].key) + " " + costume_label(character, costume);
}
// Figure: the outfit's bust, waist, hips, thighs and calves in percent; saved (and the body composed again) when a slider is let go.
static figure::Figure editing;
static figure::Figure editingOwn; // the shape Reset goes back to, and
static std::string editingFor;    // the [Figure] row on the sliders: another costume or mod has another
void figure_panel_reload() { editingFor.clear(); } // a preset set the figure
static void shape_rows(int character, uint8_t costume, const char *const *labels, const char *const *ids, int *const *values, const figure::Figure &own);
// A folding section: the sliders and Reset; its title counts the values off 100 %.
static void figure_rows(int character, uint8_t costume) {
    std::string key;
    const figure::Figure own = figure_default(character, costume, &key);
    if (editingFor != key || !(editingOwn == own))
        editing = figure_choice(character, costume), editingFor = key, editingOwn = own;
    const char *labels[figure::kAxes] = {T("Bust", "가슴"), T("Waist", "허리"), T("Hips", "엉덩이"), T("Thighs", "허벅지"), T("Calves", "종아리")};
    static const char *const ids[figure::kAxes] = {"##bust", "##waist", "##hips", "##thighs", "##calves"};
    int *values[figure::kAxes];
    int changed = 0;
    for (int i = 0; i < figure::kAxes; i++)
        values[i] = editing.at(i), changed += *values[i] != 100;
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    char label[64];
    snprintf(label, sizeof label, T("Body shape (%d)###shape", "체형 (%d)###shape"), changed);
    if (!open_section(label))
        return;
    shape_rows(character, costume, labels, ids, values, own);
    ImGui::TreePop();
}
static void shape_rows(int character, uint8_t costume, const char *const *labels, const char *const *ids, int *const *values, const figure::Figure &own) {
    for (int i = 0; i < figure::kAxes; i++) {
        panel_row(labels[i]);
        ImGui::SetNextItemWidth(-1);
        ImGui::SliderInt(ids[i], values[i], figure::kMin, figure::kMax[i], "%d %%", ImGuiSliderFlags_AlwaysClamp);
        *values[i] = (*values[i] + figure::kStep / 2) / figure::kStep * figure::kStep;
        if (ImGui::IsItemDeactivatedAfterEdit() && !(editing == figure_choice(character, costume)))
            set_figure_choice(character, costume, editing); // the body is composed again: once per change
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Shapes the body and its clothes together. Shows on the costume worn soon after you let go.",
                                      "몸과 옷을 함께 바꿉니다. 슬라이더를 놓으면 입고 있는 의상에 곧 보입니다."));
    }
    if (editing == own) {
        if (!own.plain())
            panel_row(""), ImGui::TextDisabled("%s", T("This mod's own shape", "이 모드의 기본 체형"));
        return;
    }
    panel_row("");
    if (ImGui::SmallButton(T("Reset##figure", "초기화##figure")))
        editing = own, set_figure_choice(character, costume, editing);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", own.plain() ? T("Every value back to 100 %.", "모든 값을 100 %로 돌립니다.") : T("Back to the shape this mod comes with.", "이 모드의 기본 체형으로 돌립니다."));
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
        panel_row(label);
        ImGui::SetNextItemWidth(-1);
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
// Mods made for other costumes are worn as outfits too, but are picked in the Mod list (wardrobe_tab); here they show as
// "own", the costume's own body choice being in the Mod row.
static void outfit_row(int character, uint8_t costume) {
    std::vector<std::pair<int, uint8_t>> donors = outfit_donors(character, costume);
    int donor = -1;
    uint8_t donorCostume = 0;
    std::string mod;
    bool chosen = outfit_choice(character, costume, donor, donorCostume, &mod);
    bool costumeWorn = chosen && mod.empty();
    if (!donors.empty()) {
        panel_row(T("Outfit", "옷"));
        if (ImGui::BeginCombo("##outfit", costumeWorn ? costume_name(donor, donorCostume).c_str() : T("own", "원래 옷"))) {
            if (ImGui::Selectable(T("own", "원래 옷"), !costumeWorn) && costumeWorn)
                set_outfit_choice(character, costume, -1, 0);
            for (const auto &d : donors) {
                bool is = costumeWorn && d.first == donor && d.second == donorCostume;
                if (ImGui::Selectable(costume_name(d.first, d.second).c_str(), is) && !is)
                    set_outfit_choice(character, costume, d.first, d.second);
            }
            ImGui::EndCombo();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Wears that costume's body (clothes); the head, hands and voice stay. Replaces a costume mod's body.\n"
                                      "Shows the next time the game loads the costume.",
                                      "그 의상의 몸(옷)을 입습니다. 머리, 손, 목소리는 그대로이고 의상 모드의 몸 대신 들어갑니다.\n"
                                      "게임이 다음에 의상을 불러올 때 보입니다."));
    }
    briefs_rows(character, costume);
    if (figure::shapeable(character))
        figure_rows(character, costume);
}
// Wear: the costume's state of wear in every chapter, from its own texture sets (0 clean, higher more torn and dirty).
static void wear_row(int character, uint8_t costume) {
    std::vector<int> states = wear_states(character, costume);
    if (states.empty())
        return;
    std::string blocked = wear_blocked(character, costume);
    int state = -1;
    bool chosen = wear_choice(character, costume, state);
    auto label = [](int n) { return n == 0 ? std::string(T("clean", "깨끗함")) : T("damage ", "손상 ") + std::to_string(n); };
    panel_row(T("Wear", "손상"));
    if (!blocked.empty()) {
        ImGui::TextDisabled("%s", blocked.c_str());
        return;
    }
    if (ImGui::BeginCombo("##wear", chosen ? label(state).c_str() : T("game", "게임대로"))) {
        if (ImGui::Selectable(T("game", "게임대로"), !chosen) && chosen)
            set_wear_choice(character, costume, -1);
        for (int n : states)
            if (ImGui::Selectable(label(n).c_str(), chosen && n == state) && !(chosen && n == state))
                set_wear_choice(character, costume, n);
        ImGui::EndCombo();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("game: torn and dirtied as the story goes. clean or a damage level: the same in every chapter.\n"
                                  "Shows the next time the game loads the costume.",
                                  "게임대로: 이야기에 따라 찢어지고 더러워집니다. 깨끗함이나 손상 단계: 모든 챕터에서 같습니다.\n"
                                  "게임이 다음에 의상을 불러올 때 보입니다."));
}
// ---- Choosing a costume's mod: the Mod list, and the keys for the figure viewer ----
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
static void dress_legs(int character, uint8_t id, const std::string &name) {
    int donor;
    uint8_t donorCostume;
    std::string from;
    if (!outfit_choice(character, id, donor, donorCostume, &from) || from.empty())
        from = chosen_mod(character, id);
    StockingLook look = stocking_look(character, id), own;
    bool changed = false;
    const std::vector<Variant> variants = mod_variants();
    for (const Variant &v : variants)
        if (v.name == from && look.on && stocking_parse(v.look, own) && stocking_format(own) == stocking_format(look))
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
// `bare`: a game costume worn as an outfit goes too (it would hide the mod).
static void choose_mod(int character, uint8_t id, const std::string &name, bool bare = false) {
    int donor;
    uint8_t donorCostume;
    std::string worn;
    dress_legs(character, id, name);
    if (outfit_choice(character, id, donor, donorCostume, &worn) && (bare || !worn.empty()))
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
        choose_mod(c, id, next ? own[next] : "", true);
    else
        choose_other(c, id, others[next - own.size()]);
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
static void wardrobe_tab() {
    if (panelCharacter < 0) { // the choice of the last session
        std::string ch = ini_get("Panel", "Character"), co = ini_get("Panel", "Costume");
        panelCharacter = 0;
        for (int c = 0; c < kCharacters; c++)
            if (lower(ch) == lower(kCharacterInfo[c].key))
                panelCharacter = c;
        panelCostume = std::max(0, parse_choice(panelCharacter, co) == kGameDefault ? 0 : [&] {
            for (int i = 0; i < kCharacterInfo[panelCharacter].costumeCount; i++)
                if (kCharacterInfo[panelCharacter].costumes[i].id == parse_choice(panelCharacter, co))
                    return i;
            return 0;
        }());
    }
    const CharacterInfo &info = kCharacterInfo[panelCharacter];
    panelCostume = panelCostume < info.costumeCount ? panelCostume : 0;
    uint8_t id = info.costumes[panelCostume].id;
    if (!ImGui::BeginTable("wardrobe", 2, ImGuiTableFlags_SizingFixedFit))
        return;
    // as wide as the longest label (the stockings' "Pattern strength", indented in its section), in this font
    float labels = std::max(ImGui::CalcTextSize("Pattern strength").x, ImGui::CalcTextSize("가장자리 밴드").x) + ImGui::GetStyle().CellPadding.x * 2 + ImGui::GetStyle().IndentSpacing; // in a section
    ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoClip, std::max(120.0f, labels));
    ImGui::TableSetupColumn("control", ImGuiTableColumnFlags_WidthStretch);
    std::map<int, std::string> selection = mod_choices();
    panel_row(T("Character", "캐릭터"));
    if (ImGui::BeginCombo("##character", info.key)) {
        for (int c = 0; c < kCharacters; c++)
            if (ImGui::Selectable(kCharacterInfo[c].key, c == panelCharacter) && c != panelCharacter)
                panelCharacter = c, panelCostume = 0, remember_panel();
        ImGui::EndCombo();
    }
    panel_row(T("Costume", "의상"));
    if (ImGui::BeginCombo("##costume", costume_with_mod(selection, panelCharacter, id).c_str())) {
        for (int i = 0; i < info.costumeCount; i++)
            if (ImGui::Selectable(costume_with_mod(selection, panelCharacter, info.costumes[i].id).c_str(), i == panelCostume) && i != panelCostume)
                panelCostume = i, remember_panel();
        ImGui::EndCombo();
    }
    const CharacterInfo &now = kCharacterInfo[panelCharacter];
    id = now.costumes[panelCostume].id;
    ImGui::PushID(panelCharacter);
    ImGui::PushID(id);
    presets_draw(panelCharacter, id, true); // the costume preset: every choice below
    panel_row(T("Mod", "모드"));
    std::vector<Variant> variants = mod_variants();
    auto it = selection.find(panelCharacter << 8 | id);
    std::string current = it == selection.end() ? "original" : it->second; // kModOriginal: the INI value
    std::map<int, std::string> drawn = mod_draws();
    auto next = drawn.find(panelCharacter << 8 | id);
    std::string shown = current == kModOriginal ? T("original", "원본") : current != kModShuffle || next == drawn.end() ? current : current + T(", next load: ", ", 다음 로드: ") + next->second;
    int covering = 0;
    for (const Variant &v : variants)
        covering += variant_covers(v, panelCharacter, id);
    // mods of the character's other costumes, and other characters' that fit: worn as an outfit (outfit.cpp), the
    // costume's head and voice stay
    std::vector<ModDonor> others = outfit_mod_donors(panelCharacter, id);
    int wornDonor = -1;
    uint8_t wornCostume = 0;
    std::string wornMod;
    bool worn = outfit_choice(panelCharacter, id, wornDonor, wornCostume, &wornMod) && !wornMod.empty();
    if (worn)
        shown = other_label(others, {wornDonor, wornCostume, wornMod});
    ImGui::SetNextItemWidth(-(button_width(T("Rescan", "다시 찾기")) + ImGui::GetStyle().ItemSpacing.x));
    tall_list();
    if (ImGui::BeginCombo("##variant", shown.c_str())) {
        bool shuffling = current == kModShuffle;
        // while shuffling, a box before each entry says whether the shuffle draws it (RE5: untick to leave it out)
        auto entry = [&](const std::string &name, const char *label) {
            ImGui::PushID(label);
            if (shuffling) {
                bool on = in_shuffle(panelCharacter, id, name);
                if (ImGui::Checkbox("##inShuffle", &on))
                    set_in_shuffle(panelCharacter, id, name, on);
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", T("Included in (shuffle). Untick to leave it out.", "(shuffle)에 들어갑니다. 빼려면 체크를 끄세요."));
                ImGui::SameLine();
            }
            if (ImGui::Selectable(label, current == name && !worn) && (current != name || worn))
                choose_mod(panelCharacter, id, name == kModOriginal ? "" : name);
            show_chosen(current == name && !worn);
            ImGui::PopID();
        };
        entry(kModOriginal, T("original", "원본"));
        if (covering > 0 && ImGui::Selectable(kModShuffle, shuffling) && !shuffling)
            choose_mod(panelCharacter, id, kModShuffle);
        if (covering > 0 && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Another of the ticked entries at every load of the costume.", "의상을 불러올 때마다 체크한 항목 가운데 하나를 고릅니다."));
        for (const Variant &v : variants)
            if (variant_covers(v, panelCharacter, id))
                entry(v.name, v.name.c_str());
        if (!others.empty())
            ImGui::Separator();
        for (const ModDonor &m : others) {
            bool is = worn && wornMod == m.mod && wornDonor == m.character && wornCostume == m.costume;
            if (ImGui::Selectable((other_label(others, m) + "##other" + std::to_string(m.character << 8 | m.costume)).c_str(), is) && !is)
                choose_other(panelCharacter, id, m);
            show_chosen(is);
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", T("A mod made for another costume: worn as this costume's outfit (its head, hands and voice stay).",
                                          "다른 의상용 모드입니다. 이 의상의 옷으로 입습니다(머리, 손, 목소리는 그대로)."));
        }
        ImGui::EndCombo();
    }
    ImGui::SameLine();
    if (ImGui::Button(T("Rescan", "다시 찾기")))
        scan_mods();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Reads Wardrobe\\_mods again: put each extracted costume mod folder there.", "Wardrobe\\_mods를 다시 읽습니다. 압축을 푼 의상 모드 폴더를 그곳에 넣으세요."));
    outfit_row(panelCharacter, id);
    wear_row(panelCharacter, id);
    bool original = current == "original";
    parts_draw(panelCharacter, id, original || mod_brings_parts(panelCharacter, id));
    stockings_draw(panelCharacter, id, stockings_fit(panelCharacter, id));
    tints_draw(panelCharacter, id);
    ImGui::PopID();
    ImGui::PopID();
    ImGui::EndTable();
    if (!part_defs(panelCharacter, id))
        ImGui::TextDisabled("%s", T("No part data for this costume (Wardrobe\\_parts).", "이 의상의 파츠 데이터가 없습니다 (Wardrobe\\_parts)."));
}

// User settings: everything a user changes or checks without editing the INI.
static void settings_tab() {
    ImGui::Text("%s", kVersion);
    language_row();
    ImGui::Separator();
    ImGui::TextDisabled(T("Figure viewer: previous mod %s, next mod %s ([Keys] PreviousModKey, NextModKey)", "피규어 화면: 이전 모드 %s, 다음 모드 %s ([Keys] PreviousModKey, NextModKey)"),
                        figure_key_name(-1), figure_key_name(1));
    ImGui::TextDisabled(T("Panel key: %s ([Keys] PanelKey in RE6.Wardrobe.ini). Log: RE6.Wardrobe.log", "패널 키: %s (RE6.Wardrobe.ini의 [Keys] PanelKey). 로그: RE6.Wardrobe.log"), panel_key_name());
    ImGui::Separator();
    bool tone = tone_enabled();
    if (ImGui::Checkbox(T("Cutscenes: draw surfaces without a shader toned, not full bright###tone", "컷신: 셰이더가 없는 면을 최대 밝기 대신 톤을 낮춰 그리기###tone"), &tone)) {
        set_tone_enabled(tone);
        save_settings();
    }
    if (tone) {
        static int bright = -1;
        if (bright < 0)
            bright = tone_brightness();
        ImGui::SetNextItemWidth(fit(200));
        ImGui::SliderInt(T("Brightness (%)###bright", "밝기 (%)###bright"), &bright, 5, 200);
        if (ImGui::IsItemDeactivatedAfterEdit()) {
            set_tone_brightness(bright);
            bright = tone_brightness();
            save_settings();
        }
    }
    ImGui::TextDisabled("%s", tone ? T("Changes show at once.", "바로 적용됩니다.") : T("Off: such surfaces draw full bright, as the game does.", "끄면 게임처럼 그런 면을 최대 밝기로 그립니다."));
    ImGui::Separator();
    static int mb = -1; // [Cache] LimitMB: composed archives over it are deleted, least recently used first
    if (mb < 0)
        mb = cache_limit_mb();
    ImGui::SetNextItemWidth(fit(140));
    ImGui::InputInt(T("Cache limit (MB, 0: none)###cache", "캐시 한도 (MB, 0: 없음)###cache"), &mb, 512, 1024);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        set_cache_limit_mb(mb < 0 ? (mb = 0) : mb);
        save_settings();
        parts_changed();
    }
    if (cache_used_mb() >= 0)
        ImGui::TextWrapped(T("Cache: %d MB, of which %d MB are for the costumes chosen now", "현재 캐시 용량: %d MB (지금 고른 의상용 %d MB 포함)"), cache_used_mb(), cache_chosen_mb());
    if (ImGui::Button(T("Clear cache", "캐시 비우기")))
        parts_clear_cache();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Deletes the files in Wardrobe\\_cache that no choice needs now; just used ones go two minutes later.\n"
                                  "The files of every costume with an Outfit, colors, stockings or a body shape stay, worn or not, also over the limit.\n"
                                  "To free those, take the choice off costumes you do not wear.",
                                  "지금 고른 의상에 필요 없는 Wardrobe\\_cache의 파일을 지웁니다. 방금 쓴 파일은 2분 뒤에 지웁니다.\n"
                                  "옷, 색, 스타킹, 체형을 바꿔 둔 의상의 파일은 입고 있지 않아도, 한도를 넘어도 남습니다.\n"
                                  "그 용량을 줄이려면 입지 않는 의상의 선택을 원래대로 돌리세요."));
    ImGui::Separator();
    if (!story_shaders_missing())
        ImGui::TextUnformatted(T("Ultimate Shader Pack: found (story costumes available).", "Ultimate Shader Pack: 있음 (스토리 의상 사용 가능)."));
    else
        ImGui::TextColored(ImVec4(1, 0.75f, 0.3f, 1), shaders_approx() ? T("Ultimate Shader Pack: %d of %d stages missing (approximate shaders).", "Ultimate Shader Pack: 스테이지 %d/%d개 없음 (근사 셰이더).")
                                         : T("Ultimate Shader Pack: %d of %d stages missing (story costumes off).", "Ultimate Shader Pack: 스테이지 %d/%d개 없음 (스토리 의상 꺼짐)."),
                           story_shaders_missing(), kStagePackageCount);
    size_t fabrics = stocking_library(0).size(), patterns = stocking_library(1).size(), bands = stocking_library(2).size() + stocking_library(3).size();
    if (fabrics + patterns + bands)
        ImGui::Text(T("Stocking library: %u fabrics, %u patterns, %u bands.", "스타킹 라이브러리: 직물 %u, 무늬 %u, 밴드 %u."), (unsigned)fabrics, (unsigned)patterns, (unsigned)bands);
    else
        ImGui::TextColored(ImVec4(1, 0.75f, 0.3f, 1), T("Stocking library missing (Wardrobe\\_stockings_lib): plain stockings only.", "스타킹 라이브러리 없음 (Wardrobe\\_stockings_lib): 무늬 없는 스타킹만 됩니다."));
    ImGui::Text(T("Costume mods found: %u", "찾은 의상 모드: %u"), (unsigned)mod_variants().size());
    if (ImGui::Button(T("Check mods and shaders again", "모드와 셰이더 다시 확인")))
        scan_mods();
}

// Developer tab ([Debug] DeveloperMode=1): what the game is doing, for testing.
static void developer_tab() {
    GameView g = game_view();
    if (!g.valid) {
        ImGui::TextDisabled("No game data yet.");
    } else {
        ImGui::Text("Campaign mode: %s", g.story ? "yes" : "no");
        for (int i = 0; i < 8; i++)
            if (g.slots[i].character < kCharacters)
                ImGui::Text("Slot %d: %s, %s (story choice: %s)", i, kCharacterInfo[g.slots[i].character].key,
                            costume_label(g.slots[i].character, g.slots[i].costume).c_str(),
                            format_choice(g.slots[i].character, story_choice(g.slots[i].character)).c_str());
    }
    ImGui::Separator();
    ImGui::Text("Live painting: %s", live_ready() ? "ready" : "starting");
    std::string shown;
    for (const auto &c : shown_costumes())
        shown += std::string(shown.empty() ? "" : ", ") + kCharacterInfo[c.first].key + " " + costume_label(c.first, c.second);
    ImGui::TextWrapped("Costumes shown (painted live): %s", shown.empty() ? "none" : shown.c_str());
    ImGui::TextWrapped("Parts worker: %s", parts_status().c_str());
    ImGui::TextWrapped("Outfits: %s", outfit_status().c_str());
    ImGui::TextWrapped("Wear: %s", wear_status().c_str());
    bool stripes = stockings_debug();
    if (ImGui::Checkbox("Stockings: show the legs' coordinates", &stripes))
        set_stockings_debug(stripes);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Costumes with stocking data show the turn round the leg as a hue (red at the back, cyan at the front) "
                          "and a darker stripe every 5 units of length, in place of the stockings.");
    ImGui::Text("Stage shader packages without full shaders: %d", story_shaders_missing());
    ImGui::TextWrapped("Cutscene shaders: %s; %s", shader_rows_status().c_str(), fallback_tone_status().c_str());
    ImGui::Separator();
    ImGui::TextUnformatted("Costume archives opened (newest first):");
    for (const std::string &line : recent_loads())
        ImGui::BulletText("%s", line.c_str());
}

// While the figure viewer shows a figure: a shortcut to edit the costume each of its characters wears, in the
// Wardrobe tab, and the viewer's auto-rotate.
static bool figure_bar() {
    int open = figure_open();
    if (open < 0)
        return false;
    bool edit = false;
    ImGui::AlignTextToFramePadding();
    ImGui::Text(T("Figure %02d:", "피규어 %02d:"), open);
    for (const auto &v : figure_players()) {
        if (v[0] != open)
            continue;
        int c = v[1], choice = figure_choice(open, c);
        uint8_t id = (uint8_t)(choice < 0 ? v[2] : choice);
        const CharacterInfo &info = kCharacterInfo[c];
        for (int i = 0; i < info.costumeCount; i++)
            if (info.costumes[i].id == id) {
                ImGui::SameLine();
                std::string label = T("Edit ", "편집: ") + std::string(info.key) + " " + costume_label(c, id) + "##fig" + std::to_string(c);
                if (ImGui::SmallButton(label.c_str()))
                    panelCharacter = c, panelCostume = i, remember_panel(), edit = true;
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("%s", T("Opens this costume in the Wardrobe tab.", "이 의상을 옷장 탭에서 엽니다."));
            }
    }
    rotate_controls(T("Auto-rotate###figspin", "자동 회전###figspin"));
    ImGui::Separator();
    return edit;
}

// The panel's last line: how far the parts worker is with a change of any kind (a mod, an outfit, colors, stockings).
static void last_line() {
    const char *step;
    float done;
    if (!parts_progress(step, done)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(T("%s closes the panel.", "%s로 닫기"), panel_key_name());
        return;
    }
    const std::string name = step;
    if (uiKorean)
        step = name == "Painting" ? "색 입히는 중" : name == "Saving for later loads" ? "다음 로드용으로 저장 중" : "준비 중";
    char overlay[64];
    snprintf(overlay, sizeof overlay, "%s %d%%", step, (int)(done * 100));
    ImGui::ProgressBar(done, ImVec2(-FLT_MIN, 0), overlay);
}

void draw_panel() {
    uiKorean = want_korean();
    ImGui::SetNextWindowSize(ImVec2(520, 440), ImGuiCond_FirstUseEver);
    char title[64];
    snprintf(title, sizeof title, "RE6 Wardrobe (%s)###wardrobe", panel_key_name());
    if (!ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        return ImGui::End();
    const float body = std::max(1.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y * 2);
    ImGui::BeginChild("body", ImVec2(0, body)); // scrolls; the last line stays
    bool toWardrobe = figure_bar();
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem(T("Wardrobe###wardrobe", "옷장###wardrobe"), nullptr, toWardrobe ? ImGuiTabItemFlags_SetSelected : 0)) {
            wardrobe_tab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(T("Costumes###costumes", "의상###costumes"))) {
            costumes_tab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(T("Settings###settings", "설정###settings"))) {
            settings_tab();
            ImGui::EndTabItem();
        }
        if (developer_mode() && ImGui::BeginTabItem(T("Developer###developer", "개발자###developer"))) {
            developer_tab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::Separator();
    ImGui::PushTextWrapPos(0); // wrapped at the window's edge: one long line would widen the panel
    ImGui::TextDisabled("%s", live_ready() ? T("Body shape, Parts, Tint, Preset, Stockings and a mod that changes only textures show at once on the costume worn now; other mods, an outfit, wear or a story costume at the next load.",
                                               "체형, 파츠, 틴트, 프리셋, 스타킹, 텍스처만 바꾸는 모드는 지금 입은 의상에 바로 보입니다. 다른 모드, 옷, 손상, 스토리 의상은 다음 로드부터 보입니다.")
                                           : T("Changes show the next time the game loads the costume (checkpoint, continue or chapter).",
                                               "바꾼 것은 게임이 다음에 의상을 불러올 때 보입니다 (체크포인트, 이어하기, 챕터)."));
    ImGui::PopTextWrapPos();
    const float content = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y;
    ImGui::EndChild();
    ImGui::Separator();
    last_line();
    grow_window(ImGui::GetWindowHeight() - body + content);
    ImGui::End();
}

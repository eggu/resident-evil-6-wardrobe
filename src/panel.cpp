// The F8 panel: the window with its Wardrobe tab (wardrobe_tab.cpp), Campaigns & figures and Settings.
#include "wardrobe.h"
#include "shader_pack.h"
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
bool want_korean() {
    if (language < 0)
        language = read_language();
    return korean_font_ready() && (language == 1 || (language == 2 && PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_KOREAN));
}
static void language_row() {
    labeled_row(T("Language", "언어"));
    std::vector<std::string> names{"English", korean_font_ready() ? "한국어" : "(no Korean font)", T("Windows language", "Windows 언어")};
    const int chosen = choice_buttons("language", names, language);
    if (chosen < 0 || (chosen == 1 && !korean_font_ready()))
        return;
    language = chosen;
    std::string v = language == 0 ? "en" : language == 1 ? "ko" : "auto";
    ini_put("Panel", "Language", &v);
    save_settings();
}

// ---- Campaigns & figures: the costume each character wears in the campaigns (cutscenes included: their models follow
// the choice, costumes.h chosen_model_path) and each figure of the figure viewer shows (figures.cpp), with how that
// costume is dressed now; the row clicked gets its costumes under the table ----
static int storyRow = -1, figureRow = -1; // the character, the figure being given a costume; -1: none
static int figureCharacter = -1;
static bool list_table(const char *id, const char *first, const char *second) {
    if (!ImGui::BeginTable(id, 3, ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_NoSavedSettings))
        return false;
    ImGui::TableSetupColumn(first, 0, 18);
    ImGui::TableSetupColumn(second, 0, 34);
    ImGui::TableSetupColumn(T("Dressed now (click: Wardrobe tab)", "지금 꾸밈 (누르면 옷장으로)"), 0, 48);
    ImGui::TableHeadersRow();
    return true;
}
static void text_cell(const char *text, ImGuiCol color) { // in line with table_cell (AlignTextToFramePadding would move the row's cells down)
    ImGui::TableNextColumn();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetStyle().FramePadding.y);
    ImGui::TextColored(ImGui::GetStyleColorVec4(color), "%s", text);
}
static void dressed_cell(int character, uint8_t costume) { // its preset, else its mod or outfit
    if (costume == kGameDefault)
        return text_cell(T("by chapter", "챕터마다 다름"), ImGuiCol_TextDisabled);
    const CostumeLook &look = costume_look(character, costume);
    const int column = look.plain[kColumnPreset] ? kColumnMod : kColumnPreset;
    if (table_cell("dressed", look.text[column], look.plain[column], false))
        open_costume(character, costume);
}
// The costumes to choose from, `first` in front of them (the game's own choice). The one clicked, kNoChoice: none.
static const int kNoChoice = -2, kFirst = -1;
static int costume_choice(int character, int chosen, const char *first, const std::map<int, std::string> &cannot = {}) {
    std::vector<std::string> names{first};
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        names.push_back(costume_label(character, kCharacterInfo[character].costumes[i].id));
    int clicked = kNoChoice;
    if (!begin_list("costumes", widest(names), (int)names.size()))
        return clicked;
    for (int i = 0; i < (int)names.size(); i++) {
        const int id = i ? kCharacterInfo[character].costumes[i - 1].id : kFirst;
        const auto why = cannot.find(id);
        ImGui::TableNextColumn();
        ImGui::BeginDisabled(why != cannot.end());
        if (list_entry(names[i].c_str(), id == chosen) && id != chosen)
            clicked = id;
        ImGui::EndDisabled();
        if (why != cannot.end() && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip(T("This figure cannot wear it: %s.", "이 피규어에는 입힐 수 없습니다: %s."), why->second.c_str());
    }
    end_list();
    return clicked;
}
static bool shader_notice() { return ini_get("Panel", "ShaderNotice") != "0"; }
static void set_shader_notice(bool on) {
    static const std::string off = "0";
    ini_put("Panel", "ShaderNotice", on ? nullptr : &off);
    save_settings();
}
static void shader_pack_note() {
    if (!story_shaders_missing() || (story_shaders_ready() && !shader_notice())) // it stays where the list below is off for want of the pack
        return;
    ImGui::TextColored(ImVec4(1, 0.75f, 0.3f, 1), T("Needs the Ultimate Shader Pack (%d of %d stages missing).", "Ultimate Shader Pack이 필요합니다 (스테이지 %d/%d개 없음)."), story_shaders_missing(),
                       kStagePackageCount);
    ImGui::TextWrapped("%s", T("Without it, a costume from another chapter uses approximate shaders: some surfaces may shine or light "
                               "differently. Install the Ultimate Shader Pack (Nexus Mods, Resident Evil 6 mod 730) with Fluffy Mod "
                               "Manager, then press Check again.",
                               "없으면 다른 챕터의 의상에 근사 셰이더를 씁니다. 일부 면의 광택이나 조명이 다를 수 있습니다. Ultimate "
                               "Shader Pack(Nexus Mods, Resident Evil 6 모드 730)을 Fluffy Mod Manager로 설치한 뒤 다시 확인을 누르세요."));
    if (ImGui::Button(T("Check again", "다시 확인")))
        scan_mods();
    if (!story_shaders_ready())
        return;
    ImGui::SameLine();
    if (ImGui::Button(T("Hide", "숨기기")))
        set_shader_notice(false);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Settings, Installed shows it again.", "설정 탭의 설치 상태에서 다시 표시할 수 있습니다."));
}
static void campaigns_section() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(T("Campaigns and cutscenes", "캠페인과 컷신"));
    hint(T("The costume each character wears in the campaigns, dressed as in the Wardrobe tab; cutscenes show it too. It shows from the next chapter, checkpoint or continue.",
           "캠페인에서 캐릭터마다 입을 의상입니다. 옷장 탭에서 꾸민 대로 나오고 컷신에도 나옵니다. 다음 챕터, 체크포인트, 이어하기부터 보입니다."));
    shader_pack_note();
    ImGui::BeginDisabled(!story_shaders_ready());
    if (list_table("story", T("Character", "캐릭터"), T("Wears", "입을 의상"))) {
        for (int c = 0; c < kCharacters; c++) {
            const uint8_t choice = saved_story_choice(c);
            ImGui::PushID(c);
            ImGui::TableNextRow();
            text_cell(kCharacterInfo[c].key, ImGuiCol_Text);
            if (table_cell("costume", choice == kGameDefault ? T("game default", "게임 기본") : costume_short(c, choice), choice == kGameDefault, storyRow == c))
                storyRow = storyRow == c ? -1 : c, figureRow = -1, opened();
            dressed_cell(c, choice);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    if (storyRow >= 0) {
        const uint8_t choice = saved_story_choice(storyRow);
        ImGui::PushID(storyRow);
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s:", kCharacterInfo[storyRow].key);
        const int to = costume_choice(storyRow, choice == kGameDefault ? kFirst : choice, T("game default", "게임 기본"));
        if (to != kNoChoice)
            set_story_choice(storyRow, to == kFirst ? kGameDefault : (uint8_t)to), save_settings();
        ImGui::PopID();
    }
    bool deborah = deborah_outfit();
    if (ImGui::Checkbox(T("Helena keeps her outfit while carrying Deborah (Leon 2-6)###deborah", "헬레나가 데보라를 업을 때도 고른 의상 입기 (레온 2-6)###deborah"), &deborah))
        set_deborah_outfit(deborah), save_settings();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: the game's own costume there. Shows the next time that stage loads.", "끄면 그 구간에서만 게임 원래 의상을 입습니다. 그 스테이지를 다시 불러올 때 바뀝니다."));
    ImGui::EndDisabled();
}
// The viewer's idle spin and an outfit's cloth, also above the tabs while a figure is open; how fast it spins and how
// long after the player let go.
static void rotate_checks() {
    bool spin = figure_auto_rotate(), cloth = figure_cloth();
    if (ImGui::Checkbox(T("Auto-rotate###spin", "자동 회전###spin"), &spin))
        set_figure_auto_rotate(spin), save_settings();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: a figure stays as you turned it in the viewer.", "끄면 뷰어에서 피규어가 돌려 둔 방향 그대로 있습니다."));
    ImGui::SameLine();
    if (ImGui::Checkbox(T("Cloth sways###cloth", "천 흔들림###cloth"), &cloth))
        set_figure_cloth(cloth), save_settings();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Off: an outfit's cloth hangs still as the figure turns.", "끄면 피규어를 돌려도 의상의 천이 늘어진 채 가만히 있습니다."));
}
static void rotate_rows() {
    if (!figure_auto_rotate() || !begin_rows("rotate"))
        return;
    float speed = figure_rotate_speed(), delay = figure_rotate_delay();
    labeled_row(T("Rotation speed", "회전 속도"));
    bool changed = ImGui::SliderFloat("##speed", &speed, figures::kSpeedMin, figures::kSpeedMax, "%.2fx", ImGuiSliderFlags_AlwaysClamp);
    bool done = ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("1.00x: as the game turns it.", "1.00x: 게임 원래 속도입니다."));
    labeled_row(T("Starts after", "시작까지 대기"));
    changed |= ImGui::SliderFloat("##delay", &delay, 0, figures::kDelayMax, T("%.0f s", "%.0f초"), ImGuiSliderFlags_AlwaysClamp);
    done |= ImGui::IsItemDeactivatedAfterEdit();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("How long after you last turned the figure it starts to turn by itself. The game waits 10 seconds.",
                                  "피규어에서 손을 뗀 뒤 스스로 돌기 시작할 때까지의 시간입니다. 게임 기본값은 10초입니다."));
    ImGui::EndTable();
    if (changed)
        set_figure_rotate(speed, delay);
    if (done)
        save_settings();
}
// A costume a figure cannot wear (a material the figure names is not in it) is grayed out, with why on hover: read from
// the game's archives the first time the figure is chosen.
static const std::map<int, std::string> &figure_cannot(int figure, int character) {
    static std::map<int, std::map<int, std::string>> known;
    const int key = figure << 8 | character;
    auto it = known.find(key);
    if (it != known.end())
        return it->second;
    std::map<int, std::string> &no = known[key];
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++) {
        const int id = kCharacterInfo[character].costumes[i].id;
        std::string why;
        if (!figure_can_wear(figure, character, id, why))
            no[id] = why;
    }
    return no;
}
static std::string as_shipped(int character, int costume) { return T("game's (", "게임대로 (") + costume_short(character, (uint8_t)costume) + ")"; }
static void figures_section() {
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(T("Figures", "피규어"));
    if (!figures_ready())
        return ImGui::TextDisabled("%s", T("Not available with this version of the game.", "이 게임 버전에서는 쓸 수 없습니다."));
    hint(T("The costume each figure of the figure viewer shows, dressed as in the Wardrobe tab. A figure open in the viewer loads again to show it.",
           "피규어 뷰어의 피규어마다 보여 줄 의상입니다. 옷장 탭에서 꾸민 대로 나옵니다. 뷰어에 열린 피규어는 다시 불러와 보여 줍니다."));
    const std::vector<std::array<int, 3>> players = figure_players();
    const int open = figure_open();
    int count[kCharacters] = {};
    for (const auto &v : players) {
        count[v[1]]++;
        if (figureCharacter < 0 && v[0] == open)
            figureCharacter = v[1];
    }
    std::vector<std::string> names;
    std::vector<int> characters;
    int chosen = -1;
    for (int c = 0; c < kCharacters; c++) {
        if (!count[c])
            continue;
        if (figureCharacter < 0)
            figureCharacter = c;
        chosen = c == figureCharacter ? (int)names.size() : chosen;
        names.push_back(std::string(kCharacterInfo[c].key) + " " + std::to_string(count[c])), characters.push_back(c);
    }
    if (const int to = choice_buttons("who", names, chosen); to >= 0)
        figureCharacter = characters[to], figureRow = -1, opened();
    ImGui::BeginDisabled(!story_shaders_ready()); // another costume may need shaders the viewer's package lacks
    int shipped = -1;
    if (list_table("figures", T("Figure", "번호"), T("Shows", "보여 줄 의상"))) {
        for (const auto &v : players) {
            const int figure = v[0], c = v[1], choice = figure_choice(figure, c);
            if (c != figureCharacter)
                continue;
            char number[32];
            snprintf(number, sizeof number, figure == open ? T("%02d open", "%02d 열림") : "%02d", figure);
            ImGui::PushID(figure);
            ImGui::TableNextRow();
            text_cell(number, figure == open ? ImGuiCol_PlotHistogram : ImGuiCol_Text);
            if (table_cell("costume", choice < 0 ? as_shipped(c, v[2]) : costume_short(c, (uint8_t)choice), choice < 0, figureRow == figure))
                figureRow = figureRow == figure ? -1 : figure, storyRow = -1, opened();
            dressed_cell(c, (uint8_t)(choice < 0 ? v[2] : choice));
            ImGui::PopID();
            shipped = figure == figureRow ? v[2] : shipped;
        }
        ImGui::EndTable();
    }
    if (figureRow >= 0 && shipped >= 0) {
        ImGui::PushID(figureRow);
        ImGui::AlignTextToFramePadding();
        ImGui::Text(T("Figure %02d, %s:", "피규어 %02d, %s:"), figureRow, kCharacterInfo[figureCharacter].key);
        const int to = costume_choice(figureCharacter, figure_choice(figureRow, figureCharacter), as_shipped(figureCharacter, shipped).c_str(), figure_cannot(figureRow, figureCharacter));
        if (to != kNoChoice)
            set_figure_choice(figureRow, figureCharacter, to == shipped ? kFirst : to);
        ImGui::PopID();
    }
    ImGui::EndDisabled();
    rotate_checks();
    rotate_rows();
}

// ---- Settings: everything a user changes or checks without editing the INI ----
static void heading(const char *text, const char *more = nullptr) {
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(text);
    if (more)
        hint(more);
}
// The current key and a button that waits for the next key pressed.
static void shortcut_rows() {
    const char *labels[kKeyCount] = {T("Open the panel", "창 열기"), T("Previous mod", "이전 모드"), T("Next mod", "다음 모드")};
    for (int k = 0; k < kKeyCount; k++) {
        ImGui::PushID(k);
        labeled_row(labels[k]);
        ImGui::AlignTextToFramePadding();
        const std::string now = k == kKeyPanel ? panel_key_name() : figure_key_name(k == kKeyPrevious ? -1 : 1);
        const bool waiting = binding_key() == k, off = lower(now) == "off";
        if (waiting)
            ImGui::TextUnformatted(binding_key_taken() ? T("Another shortcut has that key", "다른 단축키가 쓰는 키입니다") : T("Press a key (Esc: cancel)", "키를 누르세요 (Esc: 취소)"));
        else
            ImGui::TextUnformatted(off ? T("off", "끔") : now.c_str());
        ImGui::SameLine(ImGui::GetFontSize() * 16);
        if (ImGui::Button(waiting ? T("Cancel###change", "취소###change") : T("Change###change", "변경###change")))
            start_binding(waiting ? kKeyNone : k);
        if (k != kKeyPanel && !off && !waiting) {
            flow(button_width(T("Turn off", "끄기")));
            if (ImGui::Button(T("Turn off", "끄기")))
                turn_off_key(k);
        }
        ImGui::PopID();
    }
}
static void wet_section() {
    heading(T("Wet clothes", "젖은 옷"), T("Where the game wets clothes, costume mods get wet and dry again too, and skin shines where it does with the game's costumes. Off: costume mods stay as they are in water, and the game's costumes get wet and shine only where the game has them do so. Wetness works either way. Shows at once.",
                                       "게임이 옷을 적시는 곳에서 의상 모드도 젖었다가 마르고, 피부가 번들거리는 챕터에서는 똑같이 번들거립니다. 끄면 의상 모드는 물에 들어가도 그대로이고, 게임 의상은 원래 게임대로만 젖고 번들거립니다. 젖음 슬라이더는 계속 쓸 수 있습니다. 바로 보입니다."));
    bool wet = wet_automatic();
    if (ImGui::Checkbox(T("Costume mods get wet by themselves###autowet", "의상 모드 자동 젖음###autowet"), &wet))
        set_wet_automatic(wet), save_settings();
}
static void cutscene_section() {
    heading(T("Cutscenes", "컷신"), T("Surfaces the game has no shader for draw toned instead of full bright white. Shows at once. Off: as the game does.",
                                       "게임에 셰이더가 없는 면이 최대 밝기로 하얗게 보이는 것을 막습니다. 바로 보입니다. 끄면 게임 그대로 그립니다."));
    bool tone = tone_enabled();
    if (ImGui::Checkbox(T("Tone down surfaces without a shader###tone", "셰이더가 없는 면 어둡게###tone"), &tone))
        set_tone_enabled(tone), save_settings();
    if (!tone || !begin_rows("tone"))
        return;
    static int bright = -1;
    if (bright < 0)
        bright = tone_brightness();
    labeled_row(T("Brightness", "밝기"));
    ImGui::SliderInt("##bright", &bright, 5, 200, "%d %%", ImGuiSliderFlags_AlwaysClamp);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        set_tone_brightness(bright);
        bright = tone_brightness();
        save_settings();
    }
    ImGui::EndTable();
}
static void cache_section() {
    heading(T("Cache", "캐시"), T("The costumes made for your choices, in Wardrobe\\_cache. Over the limit, the least recently used go first.",
                                   "고른 대로 만들어 둔 의상 파일입니다(Wardrobe\\_cache). 한도를 넘으면 오래 안 쓴 것부터 지웁니다."));
    const int used = cache_used_mb(), limit = cache_limit_mb();
    if (used >= 0) {
        if (limit > 0)
            ImGui::ProgressBar(std::min(1.0f, used / (float)limit), ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() / 2), "");
        ImGui::Text(T("%d MB, %d MB of it for the costumes chosen now", "%d MB 사용 (지금 고른 의상용 %d MB)"), used, cache_chosen_mb());
    }
    if (!begin_rows("cache"))
        return;
    static int mb = -1; // [Cache] LimitMB
    if (mb < 0)
        mb = limit;
    labeled_row(T("Limit (MB)", "한도 (MB)"));
    const char *clear = T("Clear cache", "캐시 비우기");
    ImGui::SetNextItemWidth(fit(140));
    ImGui::InputInt("##limit", &mb, 512, 1024);
    if (ImGui::IsItemDeactivatedAfterEdit()) {
        set_cache_limit_mb(mb < 0 ? (mb = 0) : mb);
        save_settings();
        parts_changed();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("0: no limit", "0: 한도 없음"));
    flow(button_width(clear));
    if (ImGui::Button(clear))
        parts_clear_cache();
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Deletes the files in Wardrobe\\_cache that no choice needs now; just used ones go two minutes later.\n"
                                  "The files of every costume with an outfit, colors, stockings or a body shape stay, worn or not, also over the limit.\n"
                                  "To free those, take the choice off costumes you do not wear.",
                                  "지금 고른 의상에 필요 없는 Wardrobe\\_cache의 파일을 지웁니다. 방금 쓴 파일은 2분 뒤에 지웁니다.\n"
                                  "옷, 색, 스타킹, 체형을 바꿔 둔 의상의 파일은 입고 있지 않아도, 한도를 넘어도 남습니다.\n"
                                  "그 용량을 줄이려면 입지 않는 의상의 선택을 원래대로 돌리세요."));
    ImGui::EndTable();
}
static void installed_section() {
    heading(T("Installed", "설치 상태"));
    if (!begin_rows("installed"))
        return;
    const ImVec4 missing(1, 0.75f, 0.3f, 1);
    labeled_row(T("Shader pack", "셰이더 팩"));
    ImGui::PushTextWrapPos(0);
    if (!story_shaders_missing())
        ImGui::TextUnformatted(T("found (story costumes available)", "있음 (스토리 의상 사용 가능)"));
    else
        ImGui::TextColored(missing, shaders_approx() ? T("%d of %d stages missing (approximate shaders)", "스테이지 %d/%d개 없음 (근사 셰이더)") : T("%d of %d stages missing (story costumes off)", "스테이지 %d/%d개 없음 (스토리 의상 꺼짐)"),
                           story_shaders_missing(), kStagePackageCount);
    if (story_shaders_missing() && story_shaders_ready() && !shader_notice()) {
        flow(button_width(T("Show the notice", "안내 다시 표시")));
        if (ImGui::SmallButton(T("Show the notice", "안내 다시 표시")))
            set_shader_notice(true);
    }
    labeled_row(T("Stockings", "스타킹"));
    const size_t fabrics = stocking_library(0).size(), patterns = stocking_library(1).size(), bands = stocking_library(2).size() + stocking_library(3).size();
    if (fabrics + patterns + bands)
        ImGui::Text(T("%u fabrics, %u patterns, %u bands", "직물 %u, 무늬 %u, 밴드 %u"), (unsigned)fabrics, (unsigned)patterns, (unsigned)bands);
    else
        ImGui::TextColored(missing, "%s", T("library missing (Wardrobe\\_stockings_lib): plain stockings only", "라이브러리 없음 (Wardrobe\\_stockings_lib): 무늬 없는 스타킹만 됩니다"));
    labeled_row(T("Costume mods", "의상 모드"));
    ImGui::Text(T("%u found", "%u개"), (unsigned)mod_variants().size());
    ImGui::PopTextWrapPos();
    ImGui::EndTable();
    if (ImGui::Button(T("Check mods and shaders again", "모드와 셰이더 다시 확인")))
        scan_mods();
    ImGui::TextDisabled(T("%s, log: RE6.Wardrobe.log", "%s, 로그: RE6.Wardrobe.log"), kVersion);
}
static void settings_tab() {
    if (begin_rows("language")) {
        language_row();
        ImGui::EndTable();
    }
    heading(T("Shortcuts", "단축키"), T("The previous and the next mod: with a figure open in the viewer, for the costume it wears.", "이전 모드와 다음 모드는 피규어 뷰어에 피규어가 열려 있을 때 그 의상의 모드를 바꿉니다."));
    if (begin_rows("shortcuts")) {
        shortcut_rows();
        ImGui::EndTable();
    }
    if (wet_ready())
        wet_section();
    cutscene_section();
    cache_section();
    installed_section();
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
    ImGui::TextWrapped("Figures: %s", figure_status().c_str());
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

// While the figure viewer shows a figure: a shortcut to edit the costume each of its characters wears, and the viewer's
// two switches, in a line above the tabs.
static void figure_bar() {
    const int open = figure_open();
    if (open < 0)
        return;
    ImGui::AlignTextToFramePadding();
    ImGui::Text(T("Figure %02d", "피규어 %02d"), open);
    for (const auto &v : figure_players()) {
        if (v[0] != open)
            continue;
        const int c = v[1], choice = figure_choice(open, c);
        const uint8_t id = (uint8_t)(choice < 0 ? v[2] : choice);
        const std::string name = std::string(kCharacterInfo[c].key) + " " + costume_short(c, id), label = (uiKorean ? name + " 편집" : "Edit " + name) + "##fig" + std::to_string(c);
        flow(button_width(label.c_str()));
        if (ImGui::Button(label.c_str()))
            open_costume(c, id);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Opens this costume in the Wardrobe tab.", "이 의상을 옷장 탭에서 엽니다."));
    }
    flow(ImGui::CalcTextSize(T("Auto-rotate Cloth sways", "자동 회전 천 흔들림")).x + ImGui::GetFrameHeightWithSpacing() * 2);
    rotate_checks();
    ImGui::Separator();
}

// The panel's last line: what the parts worker makes after a change of any kind (a mod, an outfit, colors, stockings),
// and for which costume: it can be another than the one on the panel, whose mod's files changed.
static void last_line() {
    const char *step;
    float done;
    int character, costume;
    if (!parts_progress(step, done, character, costume)) {
        ImGui::AlignTextToFramePadding();
        ImGui::TextDisabled(T("%s closes the panel.", "%s로 닫기"), panel_key_name());
        return;
    }
    const std::string name = step;
    if (uiKorean)
        step = name == "Painting" ? "색 입히는 중" : name == "Saving for later loads" ? "다음 로드용으로 저장 중" : "준비 중";
    const std::string who = costume < 0 ? kCharacterInfo[character].key : costume_name(character, (uint8_t)costume);
    char overlay[128];
    snprintf(overlay, sizeof overlay, "%s: %s %d%%", who.c_str(), step, (int)(done * 100));
    ImGui::ProgressBar(done, ImVec2(-FLT_MIN, 0), overlay);
}

void draw_panel() {
    uiKorean = want_korean();
    costume_looks_frame();
    const ImVec2 screen = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowSize(ImVec2(std::min(620.0f, screen.x), std::min(600.0f, screen.y)), ImGuiCond_FirstUseEver);
    char title[64];
    snprintf(title, sizeof title, "RE6 Wardrobe (%s)###wardrobe", panel_key_name());
    if (!ImGui::Begin(title, nullptr, ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        return ImGui::End();
    const float body = std::max(1.0f, ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeight() - ImGui::GetStyle().ItemSpacing.y * 2);
    ImGui::BeginChild("body", ImVec2(0, body)); // scrolls; the last line stays
    figure_bar();
    bool settings = false;
    if (ImGui::BeginTabBar("tabs")) {
        const bool asked = wardrobeAsked;
        wardrobeAsked = false;
        if (ImGui::BeginTabItem(T("Wardrobe###wardrobe", "옷장###wardrobe"), nullptr, asked ? ImGuiTabItemFlags_SetSelected : 0)) {
            wardrobe_tab();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(T("Campaigns & figures###costumes", "캠페인·피규어###costumes"))) {
            campaigns_section();
            ImGui::Spacing();
            ImGui::Separator();
            figures_section();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem(T("Settings###settings", "설정###settings"))) {
            settings = true;
            settings_tab();
            ImGui::EndTabItem();
        }
        if (developer_mode() && ImGui::BeginTabItem(T("Developer###developer", "개발자###developer"))) {
            developer_tab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    if (!settings && binding_key() != kKeyNone)
        start_binding(kKeyNone); // another tab: waits for no key unseen
    const float content = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y;
    ImGui::EndChild();
    const float grown = lists_frame(body - content); // the lists' share of the room there was: no reason for a taller window
    ImGui::Separator();
    last_line();
    grow_window(ImGui::GetWindowHeight() - body + content - grown);
    ImGui::End();
}

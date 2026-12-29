// The Wardrobe tab's editor of a costume's parts, or of its tints. Parts: a row per part with its
// switch, color and opacity, a right click on its name to reset it, the parts of a kind under one heading (part_data.h
// part_kind); a group row folds its members away and gives them
// what was changed on it; the skin group only while the costume is the game's own (a mod's skin is its own). Tint: one
// texture of the costume at a time, a color filter, a brightness and an opacity. Every change is saved when the mouse
// is let go, and the worker composes again.
#include <cfloat>
#include <cmath>
#include <cstring>
#include "imgui.h"
#include "tints.h"
#include "ui_flow.h"
#include "ui_text.h"
#include "wardrobe.h"

struct UiPart {
    PartState state;
    bool group = false, dirty = false;
};
static std::map<int, std::vector<UiPart>> shown; // render thread: costume -> parts as the panel edits them
static void saved_changed() {
    save_settings();
    parts_changed();
    shown.clear(); // a reset gives back what the worn mod brings
}
static std::string section_of(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    return parts_section(kCharacterInfo[character].key, info ? info->suffix : "") + look_tag(character, costume);
}
// The panel's copy of a costume's states, read from the INI (again after a preset is applied: parts_panel_reload).
static std::vector<UiPart> &ui_parts(int character, uint8_t costume, const std::vector<PartDef> &defs) {
    static std::map<int, std::pair<const std::vector<PartDef> *, std::string>> listOf; // the list and the mod's hair the rows were made for (an outfit's change)
    const auto now = std::make_pair(&defs, section_of(character, costume) + outfit_hair(character, costume));
    auto it = shown.find(character << 8 | costume);
    if (it != shown.end() && it->second.size() == defs.size() && listOf[character << 8 | costume] == now)
        return it->second;
    listOf[character << 8 | costume] = now;
    std::vector<UiPart> list;
    std::vector<PartState> states = part_states(character, costume);
    for (size_t i = 0; i < defs.size(); i++)
        list.push_back(UiPart{i < states.size() ? states[i] : part_default(defs[i]), defs[i].textures.empty(), false});
    return shown[character << 8 | costume] = list;
}
void parts_panel_reload() { shown.clear(); }

static void save_part(const std::string &section, const PartDef &d, UiPart &p) {
    p.dirty = false;
    std::string value = part_state_format(p.state.on, p.state.rgb, p.state.opacity, p.state.hidden, p.state.place);
    ini_put(section, d.name, &value);
}
enum { kChangedOn = 1, kChangedColor = 2, kChangedOpacity = 4, kChangedHidden = 8, kChangedPlace = 16 };
// A part's switch, color and opacity; puts what was changed on the part and says which.
static int part_controls(UiPart &p) {
    bool isOn = p.state.on;
    float rgb[3] = {p.state.rgb[0], p.state.rgb[1], p.state.rgb[2]}, percent = p.state.opacity * 100;
    float slider = ImGui::CalcTextSize("100%").x + ImGui::GetStyle().FramePadding.x * 4;
    int changed = ImGui::Checkbox("##on", &isOn) ? kChangedOn : 0;
    flow(60 + slider + ImGui::GetStyle().ItemSpacing.x); // the color and the slider beside it wrap together
    ImGui::SetNextItemWidth(-(slider + ImGui::GetStyle().ItemSpacing.x));
    changed |= ImGui::ColorEdit3("##color", rgb) ? kChangedColor : 0;
    flow(slider - 1);
    ImGui::SetNextItemWidth(-FLT_MIN);
    changed |= ImGui::SliderFloat("##opacity", &percent, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp) ? kChangedOpacity : 0;
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Opacity: 0% keeps the original colors, 100% shows the full recolor.", "불투명도: 0%는 원래 색, 100%는 바꾼 색을 그대로 보여 줍니다."));
    if (changed) {
        p.state.on = isOn, p.dirty = true;
        memcpy(p.state.rgb, rgb, sizeof rgb);
        p.state.opacity = (int)(percent + 0.5f) / 100.0f; // whole percents, as the INI keeps them
    }
    return changed;
}
// Back to how it is with no row (part_default), and no saved row of its own.
static void reset_part(const std::string &section, const PartDef &d, UiPart &p) {
    p.state = part_default(d), p.dirty = false;
    std::string off = part_reset_row(d, ini_rows(section)); // under a group with a row: an "off" row, else its row comes back
    ini_put(section, d.name, off.empty() ? nullptr : &off);
}
static bool reset_menu() {
    bool reset = false;
    if (ImGui::BeginPopupContextItem("reset")) {
        reset = ImGui::MenuItem(T("Reset", "초기화"));
        ImGui::EndPopup();
    }
    return reset;
}
// Where a part with Move= sits, off its place on this wearer: 0 is where the costume puts it.
static bool place_controls(UiPart &p) {
    if (!ImGui::TreeNode(T("Position###place", "위치 조정###place")))
        return false;
    bool moved = false;
    PartPlace &at = p.state.place;
    auto slider = [&](const char *id, float &v, float middle, float range, const char *format, float step) {
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (ImGui::SliderFloat(id, &v, middle - range, middle + range, format, ImGuiSliderFlags_AlwaysClamp))
            v = std::round(v / step) * step, v = v == 0 ? 0 : v, moved = true; // as the INI keeps it, no minus zero
    };
    slider("##up", at.up, 0, kPlaceShift, T("up %+.1f cm", "위 %+.1f cm"), 0.1f);
    slider("##ahead", at.ahead, 0, kPlaceShift, T("forward %+.1f cm", "앞 %+.1f cm"), 0.1f);
    slider("##tilt", at.tilt, 0, kPlaceTilt, T("tilt back %+.0f deg", "뒤로 기울기 %+.0f도"), 1);
    slider("##size", at.size, 100, kPlaceSize, T("size %.0f%%", "크기 %.0f%%"), 1);
    if (!at.none() && ImGui::SmallButton(T("Back to its place", "원래 위치로")))
        at = PartPlace(), moved = true;
    ImGui::TreePop();
    p.dirty = p.dirty || moved;
    return moved;
}
// What parts.ini lets be done to the part's meshes: Hide=1 (a top, a scarf, a weapon...: not drawn, what is under it shows), Move=. Says which was.
static int mesh_controls(const PartDef &d, UiPart &p) {
    int changed = 0;
    if (d.hideable) {
        if (ImGui::Checkbox(T("Hide", "숨기기"), &p.state.hidden))
            p.dirty = true, changed = kChangedHidden;
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", d.covers ? T("Takes this part off the model, while the outfit's own is shown in its place.", "의상의 모자가 보이는 동안 이 부위를 모델에서 뺍니다.")
                                             : T("Takes this part off the model.", "이 부위를 모델에서 뺍니다."));
    }
    return changed | (d.movable && place_controls(p) ? kChangedPlace : 0);
}
static bool part_row(const std::string &section, const PartDef &d, UiPart &p, bool mesh = true, bool own = false) { // mesh: its group's row does not hide or move it; own: as the worn mod brings it
    bool saved = false;
    ImGui::PushID(d.name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::Selectable(d.name.c_str(), false); // a label that takes a right click
    if (reset_menu()) {
        const PartState was = p.state;
        reset_part(section, d, p), saved = true;
        p.state.hidden = mesh ? p.state.hidden : was.hidden, p.state.place = mesh ? p.state.place : was.place;
        if (!mesh && part_changed(d, p.state)) // its group's row says these
            save_part(section, d, p);
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    part_controls(p);
    if (mesh)
        mesh_controls(d, p);
    if (own || (!d.start.empty() && !part_changed(d, p.state)))
        ImGui::TextDisabled("%s", T("This mod's own", "이 모드의 기본값"));
    if (p.dirty && !ImGui::IsAnyMouseDown()) // a drag ended, a picker closed: save once
        save_part(section, d, p), saved = true;
    ImGui::PopID();
    return saved;
}
// A group: its switch, color or opacity goes to every member, only the value that was changed; with Hide= or Move= of its own (a hat and what
// is on it) its row does that for the member that has them.
static bool group_rows(const std::string &section, const std::vector<PartDef> &defs, std::vector<UiPart> &parts, size_t g) {
    bool saved = false;
    ImGui::PushID(defs[g].name.c_str());
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    bool open = open_section((defs[g].name + "###" + defs[g].name).c_str());
    if (reset_menu()) {
        reset_part(section, defs[g], parts[g]), saved = true;
        for (size_t m = 0; m < defs.size(); m++)
            if (defs[m].group == defs[g].name)
                reset_part(section, defs[m], parts[m]);
    }
    ImGui::TableNextColumn();
    ImGui::SetNextItemWidth(-FLT_MIN);
    for (size_t m = 0; m < defs.size(); m++) // as it was left on the member's own row
        if (defs[m].group == defs[g].name && defs[m].hideable)
            parts[g].state.hidden = defs[g].hideable && parts[m].state.hidden, parts[g].state.place = defs[g].movable ? parts[m].state.place : PartPlace();
    int changed = part_controls(parts[g]);
    changed |= mesh_controls(defs[g], parts[g]);
    for (size_t m = 0; m < defs.size(); m++)
        if (defs[m].group == defs[g].name && changed) {
            PartState &s = parts[m].state, &from = parts[g].state;
            if (changed & kChangedOn)
                s.on = from.on;
            if (changed & kChangedColor)
                memcpy(s.rgb, from.rgb, sizeof s.rgb);
            if (changed & kChangedOpacity)
                s.opacity = from.opacity;
            if (changed & kChangedHidden && defs[m].hideable)
                s.hidden = from.hidden;
            if (changed & kChangedPlace && defs[m].movable)
                s.place = from.place;
            parts[m].dirty = true;
        }
    if (parts[g].dirty && !ImGui::IsAnyMouseDown())
        save_part(section, defs[g], parts[g]), saved = true;
    if (open) {
        for (size_t m = 0; m < defs.size(); m++)
            if (defs[m].group == defs[g].name)
                saved = part_row(section, defs[m], parts[m], !defs[g].hideable) || saved;
        ImGui::TreePop();
    }
    for (size_t m = 0; m < defs.size(); m++) // members of a folded group still save what the group gave them
        if (defs[m].group == defs[g].name && parts[m].dirty && !ImGui::IsAnyMouseDown())
            save_part(section, defs[m], parts[m]), saved = true;
    ImGui::PopID();
    return saved;
}
static bool skin_def(const PartDef &d) { return d.group == kSkinGroup || d.name == kSkinGroup; }

// The heading over the parts of one kind, open until folded; how many of them were changed.
static bool kind_heading(const char *name, int changed) {
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    const std::string label = tr(name) + (changed ? " (" + std::to_string(changed) + ")" : std::string()) + "###" + name;
    return ImGui::TreeNodeEx(label.c_str(), ImGuiTreeNodeFlags_DefaultOpen);
}

// Whether a part differs from how the costume comes: not while its color is the worn mod's own hair (mods_own).
static bool mods_own(const std::string &section, const PartDef &d, const PartState &s) { return d.name == kHairPart && d.start.empty() && s.on && ini_get(section, kHairPart).empty(); }
static bool part_changed(const std::string &section, const PartDef &d, PartState s) {
    s.on = s.on && !mods_own(section, d, s);
    return part_changed(d, s);
}
int parts_set(int character, uint8_t costume, bool original) {
    const std::vector<PartDef> *defs = part_defs(character, costume);
    if (!defs)
        return 0;
    const std::vector<UiPart> &parts = ui_parts(character, costume, *defs);
    const std::string section = section_of(character, costume);
    int count = 0;
    for (size_t i = 0; i < defs->size(); i++)
        count += !parts[i].group && (original || !skin_def((*defs)[i])) && part_changed(section, (*defs)[i], parts[i].state);
    return count;
}
static void part_rows(int character, uint8_t costume, bool original) {
    const std::vector<PartDef> *defs = part_defs(character, costume);
    if (!defs)
        return ImGui::TextWrapped("%s", T("No part data for this costume (Wardrobe\\_parts).", "이 의상의 파츠 데이터가 없습니다 (Wardrobe\\_parts)."));
    std::vector<UiPart> &parts = ui_parts(character, costume, *defs);
    std::string section = section_of(character, costume);
    if (!begin_rows("parts"))
        return;
    bool saved = false;
    for (int kind = 0; kind < kPartKinds; kind++) {
        std::vector<size_t> rows;
        int changed = 0;
        for (size_t i = 0; i < defs->size(); i++) {
            const PartDef &d = (*defs)[i];
            if ((skin_def(d) && !original) || part_kind(d.name) != kind)
                continue;
            bool grouped = false; // a member is drawn under its group
            for (const UiPart &g : parts)
                grouped = grouped || (g.group && (*defs)[&g - parts.data()].name == d.group);
            if (grouped)
                continue;
            bool any = !parts[i].group && part_changed(section, d, parts[i].state);
            for (size_t m = 0; parts[i].group && m < defs->size(); m++)
                any = any || ((*defs)[m].group == d.name && part_changed(section, (*defs)[m], parts[m].state));
            rows.push_back(i), changed += any;
        }
        const bool heading = rows.size() > 1; // one alone needs none
        if (heading && !kind_heading(kPartKindNames[kind], changed))
            continue;
        for (size_t i : rows)
            saved = (parts[i].group ? group_rows(section, *defs, parts, i) : part_row(section, (*defs)[i], parts[i], true, mods_own(section, (*defs)[i], parts[i].state))) || saved;
        if (heading)
            ImGui::TreePop();
    }
    ImGui::EndTable();
    if (saved)
        saved_changed();
}

// ---- Tint ----
struct UiTint {
    int chosen = 0;
    bool dirty = false;
    float color[3] = {1, 1, 1}, brightness = 1, opacity = 1;
    bool paint = false; // Repaint: the map in the color (white included), not a filter over it
};
static std::map<int, UiTint> tintUi; // render thread
static void field(const char *label) { labeled_row(tr(label)); }
// The names of the parts that use a texture ("Pants, Holster"), for the list.
static std::string parts_of(int character, uint8_t costume, const std::string &texture) {
    std::string out;
    if (const std::vector<PartDef> *defs = part_defs(character, costume))
        for (const PartDef &d : *defs)
            for (const PartTexture &t : d.textures)
                if (lower(t.path) == lower(texture) && out.find(d.name) == std::string::npos)
                    out += (out.empty() ? "" : ", ") + d.name;
    if (!out.empty())
        out[0] = (char)toupper((unsigned char)out[0]);
    return out;
}
static std::string tints_of(int character, uint8_t costume) { // the INI section
    const CostumeInfo *info = find_costume(character, costume);
    return tint_section(kCharacterInfo[character].key, info ? info->suffix : "") + look_tag(character, costume);
}
int tints_set(int character, uint8_t costume) { return (int)ini_rows(tints_of(character, costume)).size(); }
static void tint_rows(int character, uint8_t costume) {
    const std::string section = tints_of(character, costume);
    const IniRows rows = tint_rows(ini_rows(section), outfit_tint_rows(character, costume)); // the player's, then the worn mod's
    std::vector<std::string> textures = costume_textures(character, costume);
    for (const auto &r : rows) // a map tinted before stays listed, so it can be reset
        if (std::none_of(textures.begin(), textures.end(), [&](const std::string &t) { return lower(t) == lower(r.first); }))
            textures.push_back(r.first);
    if (textures.empty())
        return ImGui::TextWrapped("%s", T("No archive of this costume could be read.", "이 의상의 파일을 읽지 못했습니다."));
    if (!begin_rows("tints"))
        return;
    UiTint &ui = tintUi[character << 8 | costume];
    ui.chosen = ui.chosen < (int)textures.size() ? ui.chosen : 0;
    auto tinted = [&](const std::string &t) {
        for (const auto &r : rows)
            if (lower(r.first) == lower(t))
                return &r.second;
        return (const std::string *)nullptr;
    };
    field("texture");
    std::string current = tint_label(textures[ui.chosen], parts_of(character, costume, textures[ui.chosen])) + (tinted(textures[ui.chosen]) ? " *" : "");
    if (ImGui::BeginCombo("##texture", current.c_str())) {
        for (int pass = 0; pass < 2; pass++) // the textures tinted (*) first, then the rest
            for (int i = 0; i < (int)textures.size(); i++) {
                bool is = tinted(textures[i]) != nullptr;
                if (is != (pass == 0))
                    continue;
                ImGui::PushID(i);
                if (ImGui::Selectable((tint_label(textures[i], parts_of(character, costume, textures[i])) + (is ? " *" : "")).c_str(), i == ui.chosen))
                    ui.chosen = i, ui.dirty = false, parts_blink(character, costume, textures[i]); // show where it is
                ImGui::PopID();
            }
        ImGui::EndCombo();
    }
    const std::string &texture = textures[ui.chosen];
    const std::string *saved = tinted(texture);
    float rgb[3];
    if (!ui.dirty) { // what the INI has, else white at 1x
        ui.color[0] = ui.color[1] = ui.color[2] = 1, ui.brightness = 1, ui.opacity = 1, ui.paint = false;
        if (saved)
            tint_controls_parse(*saved, ui.color, ui.brightness, rgb, &ui.opacity, &ui.paint);
    }
    field("mode");
    bool changed = ImGui::RadioButton(T("tint", "틴트"), !ui.paint) && ui.paint;
    ImGui::SameLine();
    if (ImGui::RadioButton(T("repaint", "다시 칠하기"), ui.paint) && !ui.paint)
        changed = true;
    if (changed)
        ui.paint = !ui.paint;
    field("color filter");
    ImGui::SetNextItemWidth(-(button_width(T("Reset", "초기화")) + ImGui::GetStyle().ItemSpacing.x));
    changed = ImGui::ColorEdit3("##color", ui.color, ImGuiColorEditFlags_DisplayHex) || changed;
    flow(button_width(T("Reset", "초기화")));
    const bool mods = saved && ini_get(section, texture).empty(); // the worn mod's own: nothing of the player's to take away
    ImGui::BeginDisabled(!saved || mods);
    bool reset = ImGui::Button(T("Reset###tintreset", "초기화###tintreset"));
    ImGui::EndDisabled();
    if (mods && !ui.dirty)
        ImGui::TextDisabled("%s", T("This mod's own", "이 모드의 기본값"));
    if (!ui.paint) {
        field("brightness");
        changed = ImGui::SliderFloat("##brightness", &ui.brightness, 0, kTintMax, "%.2fx", ImGuiSliderFlags_AlwaysClamp) || changed;
    }
    field("opacity");
    float percent = ui.opacity * 100;
    if (ImGui::SliderFloat("##opacity", &percent, 0, 100, "%.0f%%", ImGuiSliderFlags_AlwaysClamp))
        changed = true, ui.opacity = (int)(percent + 0.5f) / 100.0f;
    if (changed) {
        ui.brightness = std::isfinite(ui.brightness) ? tint_clamp(ui.brightness) : 1;
        ui.dirty = true;
    }
    if (reset) {
        ini_put(section, texture, nullptr), ui.dirty = false;
        saved_changed();
    } else if (ui.dirty && !ImGui::IsAnyMouseDown()) {
        std::string value = tint_controls_format(ui.color, ui.brightness, ui.opacity, ui.paint);
        ini_put(section, texture, &value), ui.dirty = false;
        saved_changed();
    }
    ImGui::EndTable();
}

// ---- The editor: one of the two at a time ----
int partsKind; // 0 parts, 1 tints (tests/preview sets it)
void parts_draw(int character, uint8_t costume, bool original) {
    auto label = [](const char *name, int set) { return set ? name + (" (" + std::to_string(set) + ")") : std::string(name); };
    const int kind = choice_buttons("kind", {label(T("Parts", "파츠"), parts_set(character, costume, original)), label(T("Tints", "틴트"), tints_set(character, costume))}, partsKind);
    if (kind >= 0)
        partsKind = kind, opened();
    hint(partsKind ? T("Tint: a color filter and brightness over one texture (white at 1x or 0% opacity keeps the original colors). Repaint: the texture in the color, white included.",
                       "틴트: 텍스처 하나에 색 필터와 밝기를 얹습니다(흰색 1x나 불투명도 0%면 원래 색). 다시 칠하기: 흰색까지 그 색으로 칠합니다.")
                   : T("Recolored on the texture; right-click a name to reset it.", "텍스처 위에 다시 칠합니다. 이름을 오른쪽 클릭하면 초기화합니다."));
    if (partsKind)
        tint_rows(character, costume);
    else
        part_rows(character, costume, original);
}
void parts_reset(int character, uint8_t costume) {
    ini_replace(partsKind ? tints_of(character, costume) : section_of(character, costume), {});
    tintUi.erase(character << 8 | costume);
    saved_changed();
}

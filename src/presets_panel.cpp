// The Wardrobe tab's editor of a costume's preset: its named looks in
// Wardrobe\_presets\<Character>\<Costume>.ini, each with every choice made for it (mod, outfit, figure, wear, parts,
// tints, stockings: presets.h). Choosing one applies it; the table's other columns then edit that look, and Save puts it
// back into the preset. A character's costumes share their presets: another costume's are listed after its own, with its name,
// and put on its clothes as an outfit (preset_worn_on). The stockings' own presets (Wardrobe\_presets\Stockings.ini) are shared by every costume. Random, Save as, Delete,
// Export and Import (the clipboard) as in RE5, and "(shuffle)": another preset at every load of the costume (its body
// archive opened again, mods.cpp), shown at once by the live textures.
#include <algorithm>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include "briefs.h"
#include "figure.h"
#include "imgui.h"
#include "presets.h"
#include "wear.h"
#include "ui_flow.h"
#include "ui_text.h"
#include "wardrobe.h"

void parts_panel_reload();
void figure_panel_reload();
struct PresetUI {
    std::string selected, status, deleteName; // selected: a preset name, or empty (none)
    char name[64] = "";
    std::string stocking; // the stocking preset chosen last
    std::string drawn, drawnStocking; // the preset and the stocking preset "(shuffle)" put on last
    unsigned checked = 0, opens = 0; // checked: the frame named and modified are from, 0: not yet
    bool named = false, modified = false, loaded = false, opensSeen = false;
};
static std::map<int, PresetUI> editors; // render thread
void presets_check() { // a preset's file changed: another costume may wear it too
    for (auto &e : editors)
        e.second.checked = 0;
}
static unsigned frame;
static const char *const kStockingPreset = "Stocking preset"; // [Stocking preset] "Helena/Omake01=(shuffle)"

static std::wstring wide_utf8(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}
static std::string key_of(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    return std::string(kCharacterInfo[character].key) + "/" + (info ? info->suffix : "");
}
bool stockings_shuffled(int character, uint8_t costume) { return ini_get(kStockingPreset, key_of(character, costume)) == kPresetShuffle; }
void end_stocking_shuffle(int character, uint8_t costume) { ini_put(kStockingPreset, key_of(character, costume), nullptr); }
// The [Preset] key and the presets file: the costume's (a preset holds the mod worn, so not one list per mod).
// ponytail: presets kept per mod ("<Costume> @ <mod>.ini", never released) are not read.
static std::string look_key(int character, uint8_t costume) { return key_of(character, costume); }
bool preset_shuffled(int character, uint8_t costume) { return ini_get("Preset", look_key(character, costume)) == kPresetShuffle; }
static std::wstring presets_folder() { return game_folder() + L"Wardrobe\\_presets"; } // made by write_section
static std::wstring presets_file(int character, uint8_t costume) {
    std::wstring dir = presets_folder() + L"\\" + wide_utf8(kCharacterInfo[character].key);
    const CostumeInfo *info = find_costume(character, costume);
    return dir + L"\\" + wide_utf8(info ? info->suffix : "") + L".ini";
}
static bool read_section(const std::wstring &file, const std::string &section, std::vector<std::string> &lines) {
    std::vector<wchar_t> data(32768);
    DWORD n = GetPrivateProfileSectionW(wide_utf8(section).c_str(), data.data(), (DWORD)data.size(), file.c_str());
    if (n >= data.size() - 2)
        return false;
    lines.clear();
    for (const wchar_t *p = data.data(); *p; p += wcslen(p) + 1)
        lines.push_back(utf8(p));
    return true;
}
// The section names of the presets files, kept for a second: the panel lists them every frame. Forgotten at a write.
struct KeptNames {
    DWORD at;
    std::vector<std::string> names;
};
static std::map<std::wstring, KeptNames> keptNames; // render thread
static bool write_section(const std::wstring &file, const std::string &section, const std::vector<std::string> &lines) {
    CreateDirectoryW(presets_folder().c_str(), nullptr);
    CreateDirectoryW(file.substr(0, file.find_last_of(L'\\')).c_str(), nullptr);
    keptNames.clear();
    presets_check();
    std::wstring data;
    for (const auto &line : lines)
        data += wide_utf8(line) + L'\0';
    data += L'\0';
    return data.size() <= 32766 && WritePrivateProfileSectionW(wide_utf8(section).c_str(), data.c_str(), file.c_str()) != 0;
}
// The presets that come with Wardrobe for a costume: "<Costume>.samples.ini" beside the user's "<Costume>.ini" (an
// update replaces it; the user's file is never shipped). Listed after the user's own; Save writes a copy into the
// user's file, which then shows instead. Deleting one keeps the file and notes it in the INI, so an update does not
// bring it back: [Preset removed] "Ada\A|<preset>=1" ("Stockings|<preset>"); Restore samples drops the notes.
static std::wstring samples_file(const std::wstring &file) { return file.substr(0, file.size() - 4) + L".samples.ini"; }
static bool delete_section(const std::wstring &file, const std::string &section) {
    keptNames.clear();
    presets_check();
    return WritePrivateProfileStringW(wide_utf8(section).c_str(), nullptr, nullptr, file.c_str()) != 0;
}
static std::vector<std::string> section_names(const std::wstring &file) {
    auto kept = keptNames.find(file);
    if (kept != keptNames.end() && GetTickCount() - kept->second.at < 1000)
        return kept->second.names;
    std::vector<wchar_t> names(32768);
    DWORD n = GetPrivateProfileSectionNamesW(names.data(), (DWORD)names.size(), file.c_str());
    std::vector<std::string> list;
    if (n < names.size() - 2)
        for (const wchar_t *p = names.data(); *p; p += wcslen(p) + 1)
            list.push_back(utf8(p));
    keptNames[file] = {GetTickCount(), list};
    return list;
}
static const char *const kRemoved = "Preset removed";
static std::string removed_key(const std::wstring &file, const std::string &name) {
    size_t skip = presets_folder().size() + 1;
    return utf8(file.substr(skip, file.size() - 4 - skip).c_str()) + "|" + name;
}
static std::vector<std::string> preset_names(const std::wstring &file) {
    std::vector<std::string> list = section_names(file);
    for (const std::string &s : section_names(samples_file(file)))
        if (std::find(list.begin(), list.end(), s) == list.end() && ini_get(kRemoved, removed_key(file, s)).empty())
            list.push_back(s);
    return list;
}
static bool own_preset(const std::wstring &file, const std::string &name) {
    std::vector<std::string> own = section_names(file);
    return std::find(own.begin(), own.end(), name) != own.end();
}
// A preset in a costume's list: its own by name, then those of the character's other costumes as "<name> (<Costume>)".
// The label is what [Preset] and the shuffle's ticks keep.
struct Listed {
    std::string label, name;
    uint8_t costume; // saved on
    std::wstring file;
};
static Listed listed_as(int character, uint8_t costume, uint8_t from, const std::string &name) {
    const CostumeInfo *info = find_costume(character, from);
    return {from == costume || !info ? name : name + " (" + info->suffix + ")", name, from, presets_file(character, from)};
}
static const Listed *find_listed(const std::vector<Listed> &list, const std::string &label) {
    auto it = std::find_if(list.begin(), list.end(), [&](const Listed &l) { return l.label == label; });
    return it == list.end() ? nullptr : &*it;
}
static std::vector<Listed> shared_presets(int character, uint8_t costume) {
    std::vector<Listed> out;
    for (bool own : {true, false})
        for (int i = 0; i < kCharacterInfo[character].costumeCount; i++) {
            uint8_t id = kCharacterInfo[character].costumes[i].id;
            if ((id == costume) != own || (!own && !outfit_own(character, costume, character, id)))
                continue;
            for (const std::string &name : preset_names(presets_file(character, id))) {
                Listed one = listed_as(character, costume, id, name);
                while (find_listed(out, one.label)) // one of its own may be named so
                    one.label += "'";
                out.push_back(one);
            }
        }
    return out;
}
static std::vector<std::string> labels_of(const std::vector<Listed> &list) {
    std::vector<std::string> out;
    for (const Listed &l : list)
        out.push_back(l.label);
    return out;
}
static PresetSnapshot worn_on(const PresetSnapshot &s, int character, uint8_t from, uint8_t to) {
    if (from == to)
        return s;
    return preset_worn_on(s, character, from, to, [&, all = mod_variants()](const std::string &mod, uint8_t id) {
        return std::any_of(all.begin(), all.end(), [&](const Variant &v) { return v.name == mod && v.files.count(body_archive(character, id)); });
    });
}
// Gone from the list: the user's own copy deleted, a sample of that name noted as removed.
static bool remove_preset(const std::wstring &file, const std::string &name) {
    if (own_preset(file, name) && !delete_section(file, name))
        return false;
    const std::vector<std::string> samples = section_names(samples_file(file));
    if (std::find(samples.begin(), samples.end(), name) != samples.end()) {
        std::string one = "1";
        ini_put(kRemoved, removed_key(file, name), &one);
        presets_check();
        save_settings();
    }
    return true;
}
// "Restore samples", shown while some of these files' samples are removed.
static void restore_samples(const std::vector<std::wstring> &files, std::string &status) {
    std::vector<std::string> keys;
    for (const std::wstring &file : files)
        for (const std::string &s : section_names(samples_file(file)))
            if (std::string key = removed_key(file, s); !ini_get(kRemoved, key).empty())
                keys.push_back(key);
    if (keys.empty())
        return;
    const char *label = T("Restore samples###restore", "기본 프리셋 복원###restore");
    flow(button_width(label));
    if (ImGui::Button(label)) {
        for (const std::string &key : keys)
            ini_put(kRemoved, key, nullptr);
        presets_check();
        save_settings();
        status = T("The deleted sample presets are back.", "지운 기본 프리셋을 되돌렸습니다.");
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip(T("Brings back the %d deleted presets that come with Wardrobe.", "Wardrobe에 들어 있는 프리셋 가운데 지운 %d개를 되돌립니다."), (int)keys.size());
}
static std::vector<std::string> lines_of(const IniRows &rows) {
    std::vector<std::string> out;
    for (const auto &r : rows)
        out.push_back(r.first + "=" + r.second);
    return out;
}
static IniRows rows_of(const std::vector<std::string> &lines) {
    IniRows out;
    for (const auto &l : lines) {
        std::string k, v;
        if (ini_pair(l, k, v))
            out.emplace_back(k, v);
    }
    return out;
}
// The costume's look now, as a preset: every choice.
static std::string ini_or(const char *section, const std::string &key, const char *otherwise) {
    std::string v = ini_get(section, key);
    return v.empty() ? otherwise : v;
}
// What the shuffle draws keeps its own shape: a preset holds the costume's row only.
static bool wears_drawn(int character, uint8_t costume) {
    const std::map<int, std::string> mods = mod_choices();
    auto mod = mods.find(character << 8 | costume);
    return mod != mods.end() && mod->second == kModShuffle;
}
static PresetSnapshot current(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    PresetSnapshot s;
    std::map<int, std::string> mods = mod_choices();
    auto mod = mods.find(character << 8 | costume);
    s.mod = mod == mods.end() ? kPresetModOriginal : mod->second;
    std::string key = outfit_format(character, costume);
    s.outfit = *s.mod == kModShuffle ? kPresetOwnOutfit : ini_or("Outfit", key, kPresetOwnOutfit); // a shuffle's is drawn, not chosen
    const figure::Figure shape = figure_choice(character, costume);
    s.figure = wears_drawn(character, costume) ? ini_or("Figure", key, kPresetPlainFigure) : shape == figure_default(character, costume) ? kPresetPlainFigure : figure::format(shape);
    if (briefs::Steps steps; briefs_worn(character, costume, steps))
        s.briefs = ini_or("Briefs", key, kPresetOwnBriefs);
    s.wear = ini_or("Wear", key, kPresetGameWear);
    std::string tag = look_tag(character, costume);
    s.stocking = ini_get(kStockingSection, key_of(character, costume));
    if (*s.mod == kModShuffle) { // each mod it draws has its own colors, and may have come with these stockings
        StockingLook worn, own;
        if (stocking_parse(s.stocking, worn) && stocking_parse(mod_variant(seen_mod(character, costume)).look, own) && stocking_format(worn) == stocking_format(own))
            s.stocking.clear();
        return s;
    }
    s.parts = lines_of(ini_rows(parts_section(kCharacterInfo[character].key, info->suffix) + tag));
    s.tints = lines_of(ini_rows(tint_section(kCharacterInfo[character].key, info->suffix) + tag));
    return s;
}
// The preset's mod, outfit, figure and wear into the INI (unsaved), each checked: one that no longer fits (a mod not
// installed) is left as it is and named in `skipped`. True when any of them changed. `dressed` false: other clothes than
// the preset's are worn, which keep their shape, parts and colors.
static bool apply_choices(int character, uint8_t costume, const PresetSnapshot &want, std::string &skipped, bool &dressed) {
    PresetSnapshot was = current(character, costume);
    std::string key = outfit_format(character, costume);
    was.outfit = ini_or("Outfit", key, kPresetOwnOutfit); // a shuffle's too: it goes
    bool briefsChanged = false;
    auto skip = [&](const char *what) { skipped += (skipped.empty() ? "" : ", ") + std::string(what); };
    dressed = true;
    if (want.mod) {
        bool known = *want.mod == kPresetModOriginal || *want.mod == kModShuffle;
        for (const Variant &v : mod_variants())
            known |= v.name == *want.mod && variant_covers(v, character, costume);
        dressed = known;
        if (known && want.mod != was.mod)
            set_mod_selection(character, costume, *want.mod == kPresetModOriginal ? "" : *want.mod);
        else if (!known)
            skip(T("mod", "모드"));
    }
    const bool drawn = want.mod == was.mod && was.mod == std::string(kModShuffle); // shuffled before and after: what it drew stays
    if (want.outfit && want.outfit != was.outfit && !drawn) {
        std::string v = *want.outfit == kPresetOwnOutfit ? "" : *want.outfit;
        ini_put("Outfit", key, v.empty() ? nullptr : &v);
        int donor;
        uint8_t donorCostume;
        if (!v.empty() && !outfit_choice(character, costume, donor, donorCostume)) { // not a pair (or mod) this costume can wear
            ini_put("Outfit", key, *was.outfit == kPresetOwnOutfit ? nullptr : &*was.outfit), skip(T("outfit", "옷"));
            if (want.mod && *want.mod == kPresetModOriginal && was.mod != want.mod) // it was taken off for that outfit
                set_mod_selection(character, costume, *was.mod);
        }
    }
    int d;
    uint8_t dc;
    if (want.outfit && *want.outfit != kPresetOwnOutfit) // it hides the preset's mod, there or not
        dressed = outfit_choice(character, costume, d, dc) && ini_or("Outfit", key, kPresetOwnOutfit) == *want.outfit;
    figure::Figure f = figure_default(character, costume); // plain: the shape the clothes come with
    if (want.figure) {
        const bool plain = *want.figure == kPresetPlainFigure;
        if (dressed && (plain || figure::parse(*want.figure, f))) {
            if (wears_drawn(character, costume))
                ini_put("Figure", key, plain ? nullptr : &*want.figure);
            else
                put_figure_choice(character, costume, f);
        } else
            skip(T("figure", "체형"));
    }
    briefs::Look look;
    if (want.briefs && *want.briefs != ini_or("Briefs", key, kPresetOwnBriefs)) { // the mod that has them may have come with this preset
        if (*want.briefs == kPresetOwnBriefs || briefs::parse(*want.briefs, look))
            ini_put("Briefs", key, *want.briefs == kPresetOwnBriefs ? nullptr : &*want.briefs), briefsChanged = true;
        else
            skip(T("briefs", "팬티"));
    }
    int state;
    if (want.wear && want.wear != was.wear) {
        if (*want.wear == kPresetGameWear || wear::parse_state(*want.wear, state))
            ini_put("Wear", key, *want.wear == kPresetGameWear ? nullptr : &*want.wear);
        else
            skip(T("wear", "손상"));
    }
    PresetSnapshot now = current(character, costume);
    return briefsChanged || now.mod != was.mod || ini_or("Outfit", key, kPresetOwnOutfit) != *was.outfit || now.figure != was.figure || now.wear != was.wear;
}
// shuffled: a preset drawn after a load; a change to the body shows at the next load, so the open figure is not loaded
// again (that load would draw again)
static void apply_snapshot(int character, uint8_t costume, const PresetSnapshot &want, const std::string &name, std::string &status, bool shuffled = false) {
    const CostumeInfo *info = find_costume(character, costume);
    std::string skipped;
    bool dressed;
    bool body = apply_choices(character, costume, want, skipped, dressed);
    if (want.mod == std::string(kModShuffle)) {
        // the colors are each drawn mod's own: a preset saved by 1.1 may hold one's
    } else if (dressed) {
        std::string tag = look_tag(character, costume); // the mod the preset put on: its sections
        ini_replace(parts_section(kCharacterInfo[character].key, info->suffix) + tag, rows_of(want.parts));
        ini_replace(tint_section(kCharacterInfo[character].key, info->suffix) + tag, rows_of(want.tints));
    } else if (!want.parts.empty() || !want.tints.empty())
        skipped += std::string(skipped.empty() ? "" : ", ") + T("parts", "파츠");
    if (!shuffled) // chosen by hand: with its own stockings
        end_stocking_shuffle(character, costume);
    ini_put(kStockingSection, key_of(character, costume), want.stocking.empty() ? nullptr : &want.stocking);
    save_settings();
    parts_panel_reload();
    stockings_panel_reload();
    figure_panel_reload();
    if (body) {
        rebuild_redirects(); // also parts_changed
        if (!shuffled)
            figure_viewer_reload(character, costume);
    } else
        parts_changed();
    status = name.empty() ? T("Back to the costume as it comes.", "의상을 원래대로 되돌렸습니다.") : T("Applied ", "적용: ") + name + T(".", "");
    if (!skipped.empty())
        status += T(" Not available here, left as it was: ", " 여기서 쓸 수 없어 그대로 둠: ") + skipped + T(".", "");
    log_line(("Preset " + key_of(character, costume) + ": " + status).c_str());
}
static bool read_preset(const std::wstring &file, const std::string &name, PresetSnapshot &out) {
    std::vector<std::string> lines;
    return read_section(own_preset(file, name) ? file : samples_file(file), name, lines) && preset_decode(lines, out);
}
// A listed preset as this costume wears it.
static bool read_listed(const Listed &l, int character, uint8_t costume, PresetSnapshot &out) {
    if (!read_preset(l.file, l.name, out))
        return false;
    out = worn_on(out, character, l.costume, costume);
    return true;
}
static void choose(int character, uint8_t costume, PresetUI &ui, const std::string &selected) {
    ui.selected = selected, ui.checked = 0;
    ini_put("Preset", look_key(character, costume), selected.empty() ? nullptr : &selected);
    save_settings();
}
static void pick(int character, uint8_t costume, PresetUI &ui, const Listed *preset) { // null: none
    PresetSnapshot want;
    if (preset && !read_listed(*preset, character, costume, want)) {
        ui.status = T("Invalid or oversized preset; nothing applied.", "프리셋이 잘못되었거나 너무 큽니다. 적용하지 않았습니다.");
        return;
    }
    const std::string label = preset ? preset->label : "";
    choose(character, costume, ui, label);
    if (preset)
        snprintf(ui.name, sizeof ui.name, "%s", preset->name.c_str());
    apply_snapshot(character, costume, want, label, ui.status);
}
// The look now into a preset, as the costume it was saved on wears it.
static bool save(int character, uint8_t costume, const Listed &to, std::string &status) {
    const std::string &name = to.label;
    std::vector<std::string> lines = preset_encode(worn_on(current(character, costume), character, costume, to.costume));
    PresetSnapshot check;
    if (!preset_decode(lines, check) || !write_section(to.file, to.name, lines))
        return status = T("Could not save ", "저장하지 못함: ") + name + T(".", ""), false;
    status = T("Saved ", "저장: ") + name + T(".", "");
    log_line(("Preset " + key_of(character, costume) + ": " + status).c_str());
    return true;
}
static void export_preset(int character, const Listed &from, PresetUI &ui) {
    SharedPreset preset{key_of(character, from.costume), from.name, {}}, check;
    if (!read_preset(from.file, preset.name, preset.look))
        return void(ui.status = T("Could not read the saved preset.", "저장된 프리셋을 읽지 못했습니다."));
    std::string text = preset_share_encode(preset);
    ImGui::SetClipboardText(text.c_str());
    const char *copied = ImGui::GetClipboardText();
    ui.status = copied && preset_share_decode(copied, check) && text == preset_share_encode(check) ? T("Copied ", "클립보드에 복사: ") + preset.name + T(" to the clipboard.", "")
                                                                                                    : T("Could not copy the preset to the clipboard.", "프리셋을 클립보드에 복사하지 못했습니다.");
}
static void import_preset(int character, uint8_t costume, PresetUI &ui) {
    const char *text = ImGui::GetClipboardText();
    SharedPreset preset;
    if (!text || !preset_share_decode(text, preset))
        return void(ui.status = T("The clipboard does not contain a valid Wardrobe preset.", "클립보드에 올바른 Wardrobe 프리셋이 없습니다."));
    const CostumeInfo *from = nullptr; // the costume it was saved on: it goes back there, and is worn here
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        if (uint8_t id = kCharacterInfo[character].costumes[i].id; preset.costume == key_of(character, id) && (id == costume || outfit_own(character, costume, character, id)))
            from = &kCharacterInfo[character].costumes[i];
    if (!from)
        return void(ui.status = T("Select the matching character before importing.", "가져오기 전에 맞는 캐릭터를 고르세요."));
    std::wstring file = presets_file(character, from->id);
    std::vector<std::string> existing = preset_names(file);
    std::string name = preset.name;
    for (size_t i = 2; std::find_if(existing.begin(), existing.end(), [&](const std::string &o) { return lower(o) == lower(name); }) != existing.end(); i++)
        name = preset.name.substr(0, sizeof ui.name - 8) + " (" + std::to_string(i) + ")";
    if (!write_section(file, name, preset_encode(preset.look)))
        return void(ui.status = T("Could not save the imported preset.", "가져온 프리셋을 저장하지 못했습니다."));
    std::string label = name;
    for (const Listed &l : shared_presets(character, costume))
        if (l.costume == from->id && l.name == name)
            label = l.label;
    choose(character, costume, ui, label);
    snprintf(ui.name, sizeof ui.name, "%s", name.c_str());
    apply_snapshot(character, costume, worn_on(preset.look, character, from->id, costume), label, ui.status);
}

// Whether "(shuffle)" draws a preset: [Preset shuffle off] "Helena/Omake01|<preset>=1" leaves it out (RE5's ticks);
// [Stocking shuffle off] is the same for the stocking presets, a costume's own choice though the presets are shared.
static const char *const kLooksOff = "Preset shuffle off", *const kStockingsOff = "Stocking shuffle off";
static std::string shuffle_off_key(int character, uint8_t costume, const std::string &name) { return key_of(character, costume) + "|" + name; }
static bool preset_in_shuffle(const char *off, int character, uint8_t costume, const std::string &name) {
    return ini_get(off, shuffle_off_key(character, costume, name)).empty();
}
static std::vector<std::string> shuffle_pool(const char *off, int character, uint8_t costume, const std::vector<std::string> &list) {
    std::vector<std::string> out;
    for (const std::string &n : list)
        if (preset_in_shuffle(off, character, costume, n))
            out.push_back(n);
    return out;
}
static void shuffle_box(const char *off, int character, uint8_t costume, const std::string &name) { // before each preset in the list
    bool on = preset_in_shuffle(off, character, costume, name);
    if (ImGui::Checkbox("##inShuffle", &on)) {
        std::string one = "1";
        ini_put(off, shuffle_off_key(character, costume, name), on ? nullptr : &one);
        save_settings();
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Shuffled in. Untick to leave it out.", "섞을 때 나옵니다. 빼려면 체크를 끄세요."));
    ImGui::SameLine();
}
static void read_choice(int character, uint8_t costume, PresetUI &ui) { // the INI's, once
    if (ui.loaded)
        return;
    ui.selected = ini_get("Preset", look_key(character, costume)), ui.loaded = true;
    const std::vector<Listed> list = ui.selected.empty() ? std::vector<Listed>() : shared_presets(character, costume);
    const Listed *was = find_listed(list, ui.selected);
    snprintf(ui.name, sizeof ui.name, "%s", was ? was->name.c_str() : ui.selected.c_str());
}
// Whether the preset chosen is still there and the costume still looks as it says (reads a file: not every frame).
static void check(int character, uint8_t costume, PresetUI &ui) {
    ui.checked = std::max(1u, frame), ui.modified = false;
    if (ui.selected == kPresetShuffle)
        return void(ui.named = false);
    const std::vector<Listed> list = shared_presets(character, costume);
    const Listed *selected = find_listed(list, ui.selected);
    ui.named = selected != nullptr;
    PresetSnapshot saved, now = current(character, costume);
    const bool unread = selected && !read_listed(*selected, character, costume, saved);
    if (selected) // as Save would keep it: another costume's preset has no place for a mod under an outfit
        now = worn_on(worn_on(now, character, costume, selected->costume), character, selected->costume, costume);
    if (stockings_shuffled(character, costume))
        saved.stocking = now.stocking; // drawn, not edited
    if (saved.mod == std::string(kModShuffle)) // as current gives it
        saved.parts.clear(), saved.tints.clear(), saved.outfit = kPresetOwnOutfit;
    ui.modified = unread || preset_differs(saved, now);
}
void presets_watch(int character, uint8_t costume) {
    static int watched = -1;
    const int id = character << 8 | costume;
    if (watched != id && watched >= 0)
        editors[watched].checked = 0; // once more, as it was left
    watched = id;
    PresetUI &ui = editors[id];
    read_choice(character, costume, ui);
    if (++frame - ui.checked >= 30)
        check(character, costume, ui);
}
std::string preset_shown(int character, uint8_t costume) {
    PresetUI &ui = editors[character << 8 | costume];
    read_choice(character, costume, ui);
    if (ui.selected.empty())
        return "";
    if (ui.selected == kPresetShuffle)
        return T("shuffled", "섞기") + (ui.drawn.empty() ? "" : ": " + ui.drawn);
    if (!ui.checked)
        check(character, costume, ui);
    return ui.named ? ui.selected + (ui.modified ? " *" : "") : "";
}
void presets_draw(int character, uint8_t costume) {
    PresetUI &ui = editors[character << 8 | costume];
    const std::vector<Listed> list = shared_presets(character, costume);
    const Listed *selected = find_listed(list, ui.selected);
    const bool named = selected != nullptr;
    bool shuffle = ui.selected == kPresetShuffle;
    ImGui::PushID("presets");
    const std::vector<std::string> labels = labels_of(list);
    if (list.size() > 1 || shuffle) {
        if (ImGui::Checkbox(T("Shuffle at every load###shuffle", "로드마다 섞기###shuffle"), &shuffle)) { // off: the one it drew stays
            choose(character, costume, ui, shuffle ? kPresetShuffle : find_listed(list, ui.drawn) ? ui.drawn : "");
            if (shuffle) // the first is drawn at once
                ui.opensSeen = true, ui.opens = costume_loads(character, costume) - 1;
            ui.status.clear();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Another of the ticked presets at every load of the costume.", "의상을 불러올 때마다 체크한 프리셋 가운데 하나를 입습니다."));
    }
    if (begin_list("list", widest(labels), (int)list.size() + 1, shuffle ? ImGui::GetFrameHeightWithSpacing() : 0)) {
        ImGui::TableNextColumn();
        if (list_entry(T("(none)", "(없음)"), !named && !shuffle && !ui.modified)) // also from a look not saved: back to the costume as it comes
            pick(character, costume, ui, nullptr);
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("The costume as it comes: every choice for it is taken back.", "의상을 원래대로 되돌립니다. 이 의상에 고른 것이 모두 풀립니다."));
        for (const Listed &one : list) {
            ImGui::TableNextColumn();
            ImGui::PushID(one.label.c_str());
            if (shuffle)
                shuffle_box(kLooksOff, character, costume, one.label);
            const bool is = !shuffle && one.label == ui.selected;
            if (list_entry((one.label + (is && ui.modified ? " *" : "")).c_str(), is))
                pick(character, costume, ui, &one);
            if (one.costume != costume && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s\n%s", one.label.c_str(), T("Saved on another costume: puts on that costume's clothes too.", "다른 의상에서 저장한 프리셋입니다. 그 의상의 옷도 함께 입습니다."));
            ImGui::PopID();
        }
        end_list();
    }
    ImGui::BeginDisabled(list.empty());
    if (ImGui::Button(T("Random###prandom", "무작위###prandom")))
        pick(character, costume, ui, find_listed(list, preset_random(labels, ui.selected, (unsigned)rand())));
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", T("Chooses one of the presets at random, not the one worn now.", "지금 입은 것이 아닌 프리셋 하나를 무작위로 고릅니다."));
    ImGui::BeginDisabled(!named);
    flow(button_width(T("Save", "저장")));
    if (ImGui::Button(T("Save###save", "저장###save")) && save(character, costume, *selected, ui.status))
        ui.checked = 0;
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", T("The costume's look now into the preset chosen.", "지금 모습을 고른 프리셋에 저장합니다."));
    flow(button_width(T("Delete", "삭제")));
    if (ImGui::Button(T("Delete###delete", "삭제###delete"))) {
        ui.deleteName = ui.selected;
        ImGui::OpenPopup("###deletepreset");
    }
    flow(button_width(T("Export", "내보내기")));
    if (ImGui::Button(T("Export###export", "내보내기###export")))
        export_preset(character, *selected, ui);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", T("Copy the selected saved preset to the clipboard.", "고른 프리셋을 클립보드에 복사합니다."));
    flow(button_width(T("Import", "가져오기")));
    if (ImGui::Button(T("Import###import", "가져오기###import")))
        import_preset(character, costume, ui);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("%s", T("Add a preset of this character from the clipboard and put it on this costume.", "클립보드에 있는 이 캐릭터의 프리셋을 추가하고 이 의상에 적용합니다."));
    std::vector<std::wstring> files;
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        files.push_back(presets_file(character, kCharacterInfo[character].costumes[i].id));
    restore_samples(files, ui.status);
    const char *saveAs = T("Save as###saveas", "다른 이름으로 저장###saveas");
    ImGui::SetNextItemWidth(-(button_width(saveAs) + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##name", T("new preset name", "새 프리셋 이름"), ui.name, sizeof ui.name);
    flow(button_width(saveAs));
    ImGui::BeginDisabled(!preset_name_valid(ui.name));
    if (ImGui::Button(saveAs) && save(character, costume, listed_as(character, costume, costume, ui.name), ui.status))
        choose(character, costume, ui, ui.name);
    ImGui::EndDisabled();
    if (ImGui::BeginPopupModal(T("Delete preset###deletepreset", "프리셋 삭제###deletepreset"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text(T("Delete the preset '%s'?", "프리셋 '%s'을(를) 지울까요?"), ui.deleteName.c_str());
        ImGui::TextUnformatted(T("The costume keeps how it looks now.", "의상은 지금 모습 그대로 남습니다."));
        if (ImGui::Button(T("Delete###confirm", "삭제###confirm"))) {
            const Listed *gone = find_listed(list, ui.deleteName);
            if (gone && remove_preset(gone->file, gone->name)) {
                ui.status = T("Deleted ", "삭제: ") + ui.deleteName + T(".", "");
                if (ui.selected == ui.deleteName)
                    choose(character, costume, ui, "");
            } else
                ui.status = T("Could not delete ", "삭제하지 못함: ") + ui.deleteName + T(".", "");
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel", "취소")))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!ui.status.empty())
        ImGui::TextWrapped("%s", ui.status.c_str());
    ImGui::PopID();
}

// Stocking presets, shared by every character, costume and outfit: Wardrobe\_presets\Stockings.ini (and the samples,
// Stockings.samples.ini, as the costume presets'), a section each holding its Stocking= row (the [Stockings] format).
// Choosing one makes it at once (stockings_draw applies it); Apply is for edits. A body-stocking setting on legs without a body map is left out when made (stocking_paint.h).
static std::wstring stocking_presets_file() { return presets_folder() + L"\\Stockings.ini"; }
static bool read_stocking_preset(const std::string &name, StockingLook &out) {
    std::vector<std::string> lines;
    std::wstring file = stocking_presets_file();
    if (!read_section(own_preset(file, name) ? file : samples_file(file), name, lines))
        return false;
    for (const std::string &line : lines) {
        std::string k, v;
        if (ini_pair(line, k, v) && k == "Stocking")
            return stocking_parse(v, out);
    }
    return false;
}
bool stocking_presets_draw(int character, uint8_t costume, StockingLook &look) { // true: a preset was chosen (the look is now its)
    PresetUI &ui = editors[character << 8 | costume];
    bool shuffle = stockings_shuffled(character, costume), changed = false;
    static std::string status, deleting;
    static char name[64] = "";
    std::wstring file = stocking_presets_file();
    const std::vector<std::string> list = preset_names(file); // the user's, then the samples (Stockings.samples.ini)
    const bool listed = std::find(list.begin(), list.end(), ui.stocking) != list.end();
    ImGui::PushID("stockingpresets");
    if (list.size() > 1 || shuffle) {
        if (ImGui::Checkbox(T("Shuffle at every load###sshuffle", "로드마다 섞기###sshuffle"), &shuffle)) { // off: those it drew stay
            std::string value = kPresetShuffle;
            ini_put(kStockingPreset, key_of(character, costume), shuffle ? &value : nullptr);
            save_settings();
            if (shuffle)
                ui.opensSeen = true, ui.opens = costume_loads(character, costume) - 1;
            ui.stocking = shuffle ? "" : ui.drawnStocking, ui.drawnStocking.clear(), status.clear();
        }
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", T("Another of the ticked presets at every load of the costume.", "의상을 불러올 때마다 체크한 프리셋 가운데 하나를 입습니다."));
    }
    if (begin_list("list", widest(list), (int)list.size(), shuffle ? ImGui::GetFrameHeightWithSpacing() : 0)) {
        for (const std::string &n : list) {
            ImGui::TableNextColumn();
            ImGui::PushID(n.c_str());
            if (shuffle)
                shuffle_box(kStockingsOff, character, costume, n);
            StockingLook l;
            if (list_entry(n.c_str(), !shuffle && n == ui.stocking)) {
                if (read_stocking_preset(n, l)) {
                    look = l, ui.stocking = n, changed = true;
                    snprintf(name, sizeof name, "%s", n.c_str());
                    status = T("Applied ", "적용: ") + n + T(".", "");
                } else
                    status = T("Invalid stocking preset: ", "잘못된 스타킹 프리셋: ") + n + T(".", "");
            }
            ImGui::PopID();
        }
        end_list();
    }
    const char *del = T("Delete###sdelete", "삭제###sdelete");
    ImGui::BeginDisabled(!listed || shuffle);
    if (ImGui::Button(del)) {
        deleting = ui.stocking;
        ImGui::OpenPopup("###deletestocking");
    }
    ImGui::EndDisabled();
    restore_samples({file}, status);
    hint(T("Stockings only, shared by every character and costume.", "스타킹만 담고, 모든 캐릭터와 의상이 함께 씁니다."));
    const char *saveAs = T("Save as###ssaveas", "다른 이름으로 저장###ssaveas");
    ImGui::SetNextItemWidth(-(button_width(saveAs) + ImGui::GetStyle().ItemSpacing.x));
    ImGui::InputTextWithHint("##sname", T("new preset name", "새 프리셋 이름"), name, sizeof name);
    ImGui::SameLine();
    ImGui::BeginDisabled(!preset_name_valid(name));
    if (ImGui::Button(saveAs)) {
        if (write_section(file, name, {"Stocking=" + stocking_format(look)}))
            ui.stocking = name, status = T("Saved ", "저장: ") + ui.stocking + T(".", "");
        else
            status = T("Could not save ", "저장하지 못함: ") + std::string(name) + T(".", "");
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s", T("Saves the stockings as set here (a name in use is replaced).", "여기 설정된 스타킹을 저장합니다(같은 이름은 덮어씁니다)."));
    if (ImGui::BeginPopupModal(T("Delete stocking preset###deletestocking", "스타킹 프리셋 삭제###deletestocking"), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::Text(T("Delete the stocking preset '%s' for every costume?", "스타킹 프리셋 '%s'을(를) 모든 의상에서 지울까요?"), deleting.c_str());
        if (ImGui::Button(T("Delete###sconfirm", "삭제###sconfirm"))) {
            bool ok = remove_preset(file, deleting);
            status = (ok ? T("Deleted ", "삭제: ") : T("Could not delete ", "삭제하지 못함: ")) + deleting + T(".", "");
            if (ok)
                ui.stocking.clear();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button(T("Cancel###scancel", "취소###scancel")))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    if (!status.empty())
        ImGui::TextWrapped("%s", status.c_str());
    ImGui::PopID();
    return changed;
}

// Draws the costume's next look; with its stockings on "(shuffle)" too, those drawn (stocking) go over the preset's.
static bool draw_look(int c, uint8_t id, PresetUI &ui, const std::string &stocking) {
    const std::vector<Listed> list = shared_presets(c, id);
    std::string drawn = preset_random(shuffle_pool(kLooksOff, c, id, labels_of(list)), ui.drawn, (unsigned)rand()), status;
    PresetSnapshot want;
    const Listed *preset = find_listed(list, drawn);
    if (!preset || !read_listed(*preset, c, id, want))
        return false;
    if (!stocking.empty())
        want.stocking = stocking;
    apply_snapshot(c, id, want, drawn, status, true);
    ui.drawn = drawn, ui.status = T("Shuffle: ", "셔플: ") + status;
    return true;
}
// The [Stockings] row of the stocking preset drawn next, empty: none to draw.
static std::string draw_stocking(int c, uint8_t id, PresetUI &ui) {
    std::string drawn = preset_random(shuffle_pool(kStockingsOff, c, id, preset_names(stocking_presets_file())), ui.drawnStocking, (unsigned)rand());
    StockingLook look;
    if (drawn.empty() || !read_stocking_preset(drawn, look))
        return "";
    ui.drawnStocking = drawn;
    log_line(("Stocking preset " + key_of(c, id) + ": shuffle: " + drawn).c_str());
    return stocking_format(look);
}
// "(shuffle)": every costume set to it draws another preset, another stocking preset, or both, after every load of it.
// Early in the load, so that a look that only recolors is on before the costume is seen, but not among its archives.
void presets_frame() {
    if (++frame % 15)
        return;
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            bool looks = preset_shuffled(c, id), stockings = stockings_shuffled(c, id);
            if (!looks && !stockings)
                continue;
            PresetUI &ui = editors[c << 8 | id];
            const unsigned opens = costume_loads(c, id);
            const bool due = preset_shuffle_due(ui.opensSeen, ui.opens, opens, figure_reloaded());
            if (due && !archives_quiet(1000))
                continue;
            ui.opens = opens, ui.opensSeen = true;
            if (!due)
                continue;
            std::string stocking = stockings ? draw_stocking(c, id, ui) : "";
            if ((looks && draw_look(c, id, ui, stocking)) || stocking.empty())
                continue;
            ini_put(kStockingSection, key_of(c, id), &stocking);
            save_settings();
            stockings_panel_reload();
            parts_changed();
        }
}

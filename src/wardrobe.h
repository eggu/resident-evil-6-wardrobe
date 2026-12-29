// Shared declarations of RE6 Wardrobe. main.cpp: settings, input and the D3D9 overlay; game.cpp: the costume hooks;
// mods.cpp: the mod folder and the archive redirect; outfit.cpp: other costumes' bodies; parts.cpp, cache.cpp: recolored archives; panel.cpp,
// wardrobe_tab.cpp and *_panel.cpp: the ImGui panel.
#pragma once
#include <windows.h>
#include <cstdint>
#include <map>
#include <array>
#include <set>
#include <memory>
#include <string>
#include <vector>
#include "costumes.h"
#include "part_data.h"
#include "parts.h"

#define THISCALL __attribute__((thiscall))
extern const char *const kVersion;

// ---- main.cpp ----
void log_line(const char *line);
bool readable(const void *p, size_t n);
const char *panel_key_name();
const char *figure_key_name(int step); // [Keys] PreviousModKey (-1), NextModKey (1), or "off"
// The shortcuts changed in the Settings tab: the next key pressed becomes that one's.
enum { kKeyPanel, kKeyPrevious, kKeyNext, kKeyCount, kKeyNone = -1 };
void start_binding(int shortcut); // kKeyNone: waits no more
int binding_key();                // the one waiting
bool binding_key_taken();         // the key pressed is another one's
void turn_off_key(int shortcut);  // the previous or the next mod's
void step_figure_mod(int step);        // panel.cpp: the open figure's costume takes the mod before (-1) or after (1)
bool note_showing();                   // its name, on screen for a moment with the panel closed too
void draw_note();
bool korean_font_ready();          // main.cpp: Hangul merged into the panel font (the Korean panel needs it)
bool tone_enabled();               // [Cutscene] ToneFallback, Settings tab
void set_tone_enabled(bool on);
int tone_brightness();             // [Cutscene] Brightness, percent
void set_tone_brightness(int percent);
int cloth_at_cuts();               // [Cutscene] ClothAtCuts, in the INI only: which of scene_cloth::kSettlings
#ifdef WARDROBE_DEV // build.py --dev, never in a release: the Developer tab and a detailed log
constexpr bool developer_mode() { return true; }
#else
constexpr bool developer_mode() { return false; }
#endif
std::wstring game_folder();                 // folder of BH6.exe and the ASI, with a trailing backslash
uint8_t story_choice(int character);        // what the game uses: kGameDefault while the shader packages are missing or Helena carries Deborah
uint8_t chosen_costume(int character);      // the same whatever the stage: for files made ahead (parts worker)
uint8_t saved_story_choice(int character);  // what the user picked (panel, INI)
bool story_shaders_ready();                 // mods.cpp: every stage has a full shader package, or shaders_approx()
bool shaders_approx();                      // [Shaders] Approximate: story costumes without the pack, made rows only
int story_shaders_missing();                // how many stages do not        // kGameDefault or a costume byte
void set_story_choice(int character, uint8_t costume);
std::map<int, std::string> mod_selection(); // (character << 8 | costume) -> variant worn (a shuffled costume: the one drawn)
std::map<int, std::string> mod_choices();   // the same as chosen: "(shuffle)" kept (INI, panel)
void set_mod_selection(int character, uint8_t costume, const std::string &variant); // empty: the game's own files
void save_settings();
std::string utf8(const std::wstring &w);

// ---- game.cpp ----
bool install_game_hooks();
struct SlotView { uint8_t character, costume; };
struct GameView {
    bool valid = false, story = false;
    SlotView slots[8] = {};
};
GameView game_view();
void keep_costume_models(); // render thread, once per frame: chosen costumes keep the main draw path
void *loaded_resource(uintptr_t dti, const char *path); // loaded only, counted: release_resource (live.cpp)
std::vector<std::pair<int, uint8_t>> shown_costumes(); // what the players wear now
bool players_in_play();                                // false: the menus, the figure viewer, a load

// ---- shader_synth.cpp: a cutscene permutation the packages lack, made from loaded rows ----
bool install_shader_rows();
bool install_null_texture_guard(); // rows from other materials: a null texture in the binding is skipped
void null_texture_log(); // render thread, once per frame: what the guard skipped, each finding once
std::string shader_rows_status();

// ---- fallback_tone.cpp: the game's fallback (missing shader) pixel shader drawn dimmer ----
struct IDirect3DDevice9;
void install_fallback_tone(IDirect3DDevice9 *device);
std::string fallback_tone_status();

// ---- mods.cpp ----
void scan_mods();                 // reads Wardrobe\_mods again and rebuilds the redirects
Variant mod_variant(const std::string &name); // one of them, without a name when there is none
std::vector<Variant> mod_variants();
uint8_t worn_in_campaign(int character); // game.cpp: the choice, else the stage's costume; kGameDefault: not in a campaign, or not known yet
bool carrying_deborah(int character); // game.cpp: the stage has Helena carry Deborah, whom only its own costume has
bool deborah_outfit();                 // main.cpp: [Story] DeborahOutfit: Helena keeps her chosen outfit there, with Deborah on her back
void set_deborah_outfit(bool on);
bool deborah_near();                   // mods.cpp: in the chapter that has her: Helena's chosen outfit is made with her on the back
void deborah_left();                   // something was chosen: no longer, when nobody is in play
bool unworn_in_campaign(int character, int costume); // game.cpp: the stage's costume, loaded for cutscene faces only
void rebuild_redirects();         // after the selection changed
bool install_file_hooks();
std::vector<std::string> recent_loads(); // last costume archives the game opened ("file <- variant")
std::map<std::string, std::wstring> mod_redirects(); // lower-case archive name -> selected variant's file
void archive_opening(const std::string &file, const std::wstring &from); // game.cpp: the game is about to read it from there
bool archive_changed(const std::string &file);       // read from another file than the one it would be served from now
unsigned costume_loads(int character, uint8_t costume); // mods.cpp: how often it came on (CostumeLoads), for the shuffles
void costume_made(int character, uint8_t costume);      // game.cpp: a player was made in it
bool archives_quiet(unsigned ms);                       // no costume archive was opened for so long
bool archive_loaded_from(const std::string &file, std::wstring &variant); // the mod/outfit file the game last read it from (empty: the game's); false: not opened yet
HANDLE open_unhooked(const std::wstring &path, bool write, bool existing = false);

// ---- main.cpp: INI sections kept for parts and the panel ([Parts ...], [Tint ...], [Panel], [Preset]) ----
typedef std::vector<std::pair<std::string, std::string>> IniRows;
IniRows ini_rows(const std::string &section);
std::string ini_get(const std::string &section, const std::string &key);
void ini_put(const std::string &section, const std::string &key, const std::string *value); // null: removes the row
void ini_replace(const std::string &section, const IniRows &rows);                         // empty: removes the section
IniRows take_legacy_parts(); // 0.2.0 [Parts] lines, once
void keep_legacy_parts(const IniRows &rows); // put back the ones not moved

// ---- parts.cpp ----
void parts_start();   // reads the part data, then the compose worker composes for the saved states
void parts_changed(); // a part, tint or mod selection changed: compose again
void parts_ask();     // the same, for a load
bool parts_wait(DWORD ms); // until what was asked by now is made; false: not in time
void parts_clear_cache(); // Settings tab: the next pass deletes every cache file not in use
std::wstring parts_serve(const std::string &file, const std::wstring &variant); // composed copy to serve, or empty
std::wstring hair_serve(const std::string &file, const std::wstring &variant);  // the same of a set nobody wears: the worn costume's hair color alone
const std::vector<PartDef> *part_defs(int character, uint8_t costume);           // null: no part data
bool mod_brings_parts(int character, uint8_t costume); // the worn mod has a parts.ini of its own beside its archive
std::vector<PartState> part_states(int character, uint8_t costume);              // from the INI rows
std::vector<std::string> costume_textures(int character, uint8_t costume);       // the Tint list (texture paths)
void set_cache_limit_mb(int mb);
int cache_limit_mb();
int cache_used_mb(); // Wardrobe\_cache as the last pass left it; -1: no pass yet
int cache_chosen_mb(); // of it, the files the choices need (every costume, worn or not): never deleted
std::string parts_status();
// What is being made: its step, how far (0..1) and for which costume (-1: every one of the character's). False while
// files are only checked, as they all are after any change.
bool parts_progress(const char *&step, float &fraction, int &character, int &costume);
void parts_making(const std::string &archive); // parts worker: a file for this archive's costume is made now, not found in the cache

void parts_blink(int character, uint8_t costume, const std::string &path); // a Tint list choice blinks
const StockingData *stocking_data(int character, uint8_t costume); // the worn body's (an outfit's donor); null: none (Wardrobe\_parts)
bool stockings_left_out(); // the NoStockings file is installed: no costume has stocking data
StockingLook stocking_look(int character, uint8_t costume);        // from [Stockings]
void set_stocking_look(int character, uint8_t costume, const StockingLook &look); // then save_settings, parts_changed
std::vector<std::string> stocking_library(int kind); // 0 materials, 1 patterns, 2 thigh-high cuts, 3 tights cuts (Wardrobe\_stockings_lib)
std::map<std::string, std::string> stocking_cut_section(const std::string &cut); // the cut's keys in cuts.ini
float stocking_library_denier(const std::string &material); // the material's own denier, 0: none
float stocking_library_stretch(const std::string &material); // where the fabric's stretch starts (plain: kStretchNew)
float stocking_library_depth(const std::string &pattern);   // where the pattern's depth starts: 1, a print's 0.5
float stocking_library_gloss(const std::string &material);  // the fabric's own gloss (plain: sheer nylon's)
bool stockings_debug(); // Developer tab: the legs' coordinates as stripes in place of the stockings (not saved)
void set_stockings_debug(bool on);

// ---- outfit.cpp: another costume's body worn by a costume ([Outfit] rows, outfit.h) ----
std::vector<std::pair<int, uint8_t>> outfit_donors(int character, uint8_t costume); // the character's other costumes and the checked pairs (outfit.h)
// false: its own body; `mod`: the donor's costume mod, empty for the game's
uint8_t shown_costume(int character, uint8_t costume); // the costume whose clothes and looks it shows: itself, but for the one with Deborah
bool outfit_choice(int character, uint8_t costume, int &donor, uint8_t &donorCostume, std::string *mod = nullptr);
bool outfit_from_mod(int character, uint8_t costume); // no part data fits a mod's body but its own
std::wstring worn_mod_folder(int character, uint8_t costume); // of the worn mod's body archive; empty: no mod worn
bool stockings_fit(int character, uint8_t costume); // false: a costume mod's own legs
// A costume a mod made for another costume can dress: the mod is worn as an outfit.
struct ModDonor {
    int character;
    uint8_t costume;
    std::string mod;
};
std::vector<ModDonor> outfit_mod_donors(int character, uint8_t costume); // mods of other costumes it can wear
float outfit_worn_cut(int character, uint8_t costume, int donor, uint8_t donorCostume, const std::string &mod); // < 0: no neck graft
bool outfit_on_man(int character, uint8_t costume); // whether a man wears a mod made on a man's body (modinfo.ini Body=Jake)
void set_outfit_choice(int character, uint8_t costume, int donor, uint8_t donorCostume, const std::string &mod = ""); // donor < 0: none
void outfit_pass(std::set<std::wstring> &inUse); // parts worker: compose and publish the chosen pairs
std::wstring outfit_serve(const std::string &file, const std::wstring &modFile); // composed archive to serve, or empty; `modFile`: the mod's now
std::map<std::string, std::wstring> outfit_files(); // lower-case body archive -> composed file
namespace figure { struct Figure; }
namespace briefs { struct Look; struct Steps; }
figure::Figure figure_choice(int character, uint8_t costume); // the outfit's bust, waist and hips ([Figure], figure.h)
// The shape while none is set: the worn mod's (modinfo.ini Figure=), else plain. `key`: the [Figure] row of one that is
// set, the mod's own row for a mod that brings a shape, so other clothes on the costume keep theirs.
figure::Figure figure_default(int character, uint8_t costume, std::string *key = nullptr);
std::string outfit_hair(int character, uint8_t costume); // the hair color the worn mod brings, as a row of the Hair part, or empty
IniRows outfit_parts_rows(int character, uint8_t costume); // the rows it brings for the parts and
IniRows outfit_tint_rows(int character, uint8_t costume);  // the tints (modinfo.ini Part.<name>=, Tint.<texture>=)
std::string seen_mod(int character, uint8_t costume);      // its name; empty: the game's clothes, a mod under another costume's too
std::string shown_mod(int character, uint8_t costume);     // mods.cpp: of the clothes on now, where the choice is a shuffle's next
void put_figure_choice(int character, uint8_t costume, const figure::Figure &f); // into the INI, unsaved
void set_figure_choice(int character, uint8_t costume, const figure::Figure &f);
briefs::Look briefs_choice(int character, uint8_t costume); // the worn mod's briefs ([Briefs], briefs.h)
void set_briefs_choice(int character, uint8_t costume, const briefs::Look &l);
bool briefs_worn(int character, uint8_t costume, briefs::Steps &steps);
std::string outfit_status();

// ---- wear.cpp: a costume's state of wear (its texture sets: 0 clean, higher torn) chosen for every chapter ([Wear]) ----
std::vector<int> wear_states(int character, uint8_t costume);         // the states on disk; empty: nothing to choose
std::string wear_blocked(int character, uint8_t costume);             // why it cannot be chosen now, empty: it can
bool wear_choice(int character, uint8_t costume, int &state);         // false: the game's
void set_wear_choice(int character, uint8_t costume, int state);      // state < 0: the game's
// ---- figures.cpp: the costume a figure of the figure viewer shows ([Figures] rows, figures.h) ----
bool figures_start();  // false: the figure table or loader is not the expected one (figures keep their costumes)
bool figures_ready();
std::vector<std::array<int, 3>> figure_players(); // (figure, character, costume as shipped)
int figure_choice(int figure, int character);     // -1: as the game has it
void set_figure_choice(int figure, int character, int costume);
bool figure_can_wear(int figure, int character, int costume, std::string &why); // reads the game's archives
void figure_pass(std::set<std::wstring> &inUse); // parts worker: compose the chosen figures, then set the table
std::wstring figure_serve(const std::string &file); // "figNN.arc" -> composed file, or empty
void note_head_open(const std::string &file, bool outfit); // the open hook: whether a head archive came from an outfit
std::wstring mods_folder(); // mods.cpp: Wardrobe\_mods, no trailing backslash
std::wstring stage_head_serve(const std::string &file);   // the chapter's own costume's head archives while another costume is worn
std::wstring story_face_serve(const std::string &file);   // another costume's event face, cut at the neck, while an outfit is worn
std::wstring figure_face_serve(const std::string &file); // a dressed figure's accessory head with its face cut at the neck (viewer only)
std::string figure_status();
void figure_viewer_reload(int character, uint8_t costume); // a change to this costume the textures cannot show: the open figure, when it wears it, loads again once it is made
std::vector<std::pair<int, uint8_t>> figure_open_worn();   // the costumes the viewer's figure wears, none without one
bool figure_viewer_take_reload();  // parts worker, at a pass's start: whether one was asked
void figure_viewer_files_ready();  // parts worker, after that pass
void install_figure_viewer_hooks();
int figure_open(); // the figure the viewer shows now, or -1
bool figure_auto_rotate(); // the viewer's idle spin ([Panel] FigureAutoRotate, on unless 0)
void set_figure_auto_rotate(bool on);
float figure_rotate_speed(); // times the game's own ([Panel] FigureRotateSpeed)
float figure_rotate_delay(); // seconds after the player turned it ([Panel] FigureRotateDelay)
void set_figure_rotate(float speed, float delay);
bool figure_cloth(); // whether an outfit's cloth sways as a figure turns ([Panel] FigureCloth, on unless 0)
void set_figure_cloth(bool on);
bool figure_reloaded(); // the figure shown was last loaded by figure_viewer_reload, not opened by the player
bool figure_viewer_active(); // the viewer loads or shows a figure now (not the campaign)
void wear_pass(std::set<std::wstring> &inUse);                        // parts worker: compose and publish the choices
std::wstring wear_serve(const std::string &file);                     // composed texture set to serve, or empty
std::map<std::string, std::wstring> wear_files();                     // lower-case set archive -> composed file
std::string wear_status();

// ---- wet.cpp: clothes that get wet (wet.h) ----
bool install_wet();
namespace wet { enum Start : int; }
wet::Start comes_in_wet(int character);        // game.cpp: whether the game has the character come into this stage wet, or with shining skin (wet.h)
bool wet_ready();                             // the slider does something
int wetness(int character, uint8_t costume, int *brought = nullptr); // [Wet], percent: how wet the character looks in it, everywhere: one value for all but the mods that bring one (`brought`, else -1)
void set_wetness(int character, uint8_t costume, int percent);       // shows at once; save_settings keeps it
bool wet_automatic();                         // [Wet] Automatic, on unless 0: what a costume mod wears gets wet where the game wets its own
void set_wet_automatic(bool on);
void wet_changed();                           // any thread: a costume, a mod or a load changed what is worn
void wet_frame();                             // render thread, every frame

// ---- live.cpp: painted textures put into the loaded ones (render thread) ----
struct IDirect3DDevice9;
struct LiveJob {
    std::string path, what, key; // key: the look (TexturePaint key, "" as loaded)
    std::shared_ptr<const std::vector<uint8_t>> tex, lit; // the TEX file to show; lit: the blink's other look
};
void live_submit(const LiveJob &job); // any thread
void live_blink(const LiveJob &job);  // any thread
void live_frame(IDirect3DDevice9 *device);
void live_reset(); // before the device resets: release the retired textures now
bool live_ready();
std::vector<std::pair<int, uint8_t>> live_worn(); // the costumes worn, sampled on the render thread
// The look each loaded texture object shows (lower-case path -> key); a path is gone when its object was loaded anew.
std::map<std::string, std::string> live_shown();
// A model's buffers as they should be now (its hidden parts' triangles drawn empty; its vertices in the chosen body
// shape): put into the loaded model of that path when it is the same model (its vertex, index and vertex-buffer byte counts).
struct LiveModelJob {
    std::string path, key; // key: the hidden maps, and the file of another shape than loaded ("" as loaded)
    uint32_t vertices = 0, indexCount = 0, vertexBytes = 0;
    std::shared_ptr<const std::vector<uint8_t>> indices, positions; // positions: the vertex buffer (null: left as it is)
};
void live_submit_model(const LiveModelJob &job); // any thread
std::map<std::string, std::string> live_models_shown(); // lower-case model path -> key put in; gone when loaded anew
void parts_shape_changed(); // a body shape was set: compose it, show it (an open figure loads again if that cannot be)
void parts_live_wake(); // the worn costumes or a loaded texture changed: send the looks again (no compose)


// ---- The panel: panel.cpp (the window and the other tabs), wardrobe_tab.cpp, and an editor per column of its table ----
enum { kColumnPreset, kColumnMod, kColumnShape, kColumnParts, kColumnStockings, kColumns };
struct CostumeLook { // what is chosen for a costume, in the table's words; plain: as the game has it
    std::string text[kColumns];
    bool plain[kColumns];
};
const CostumeLook &costume_look(int character, uint8_t costume); // good for the frame
void costume_looks_frame();
void wardrobe_tab();
void open_costume(int character, uint8_t costume); // in the Wardrobe tab, which panel.cpp turns to:
extern bool wardrobeAsked;
bool table_cell(const char *id, const std::string &text, bool plain, bool chosen);
std::string costume_name(int character, uint8_t costume);  // "Ada Extra 1 (Omake00)"
std::string costume_short(int character, uint8_t costume); // "Extra 1"
bool want_korean();
void parts_draw(int character, uint8_t costume, bool original); // parts_panel.cpp: parts and tints
void parts_reset(int character, uint8_t costume);               // those of the two shown
int parts_set(int character, uint8_t costume, bool original);   // how many differ from the costume's own
int tints_set(int character, uint8_t costume);
void stockings_draw(int character, uint8_t costume, bool fit); // stockings_panel.cpp
bool stockings_editable(int character, uint8_t costume); // false: stockings_draw only says why not
void stockings_reset(int character, uint8_t costume);
std::string stockings_shown(int character, uint8_t costume); // what is worn, empty: none
void stockings_panel_reload(); // after a preset is applied: the panel reads the INI again
void presets_draw(int character, uint8_t costume); // presets_panel.cpp
void presets_watch(int character, uint8_t costume); // every frame for the costume edited: whether it still looks as its preset
void presets_check();                               // a look or a preset changed elsewhere: every costume's mark is looked at again
std::string preset_shown(int character, uint8_t costume); // its preset, " *" when changed since; empty: none
bool stockings_shuffled(int character, uint8_t costume);
std::map<int, std::string> mod_draws(); // mods.cpp: the mod drawn per shuffled costume
// Each mod keeps its own look: " @ <mod>" after a costume's Parts/Tint section and [Preset] key while that mod is worn
// (a shuffled costume: the mod drawn), empty for the game's own costume.
std::string look_tag(int character, uint8_t costume);
bool preset_shuffled(int character, uint8_t costume); // presets_panel.cpp: the costume draws a preset at every load
std::set<std::string> shuffle_left_out(int character, uint8_t costume); // [Shuffle off]: the entries it does not draw
void set_in_shuffle(int character, uint8_t costume, const std::vector<std::string> &entries, bool on);
void dress_legs(int character, uint8_t costume, const std::string &mod); // wardrobe_tab.cpp: that mod's own stockings on, those of the one worn off
void mods_frame();                      // render thread, every frame: draws a shuffled costume's next mod after a load
void presets_frame(); // render thread, every frame: "(shuffle)" draws at each load of the costume

// ---- panel.cpp ----
void draw_panel();

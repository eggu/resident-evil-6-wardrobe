// Parts and tints on the game side (RE5 Wardrobe's Parts and Tint, from composed archives). A costume's part data is
// Wardrobe\_parts\<Character>\<Costume>\parts.ini with its masks (tools/re6_parts.py); the panel's states are the INI's
// [Parts <Character>/<Costume>] and [Tint <Character>/<Costume>] rows. A worker thread composes, for every costume with
// a part on or a tint, a copy of each of its archives that holds such a texture (from the selected costume mod's file,
// else the game's) into Wardrobe\_cache and publishes it; the CreateFile hook (mods.cpp) serves the copy by file name,
// so a change shows the next time the game loads the costume. The hook only looks up the published table.
#include <algorithm>
#include <array>
#include <cstdio>
#include <set>
#include <thread>
#include "archive_files.h"
#include "figure.h"
#include "cache_evict.h"
#include "live.h"
#include "part_data.h"
#include "tints.h"

static CRITICAL_SECTION partsLock; // served, lists, status, limit
struct Served {
    std::wstring cache, variant; // the composed file; the mod file it was made from (empty: the game's)
};
static std::map<std::string, Served> served;                  // lower-case archive name -> composed copy
static std::map<std::string, Served> servedHair;              // the same of the sets of costumes not worn (cutscene_hair)
static std::map<int, std::vector<std::string>> textureLists; // the Tint list per costume, filled on demand
static std::string status = "Starting";
static uint64_t limitBytes = 2048ull << 20;
static HANDLE wake;
static volatile LONG fullPass = 1; // a change of parts, tints or mods: compose the archives too (not for a blink or a load)
static const char *const kRecolorVersion = "r20|"; // part of every cache name: a new recolor makes new files (r20: even sleeves, dark cloth without steps)
// Part and stocking data per costume (character << 8 | costume), read once at start and never changed: any thread reads it.
static std::map<int, std::vector<PartDef>> partData;
static std::map<int, StockingData> stockingData;
static stocking_lib::Ini libPatterns, libCuts; // Wardrobe\_stockings_lib, read once at start like the part data
static std::string libIdentity;               // its INIs' hash, part of every stocking's cache name
static volatile LONG stockingDebug = 0;       // the Developer tab's stripes

static struct LockInit {
    LockInit() { InitializeCriticalSection(&partsLock); }
} lockInit;
template <typename F> static auto locked(F f) {
    EnterCriticalSection(&partsLock);
    auto out = f();
    LeaveCriticalSection(&partsLock);
    return out;
}

void set_cache_limit_mb(int mb) {
    locked([&] { return limitBytes = mb > 0 ? (uint64_t)mb << 20 : 0; });
}
int cache_limit_mb() {
    return (int)locked([&] { return limitBytes >> 20; });
}
std::string parts_status() {
    return locked([&] { return status; });
}
static void set_status(const std::string &s) {
    locked([&] { return status = s, 0; });
    log_line(("Parts: " + s).c_str());
}
// The worker's progress for the panel: a change asked (parts_changed) and not yet handled, its step and how far, and the
// costume something was last made for in this pass (character << 8 | costume, 0xff: any; -1: nothing made).
static volatile LONG asked = 1, handled = 0, stepDone = 0, stepTotal = 0, making = -1;
static const char *volatile stepName = "Starting";
static void step(const char *name, LONG done, LONG total) {
    stepName = name, InterlockedExchange(&stepTotal, total), InterlockedExchange(&stepDone, done);
}
void parts_making(const std::string &archive) {
    const ArchiveName a = archive_owner(archive);
    if (a.character >= 0)
        InterlockedExchange(&making, a.character << 8 | (a.costume & 0xff));
}
bool parts_progress(const char *&name, float &fraction, int &character, int &costume) {
    const LONG total = stepTotal, who = making;
    if (asked == handled || who < 0)
        return false;
    character = who >> 8, costume = (who & 0xff) == 0xff ? -1 : who & 0xff;
    name = stepName, fraction = total > 0 ? (float)stepDone / total : 0;
    return true;
}
static volatile LONG clearCache; // "Clear cache": the next pass deletes every cache file not in use
void parts_clear_cache() {
    InterlockedExchange(&clearCache, 1);
    parts_changed();
}
void parts_changed() {
    deborah_left();
    parts_ask();
}
void parts_ask() {
    wet_changed(); // another costume or mod: as wet as it is set for that one
    InterlockedExchange(&fullPass, 1);
    InterlockedIncrement(&asked);
    locked([&] { return textureLists.clear(), 0; }); // a mod selection may have changed the files
    if (wake)
        SetEvent(wake);
}
static HANDLE workerThread;
static volatile LONG besideId; // run_pass's second thread; 0: none now
static void worker_priority(int priority) {
    SetThreadPriority(workerThread, priority);
    const DWORD id = (DWORD)besideId;
    if (HANDLE h = id ? OpenThread(THREAD_SET_INFORMATION, FALSE, id) : nullptr)
        SetThreadPriority(h, priority), CloseHandle(h);
}
// Until all that was asked by now is made; false: not within `ms`. For the game's loader thread, which holds nothing the worker needs.
bool parts_wait(DWORD ms) {
    const LONG want = asked;
    const DWORD from = GetTickCount();
    auto done = [&] { return handled - want >= 0; };
    if (done() || !workerThread)
        return done();
    while (!done() && GetTickCount() - from < ms)
        worker_priority(THREAD_PRIORITY_NORMAL), Sleep(15); // again each time: the second thread comes and goes
    worker_priority(THREAD_PRIORITY_BELOW_NORMAL);
    log_line(("Parts: a load waited " + std::to_string(GetTickCount() - from) + " ms" + (done() ? "" : ", not ready: the game's costume")).c_str());
    return done();
}
static std::wstring serve_from(const std::map<std::string, Served> &made, const std::string &file, const std::wstring &variant) {
    return locked([&] {
        auto hit = made.find(file);
        return hit != made.end() && hit->second.variant == variant ? hit->second.cache : std::wstring();
    });
}
std::wstring parts_serve(const std::string &file, const std::wstring &variant) { return serve_from(served, file, variant); }
std::wstring hair_serve(const std::string &file, const std::wstring &variant) { return serve_from(servedHair, file, variant); }

// ---- Part data ----
static std::wstring parts_folder(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    return game_folder() + L"Wardrobe\\_parts\\" + wide(kCharacterInfo[character].key) + L"\\" + wide(info ? info->suffix : "");
}
static std::wstring stocking_lib_folder() { return game_folder() + L"Wardrobe\\_stockings_lib\\"; }
static bool read_file(const std::wstring &path, std::vector<uint8_t> &out) {
    FILE *f = _wfopen(path.c_str(), L"rb");
    if (!f)
        return false;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    out.resize(n > 0 ? (size_t)n : 0);
    bool okay = n >= 0 && fread(out.data(), 1, out.size(), f) == out.size();
    fclose(f);
    return okay;
}
// An outfit's parts: the receiver's and the donor's merged by name (their textures together), each kept when one of
// its textures is in the archives worn now (the composed ones): the receiver's head and the donor's body. A donor
// part's masks are in the donor's folder. Made once per composed body archive (a list made while the previous outfit's
// file was still served would miss the new one's parts); kept for good (stable pointers).
// ponytail: one small list per composed file of the session; never pruned.
static std::map<std::wstring, std::vector<PartDef>> outfitParts; // partsLock
static std::vector<PartDef> merged_parts(int character, uint8_t costume, const std::vector<PartDef> &theirs, const std::string &masks) {
    auto own = partData.find(character << 8 | costume);
    static const std::vector<PartDef> none;
    std::set<std::string> owned; // the receiver's body maps stay in its texture sets, worn by nothing now
    for (const PartDef &p : own == partData.end() ? none : own->second)
        for (const PartTexture &t : p.textures)
            if (!head_part(part_key(t.path)))
                owned.insert(lower(t.path));
    std::set<std::string> worn;
    std::map<std::string, std::wstring> redirects = mod_redirects();
    for (const CostumeArchive &a : costume_archives(character, costume)) {
        std::wstring variant;
        bool set = a.file.compare(0, 6, "upltex") == 0;
        for (const std::string &t : archive_textures(source_of(a.file, redirects, variant)))
            if (!set || !owned.count(lower(t)))
                worn.insert(lower(outfit::texture_origin(t)));
    }
    return outfit_parts(own == partData.end() ? none : own->second, theirs, masks, worn);
}
// What a costume mod brings beside its body archive: parts.ini with its masks, and stockings.ini with its coordinate maps.
// ponytail: read once per folder and session; an edited file shows after a restart.
struct ModData {
    std::vector<PartDef> parts;
    StockingData legs;
};
static std::map<std::wstring, ModData> modData; // partsLock
static const ModData *mod_data(const std::wstring &folder) {
    if (folder.empty())
        return nullptr;
    if (const ModData *known = locked([&] { auto it = modData.find(folder); return it == modData.end() ? nullptr : &it->second; }))
        return known;
    ModData d;
    std::vector<uint8_t> ini;
    if (read_file(folder + L"\\parts.ini", ini))
        d.parts = parts_parse(std::string(ini.begin(), ini.end()));
    if (read_file(folder + L"\\stockings.ini", ini)) {
        std::string text(ini.begin(), ini.end());
        if (stocking_data_parse(text, d.legs)) {
            uint32_t h = 2166136261u;
            for (unsigned char c : text)
                h = (h ^ c) * 16777619u;
            d.legs.identity = std::to_string(h);
        } else {
            log_line(("Stockings: not readable: " + utf8(folder)).c_str());
            d.legs = StockingData();
        }
    }
    return locked([&] { return &modData.emplace(folder, std::move(d)).first->second; });
}
bool mod_brings_parts(int character, uint8_t costume) {
    const ModData *d = mod_data(worn_mod_folder(character, costume));
    return d && !d->parts.empty();
}
const std::vector<PartDef> *part_defs(int character, uint8_t costume) {
    std::wstring folder = worn_mod_folder(character, costume);
    const ModData *mod = mod_data(folder);
    bool brings = mod && !mod->parts.empty();
    if (!brings && outfit_from_mod(character, costume)) // a costume mod's body: no part data names its textures
        return nullptr;
    int donor = character;
    uint8_t donorCostume = costume;
    if (outfit_choice(character, costume, donor, donorCostume) || brings) {
        std::vector<CostumeArchive> files = costume_archives(character, costume);
        std::map<std::string, std::wstring> composed = outfit_files();
        auto file = files.empty() ? composed.end() : composed.find(files[0].file);
        std::wstring key = file == composed.end() ? (outfit_from_mod(character, costume) ? std::wstring() : folder) : file->second + L"|" + std::to_wstring(donor << 8 | donorCostume);
        if (!key.empty())
            key += L"|" + wide(seen_mod(character, costume)); // whose Part. rows it starts with: none under a costume of the game's
        const std::vector<PartDef> *made = key.empty() ? nullptr : locked([&] { auto it = outfitParts.find(key); return it == outfitParts.end() ? nullptr : &it->second; });
        if (made)
            return made->empty() ? nullptr : made;
        if (!key.empty() && !costume_textures(character, costume).empty()) { // composed and read
            const CostumeInfo *d = find_costume(donor, donorCostume);
            auto theirs = partData.find(donor << 8 | donorCostume);
            static const std::wstring mods = game_folder() + L"Wardrobe\\_mods\\"; // a mod's masks, from the costume's folder in _parts
            std::vector<PartDef> m = brings ? merged_parts(character, costume, mod->parts, "..\\..\\..\\_mods\\" + utf8(folder.substr(mods.size())) + "\\")
                                            : merged_parts(character, costume, theirs == partData.end() ? std::vector<PartDef>() : theirs->second,
                                                           "..\\..\\" + std::string(kCharacterInfo[donor].key) + "\\" + (d ? d->suffix : "") + "\\");
            start_parts(m, outfit_parts_rows(character, costume));
            made = locked([&] { return &(outfitParts[key] = std::move(m)); });
            return made->empty() ? nullptr : made;
        } // else the receiver's own until then
    }
    auto it = partData.find(character << 8 | costume);
    return it == partData.end() ? nullptr : &it->second;
}
// 0.2.0's [Parts] Character.Costume.Part=r,g,b lines become rows of [Parts Character/Costume] for the data's part of
// that name (or Alias); a costume or part the data does not have is dropped with a log line.
// 0.2.0's [Parts] Character.Costume.Part=r,g,b lines become rows of [Parts Character/Costume] for the data's part of
// that name (or Alias). A line whose costume has no part data here (the Wardrobe folder not copied) stays as it was;
// one whose part the data does not have is dropped with a log line.
static void migrate_legacy() {
    IniRows legacy = take_legacy_parts(), kept;
    bool changed = false;
    for (const auto &line : legacy) {
        std::string ch, co, old, state;
        const std::vector<PartDef> *defs = nullptr;
        int character = -1;
        const CostumeInfo *costume = nullptr;
        if (part_line_migrate(line.first, line.second, ch, co, old, state))
            for (int c = 0; c < kCharacters; c++)
                for (int i = 0; i < kCharacterInfo[c].costumeCount; i++)
                    if (lower(ch) == lower(kCharacterInfo[c].key) && lower(co) == lower(kCharacterInfo[c].costumes[i].suffix))
                        character = c, costume = &kCharacterInfo[c].costumes[i], defs = part_defs(c, costume->id);
        if (costume && !defs) {
            kept.push_back(line);
            continue;
        }
        bool moved = false;
        for (size_t k = 0; defs && k < defs->size() && !moved; k++)
            if (part_name_matches((*defs)[k], old)) {
                std::string section = parts_section(kCharacterInfo[character].key, costume->suffix);
                if (ini_get(section, (*defs)[k].name).empty())
                    ini_put(section, (*defs)[k].name, &state);
                moved = true;
            }
        changed = true;
        log_line(((moved ? "Parts: moved 0.2.0 line " : "Parts: 0.2.0 line has no part now, dropped: ") + line.first).c_str());
    }
    keep_legacy_parts(kept);
    if (changed)
        save_settings();
}
static void load_part_data() {
    unsigned costumes = 0, parts = 0;
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            std::vector<uint8_t> ini;
            StockingData legs;
            if (read_file(parts_folder(c, id) + L"\\stockings.ini", ini) && stocking_data_parse(std::string(ini.begin(), ini.end()), legs)) {
                uint32_t h = 2166136261u;
                for (uint8_t v : ini)
                    h = (h ^ v) * 16777619u;
                legs.identity = std::to_string(h);
                stockingData[c << 8 | id] = legs;
            }
            if (!read_file(parts_folder(c, id) + L"\\parts.ini", ini))
                continue;
            std::vector<PartDef> defs = parts_shown(parts_parse(std::string(ini.begin(), ini.end())));
            if (defs.empty())
                continue;
            partData[c << 8 | id] = defs;
            costumes++, parts += (unsigned)defs.size();
        }
    std::vector<uint8_t> patterns, cuts;
    if (read_file(stocking_lib_folder() + L"patterns.ini", patterns) && read_file(stocking_lib_folder() + L"cuts.ini", cuts)) {
        std::string p(patterns.begin(), patterns.end()), k(cuts.begin(), cuts.end());
        libPatterns.parse(p), libCuts.parse(k);
        uint32_t h = 2166136261u;
        for (unsigned char ch : p + k)
            h = (h ^ ch) * 16777619u;
        libIdentity = std::to_string(h);
    }
    char line[160];
    snprintf(line, sizeof line, "Part data: %u costumes, %u parts; stocking data: %u costumes, library: %u patterns, %u cuts", costumes, parts,
             (unsigned)stockingData.size(), (unsigned)(stocking_lib::pattern_names(libPatterns, true).size() + stocking_lib::pattern_names(libPatterns, false).size()),
             (unsigned)(stocking_lib::cut_names(libCuts, false).size() + stocking_lib::cut_names(libCuts, true).size()));
    log_line(line);
    migrate_legacy();
}

// The costume whose body a costume wears: its outfit donor (outfit.cpp), else itself. Its legs are the donor's.
static void body_owner(int &character, uint8_t &costume) {
    int donor;
    uint8_t donorCostume;
    if (outfit_choice(character, costume, donor, donorCostume))
        character = donor, costume = donorCostume;
}
bool stockings_left_out() { return stockingData.empty(); }
const StockingData *stocking_data(int character, uint8_t costume) {
    if (outfit_from_mod(character, costume) && !stockings_fit(character, costume)) // a costume mod's own legs: no stocking map fits them
        return nullptr;
    const ModData *mod = mod_data(worn_mod_folder(character, costume));
    if (mod && !mod->legs.textures.empty() && !stockings_left_out()) // the mod without stockings has none for a costume either
        return &mod->legs;
    body_owner(character, costume);
    auto it = stockingData.find(character << 8 | costume);
    return it == stockingData.end() ? nullptr : &it->second;
}
static std::string stocking_key(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    return std::string(kCharacterInfo[character].key) + "/" + (info ? info->suffix : "");
}
StockingLook stocking_look(int character, uint8_t costume) {
    StockingLook l;
    std::string saved = ini_get(kStockingSection, stocking_key(character, costume));
    stocking_parse(saved, l);
    if (saved.empty())
        l.stretch = kStretchNew;
    return l;
}
void set_stocking_look(int character, uint8_t costume, const StockingLook &look) {
    std::string value = stocking_format(look);
    ini_put(kStockingSection, stocking_key(character, costume), &value);
}
std::vector<std::string> stocking_library(int kind) {
    return kind >= 2 ? stocking_lib::cut_names(libCuts, kind == 3) : stocking_lib::pattern_names(libPatterns, kind == 0);
}
std::map<std::string, std::string> stocking_cut_section(const std::string &cut) {
    auto it = libCuts.sections.find(cut);
    return it == libCuts.sections.end() ? std::map<std::string, std::string>() : it->second;
}
float stocking_library_denier(const std::string &material) { return libPatterns.num(material, "Denier", 0); }
float stocking_library_stretch(const std::string &material) { return std::clamp(libPatterns.num(material, "Stretch", kStretchNew), 0.0f, kStretchMax); }
float stocking_library_depth(const std::string &pattern) { return std::clamp(libPatterns.num(pattern, "Depth", 1), 0.0f, kDepthMax); }
float stocking_library_gloss(const std::string &material) { return material.empty() ? 0.78f : libPatterns.num(material, "Gloss", 1); }
bool stockings_debug() { return stockingDebug != 0; }
void set_stockings_debug(bool on) {
    InterlockedExchange(&stockingDebug, on ? 1 : 0);
    parts_changed();
}

// ---- What each texture gets ----
// The states of a costume's parts from its INI rows: a part's own row, else its group's (RE5's rule), else for her hair the worn mod's
// color, unless she tinted that map by hand.
std::vector<PartState> part_states(int character, uint8_t costume) {
    const std::vector<PartDef> *defs = part_defs(character, costume);
    const uint8_t shown = shown_costume(character, costume);
    const CostumeInfo *info = find_costume(character, shown);
    if (!defs || !info)
        return {};
    const std::string tag = look_tag(character, shown);
    std::string hair = outfit_hair(character, costume);
    if (!hair.empty())
        for (const auto &r : ini_rows(tint_section(kCharacterInfo[character].key, info->suffix) + tag))
            for (const PartDef &d : *defs)
                for (const PartTexture &t : d.textures)
                    if (d.name == kHairPart && lower(t.path) == lower(r.first))
                        hair.clear();
    return part_states_from(*defs, ini_rows(parts_section(kCharacterInfo[character].key, info->suffix) + tag), hair);
}
// A costume as Fit= names its wearer: "Helena.Usa".
static std::string wearer_name(int character, uint8_t costume) {
    const CostumeInfo *info = find_costume(character, costume);
    return std::string(kCharacterInfo[character].key) + "." + (info ? info->suffix : "");
}
// One costume's wishes for the worker: parts, states, tints and the folder of its masks.
struct Wish {
    int character = 0;
    uint8_t costume = 0;
    const std::vector<PartDef> *defs = nullptr;
    std::vector<PartState> states;
    outfit::Places places; // the parts moved on this wearer, by their color maps
    bool paints = false;   // more than parts hidden or a hat's own place on her: its textures may be painted
    std::map<std::string, std::array<float, 3>> tints; // lower-case texture path -> multiplier
    std::map<std::string, std::array<float, 4>> repaints; // lower-case texture path -> color (0..1) and opacity
    bool skin = true;                                   // the game's own costume: its skin parts paint
    const StockingData *legs = nullptr;                 // its stockings: data and look (null: a mod's own legs)
    std::wstring legsFolder;                            // the stocking data's folder: of the costume whose body it wears, or the worn mod's own
    StockingLook stocking;
    figure::Figure shape; // the body shape it is worn on (stretched stockings)
};
static std::vector<Wish> wishes() {
    std::vector<Wish> out;
    std::map<int, std::string> mods = mod_selection();
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            const CostumeInfo &info = kCharacterInfo[c].costumes[i];
            Wish w;
            w.character = c, w.costume = info.id;
            const uint8_t shown = shown_costume(c, info.id); // whose colors and stockings it shows
            w.defs = part_defs(c, info.id);
            if (w.defs)
                w.states = part_states(c, info.id), w.places = moved_maps(*w.defs, w.states, wearer_name(c, shown));
            for (const auto &r : tint_rows(ini_rows(tint_section(kCharacterInfo[c].key, find_costume(c, shown)->suffix) + look_tag(c, shown)), outfit_tint_rows(c, info.id))) {
                float color[3], brightness, rgb[3], opacity;
                bool paint = false;
                if (tint_controls_parse(r.second, color, brightness, rgb, &opacity, &paint) && paint)
                    w.repaints[lower(r.first)] = {color[0], color[1], color[2], opacity};
                else if (tint_controls_parse(r.second, color, brightness, rgb, &opacity))
                    w.tints[lower(r.first)] = {rgb[0], rgb[1], rgb[2]};
            }
            bool any = !w.tints.empty() || !w.repaints.empty(), hides = false;
            for (const PartState &s : w.states)
                any = any || (s.on && s.opacity > 0), hides = hides || s.hidden;
            w.skin = !mods.count(c << 8 | info.id) || mod_brings_parts(c, info.id);
            w.legs = stockings_fit(c, info.id) ? stocking_data(c, info.id) : nullptr;
            int legsCharacter = c;
            uint8_t legsCostume = info.id;
            body_owner(legsCharacter, legsCostume);
            w.legsFolder = parts_folder(legsCharacter, legsCostume);
            if (w.legs) {
                std::wstring folder = worn_mod_folder(c, info.id);
                const ModData *mod = mod_data(folder);
                if (mod && w.legs == &mod->legs)
                    w.legsFolder = folder;
                w.stocking = stocking_look(c, shown);
                w.stocking.debug = stockings_debug();
                if ((w.stocking.stretch > 0 || w.stocking.ownBody || w.stocking.ownGlove) && figure::shapeable(c))
                    w.shape = figure_choice(c, info.id);
                any = any || w.stocking.on || w.stocking.debug;
            }
            w.paints = any;
            if (any || hides || !w.places.empty()) // a hat's own place on her too, or her own one's hiding, with no row saved
                out.push_back(std::move(w));
        }
    return out;
}
// The other costumes of each character with a story costume chosen, in its hair color alone: a cutscene's face takes its hair from
// the chapter's own costume, whose map is not an Extra one's.
static std::vector<Wish> cutscene_hair() {
    std::vector<Wish> out;
    for (int c = 0; c < kCharacters; c++) {
        const uint8_t worn = chosen_costume(c);
        const std::vector<PartDef> *defs = find_costume(c, worn) ? part_defs(c, worn) : nullptr;
        for (int i = 0; defs && i < kCharacterInfo[c].costumeCount; i++) {
            Wish w;
            w.character = c, w.costume = kCharacterInfo[c].costumes[i].id, w.paints = true;
            w.defs = w.costume == worn ? nullptr : part_defs(c, w.costume);
            if (w.defs)
                w.states = hair_states(*defs, part_states(c, worn), *w.defs);
            if (!w.states.empty())
                out.push_back(std::move(w));
        }
    }
    return out;
}
// Masks read by the worker, by full path (empty: unreadable), and their hashes.
static std::map<std::wstring, std::shared_ptr<const LabelMask>> masks;
static std::map<const LabelMask *, uint32_t> maskHashes;
static uint32_t hash_of(const LabelMask &m) {
    auto it = maskHashes.find(&m);
    return it != maskHashes.end() ? it->second : maskHashes[&m] = mask_hash(m);
}
// Coordinate maps' file hashes by full path (0: not readable), and the jobs of the looks painted lately (the library's
// maps loaded for them). A map itself is read only while its texture is painted: 24 MB unpacked, in a 32-bit game.
static std::map<std::wstring, uint32_t> coordHashes;
static std::map<std::string, std::shared_ptr<const StockingJob>> jobs;
static uint32_t coords_hash(const std::wstring &path) {
    auto it = coordHashes.find(path);
    if (it != coordHashes.end())
        return it->second;
    std::vector<uint8_t> data;
    uint32_t h = 0;
    if (read_file(path, data)) {
        h = 2166136261u;
        for (uint8_t v : data)
            h = (h ^ v) * 16777619u;
    } else {
        log_line(("Stockings: coordinate map not readable: " + utf8(path)).c_str());
    }
    return coordHashes[path] = h;
}
static bool coords_read(const std::wstring &path, LegCoords &out) {
    std::vector<uint8_t> data;
    if (read_file(path, data) && leg_coords_read(data, out))
        return true;
    log_line(("Stockings: coordinate map not readable: " + utf8(path)).c_str());
    return false;
}
// The rings of the body shape it is worn on.
static void grow_rings(StockingJob &job, const figure::Figure &shape) {
    if (shape.plain())
        return;
    for (int i = 0; i < kLegRings; i++)
        job.rings[(size_t)i] *= (float)figure::leg_growth(shape, kRingY[i], kRingR[i]);
    for (int i = 0; i < kTorsoRings; i++)
        job.torso[(size_t)i] *= (float)figure::torso_growth(shape, kTorsoY[i], kTorsoR[i]);
}
static std::shared_ptr<const StockingJob> job_of(const StockingLook &look, const StockingData &data, const figure::Figure &shape, const std::string &key) {
    auto it = jobs.find(key);
    if (it != jobs.end())
        return it->second;
    if (jobs.size() > 8) // a few looks at a time: the library's maps go with them
        jobs.clear();
    auto job = std::make_shared<StockingJob>();
    std::string why;
    LibReader read = [](const std::string &path, std::vector<uint8_t> &out) {
        std::wstring at = stocking_lib_folder() + wide(path);
        for (wchar_t &c : at)
            c = c == L'/' ? L'\\' : c;
        return read_file(at, out);
    };
    if (!stocking_job(look, data, libPatterns, libCuts, read, *job, why)) {
        log_line(("Stockings: not in the library or not readable: " + why).c_str());
        job.reset();
    } else
        grow_rings(*job, shape);
    return jobs[key] = job;
}
static std::map<std::string, std::shared_ptr<const StockingBodyJob>> bodyJobs;
static std::shared_ptr<const StockingBodyJob> body_job_of(const StockingLook &look, const StockingData &data, const figure::Figure &shape, const std::string &key) {
    auto it = bodyJobs.find(key);
    if (it != bodyJobs.end())
        return it->second;
    if (bodyJobs.size() > 4)
        bodyJobs.clear();
    auto job = std::make_shared<StockingBodyJob>();
    std::string why;
    LibReader read = [](const std::string &path, std::vector<uint8_t> &out) {
        std::wstring at = stocking_lib_folder() + wide(path);
        for (wchar_t &c : at)
            c = c == L'/' ? L'\\' : c;
        return read_file(at, out);
    };
    if (!stocking_body_job(look, data, libPatterns, libCuts, read, *job, why)) {
        log_line(("Stockings: body: not in the library or not readable: " + why).c_str());
        job.reset();
    } else
        grow_rings(job->body, shape), grow_rings(job->glove, shape);
    return bodyJobs[key] = job;
}
static std::shared_ptr<const LabelMask> mask_of(const Wish &w, const std::string &file) {
    std::wstring path = parts_folder(w.character, w.costume) + L"\\" + wide(file);
    auto it = masks.find(path);
    if (it != masks.end())
        return it->second;
    std::vector<uint8_t> data;
    LabelMask m;
    std::shared_ptr<const LabelMask> loaded;
    if (read_file(path, data) && mask_read(data.data(), data.size(), m))
        loaded = std::make_shared<const LabelMask>(std::move(m));
    else
        log_line(("Parts: mask not readable: " + utf8(path)).c_str());
    return masks[path] = loaded;
}
static outfit::Hidden hidden_of(const Wish &w, bool head) {
    return hidden_maps(*w.defs, w.states, head, [&](const std::string &file) { return mask_of(w, file); });
}
// A look's part of the paint keys.
static std::string stretched_look(const Wish &w) {
    std::string look = w.stocking.debug ? std::string("debug") : stocking_format(w.stocking);
    if (!w.stocking.debug && (w.stocking.stretch > 0 || w.stocking.ownBody || w.stocking.ownGlove))
        look += "|s6"; // a new ring table or stretched_denier: a new number
    return w.shape.plain() ? look : look + "|f" + figure::kFieldVersion + figure::format(w.shape);
}
// The paint one costume wants on a texture; false when none.
// `worn`: a texture's path as loaded; an outfit's are renamed (outfit::texture_alias), the data names the donor's.
static bool paint_of(const Wish &w, const std::string &worn, TexturePaint &out) {
    const std::string path = outfit::texture_origin(worn);
    out = TexturePaint();
    auto tint = w.tints.find(lower(path));
    if (tint != w.tints.end()) {
        out.tinted = true;
        char text[64];
        snprintf(text, sizeof text, "t%.3f,%.3f,%.3f", tint->second[0], tint->second[1], tint->second[2]);
        out.key = text;
        for (int i = 0; i < 3; i++)
            out.tint[i] = tint->second[i];
    }
    auto repaint = w.repaints.find(lower(path)); // Repaint: the whole map in one color, under the parts' layers
    if (repaint != w.repaints.end()) {
        PaintLayer l;
        l.opacity = repaint->second[3], l.base = -1;
        for (int i = 0; i < 3; i++)
            l.rgb[i] = (uint8_t)(repaint->second[i] * 255 + 0.5f);
        out.layers.push_back(l);
        out.key += "|paint:" + std::to_string(l.rgb[0]) + "," + std::to_string(l.rgb[1]) + "," + std::to_string(l.rgb[2]) + ":" + std::to_string((int)(l.opacity * 100 + 0.5f));
    }
    if (w.defs)
        for (const PartUse &u : texture_uses(*w.defs, w.states, path, w.skin)) {
            PaintLayer l;
            if (!u.mask.empty() && !(l.mask = mask_of(w, u.mask)))
                continue;
            l.label = u.label, l.opacity = u.opacity, l.base = u.base;
            for (int i = 0; i < 3; i++)
                l.rgb[i] = (uint8_t)(u.rgb[i] * 255 + 0.5f);
            out.layers.push_back(l);
            out.key += "|" + u.mask + "#" + (l.mask ? std::to_string(hash_of(*l.mask)) : "") + ":" + std::to_string(u.label) + ":" + format_rgb255(u.rgb) + ":" + std::to_string((int)(u.opacity * 100 + 0.5f));
        }
    if (w.legs && (w.stocking.on || w.stocking.debug))
        for (size_t k = 0; k < w.legs->textures.size(); k++) {
            const PartTexture &t = w.legs->textures[k];
            StockingMap map;
            std::wstring at = w.legsFolder + L"\\" + wide(t.mask);
            if (stocking_map_of(*w.legs, k, path, w.stocking.debug, map) && coords_hash(at)) {
                uint32_t hash = coords_hash(at);
                out.map = map;
                const std::string look = stretched_look(w);
                out.stocking = job_of(w.stocking, *w.legs, w.shape, look + "|" + w.legs->identity);
                // the crotch map (24 MB unpacked) only for a look that opens the stocking there
                std::wstring mid = out.stocking && out.stocking->opening > 0 && !w.legs->crotches[k].empty()
                                       ? w.legsFolder + L"\\" + wide(w.legs->crotches[k])
                                       : std::wstring();
                out.legs = [at, mid](LegCoords &c, LegCoords &crotch) { return coords_read(at, c) && (mid.empty() || coords_read(mid, crotch)); };
                out.key += "|legs#" + std::to_string(hash) + (mid.empty() ? "" : "+" + std::to_string(coords_hash(mid))) + ":" + w.legs->identity +
                           ":" + libIdentity + ":" + look + (map == StockingMap::Specular ? ":spec" : map == StockingMap::Normal ? ":nm" : "");
            }
        }
    StockingMap bodyKind;
    if (const StockingData::BodyMap *b = w.legs && covers_body(w.stocking) ? body_map_of(*w.legs, path, w.stocking.debug, bodyKind) : nullptr) {
        StockingMap map = bodyKind;
        std::wstring at = w.legsFolder + L"\\" + wide(b->coords);
        if (uint32_t hash = coords_hash(at)) {
            const std::string look = stretched_look(w);
            out.map = map, out.body = body_job_of(w.stocking, *w.legs, w.shape, look + "|" + w.legs->identity);
            out.bodyMap = [at](LegCoords &c) { return coords_read(at, c); };
            out.key += "|body#" + std::to_string(hash) + ":" + w.legs->identity + ":" + libIdentity + ":" + look +
                       (map == StockingMap::Specular ? ":spec" : map == StockingMap::Normal ? ":nm" : "");
        }
    }
    return out.any();
}
// A costume's materials when its body archive's MRL is a stub: the MRL of its model in one of its own texture sets
// ("<model>_<n>"); null when it has none or none reads.
static std::shared_ptr<const std::vector<uint8_t>> set_mrl(int character, uint8_t costume, const std::vector<ArcEntry> &body) {
    std::string model = lower(outfit::body_path(body));
    std::map<std::string, std::wstring> redirects = mod_redirects();
    for (const CostumeArchive &a : costume_archives(character, costume)) {
        std::wstring variant, source = a.borrowed || a.file.compare(0, 6, "upltex") ? std::wstring() : source_of(a.file, redirects, variant);
        File f(source.empty() ? INVALID_HANDLE_VALUE : open_unhooked(source, false));
        std::vector<ArcEntry> entries;
        uint64_t size;
        if (model.empty() || !f.ok() || !read_table(f, entries, size))
            continue;
        for (const ArcEntry &e : entries) {
            std::string path = lower(e.path);
            std::vector<uint8_t> packed, mrl;
            if (e.type == outfit::kMrlType && e.size > 0x20 && path.size() == model.size() + 2 && path.compare(0, model.size() + 1, model + "_") == 0 &&
                f.read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, mrl))
                return std::make_shared<const std::vector<uint8_t>>(std::move(mrl));
        }
    }
    return nullptr;
}
// The plan of one archive: per texture entry the paint of its owner costume, else (a shared texture set) a borrower's
// for its head textures. `by`: the wish painting the first of them, or null.
static std::map<size_t, TexturePaint> plan_of(const std::string &file, const std::vector<ArcEntry> &entries, const std::vector<Wish> &all, const Wish *&by) {
    std::vector<std::pair<int, uint8_t>> costumes;
    for (const Wish &w : all)
        costumes.emplace_back(w.character, w.costume);
    std::map<size_t, TexturePaint> plan;
    for (size_t i = 0; i < entries.size(); i++)
        if (entries[i].type == kTexType)
            for (size_t k : paint_order(file, entries[i].path, costumes)) {
                TexturePaint p;
                if (paint_of(all[k], entries[i].path, p)) {
                    plan[i] = p, by = by ? by : &all[k];
                    break;
                }
            }
    for (const Wish &w : all) // parts hidden or moved: the game's own costume's archives only (a mod's model is its own)
        if (w.defs && w.skin)
            for (size_t k = 0; k < 5; k++) // its body; its head's archive and the cutscenes', which hold one model; its hands'
                if (costume_archives(w.character, w.costume)[k].file == lower(file)) {
                    const outfit::Hidden maps = hidden_of(w, k == 1 || k == 2);
                    if (k > 2 && std::none_of(entries.begin(), entries.end(), [&](const ArcEntry &e) { return e.type == kTexType && maps.count(lower(e.path.substr(e.path.rfind('\\') + 1))); }))
                        continue; // nothing on this hand to hide: no copy of its archive is made
                    const outfit::Places places = k ? outfit::Places() : w.places; // an outfit's hat is in the body
                    hide_plan(entries, maps, plan, maps.empty() && places.empty() ? nullptr : set_mrl(w.character, w.costume, entries), places);
                }
    return plan;
}

// ---- The Tint list ----
std::vector<std::string> costume_textures(int character, uint8_t costume) {
    int id = character << 8 | costume;
    bool known = locked([&] { return textureLists.count(id) > 0; });
    if (!known) {
        std::map<std::string, std::wstring> redirects = mod_redirects();
        std::set<std::string> found;
        for (const CostumeArchive &a : costume_archives(character, costume)) {
            std::wstring variant, path = source_of(a.file, redirects, variant);
            for (const std::string &t : archive_textures(path))
                if (tint_texture(t) && archive_paints(a, t))
                    found.insert(outfit::texture_origin(t));
        }
        locked([&] { return textureLists[id] = std::vector<std::string>(found.begin(), found.end()), 0; });
    }
    return locked([&] { return textureLists[id]; });
}

// The archives of the models a costume has in play: its body's, its head's and its hands' (not the cutscenes' head).
static std::vector<std::string> model_archives(int character, uint8_t costume) {
    return {body_archive(character, costume), head_archive(character, costume), hand_archive(character, costume, true), hand_archive(character, costume, false)};
}
// ---- The worker ----
// One pass: every archive of every costume with a wish, composed when not cached yet; then the table is published.
// `inUse`: outfit_pass's files (it ran first: recolors of an outfit's body archive are made from the composed file).
static std::set<std::string> everPainted; // worker: lower-case paths painted this session, live or in an archive made for later loads
// `reload`: the open figure waits for its files: they are made and published first, and it loads while the rest follow.
static void run_pass(std::set<std::wstring> &inUse, bool reload) {
    locked([&] { return textureLists.clear(), 0; }); // the Tint lists and outfit parts read the composed files
    wear_pass(inUse);   // and of a chosen state of wear's texture sets
    // The figures dressed in another costume and the cutscenes' faces, on a thread beside this: nothing below reads them before `faces`
    // is waited for, and they read nothing of what it makes.
    std::set<std::wstring> facesInUse;
    auto make_faces = [&] {
        try {
            figure_pass(facesInUse);
        } catch (const std::exception &e) { // bad_alloc in a 32-bit game: the figures and faces of the last pass stay
            log_line((std::string("Figures: ") + e.what()).c_str());
        }
    };
    struct Beside {
        std::thread thread;
        void wait() {
            if (thread.joinable())
                thread.join();
        }
        ~Beside() { wait(); }
    } faces;
    try {
        const int priority = GetThreadPriority(GetCurrentThread());
        faces.thread = std::thread([&, priority] {
            SetThreadPriority(GetCurrentThread(), priority), InterlockedExchange(&besideId, (LONG)GetCurrentThreadId());
            make_faces();
            InterlockedExchange(&besideId, 0);
        });
    } catch (const std::exception &) { // no thread to be had
        make_faces();
    }
    std::vector<Wish> all = wishes(), hair = cutscene_hair();
    std::map<std::string, std::wstring> redirects = mod_redirects(), unworn = wear_files(); // no mod or outfit on what is not worn
    std::map<std::string, Served> next, nextHair;
    std::set<std::string> files, sets;
    unsigned made = 0, failed = 0;
    for (const Wish &w : all)
        for (const CostumeArchive &a : costume_archives(w.character, w.costume))
            files.insert(a.file);
    for (const Wish &w : hair)
        for (const CostumeArchive &a : costume_archives(w.character, w.costume))
            if (!a.borrowed && a.file.compare(0, 6, "upltex") == 0)
                sets.insert(a.file);
    for (const Wish &w : hair)
        for (const CostumeArchive &a : costume_archives(w.character, chosen_costume(w.character)))
            sets.erase(a.file); // she wears it: served with all her colors
    std::set<std::string> figures, plain; // the open figure's: of `files`, and those with nothing to paint now
    if (reload)
        for (const auto &c : figure_open_worn())
            for (const CostumeArchive &a : costume_archives(c.first, c.second))
                (files.count(a.file) ? figures : plain).insert(a.file);
    std::vector<std::string> order(files.begin(), files.end());
    std::stable_partition(order.begin(), order.end(), [&](const std::string &file) { return figures.count(file) > 0; });
    auto figure_ready = [&] {
        faces.wait(); // the figure's own archive is among them
        locked([&] {
            for (const std::string &file : figures)
                if (auto hit = next.find(file); hit != next.end())
                    served[file] = hit->second;
                else
                    served.erase(file);
            for (const std::string &file : plain) // the mod before this one may have had them painted
                served.erase(file);
            return 0;
        });
        figure_viewer_files_ready(), reload = false;
    };
    LONG at = 0;
    const size_t own = order.size();
    order.insert(order.end(), sets.begin(), sets.end()); // last: only a cutscene's face shows them
    for (const std::string &file : order) {
        if (reload && (size_t)at == figures.size())
            figure_ready();
        const bool aside = (size_t)at >= own;
        step("Saving for later loads", at++, (LONG)order.size());
        std::wstring variant, source = source_of(file, aside ? unworn : redirects, variant);
        if (source.empty())
            continue;
        try {
            File f(open_unhooked(source, false));
            std::vector<ArcEntry> entries;
            uint64_t size = 0;
            if (!f.ok() || !read_table(f, entries, size))
                continue;
            const Wish *by = nullptr;
            std::map<size_t, TexturePaint> plan = plan_of(file, entries, aside ? hair : all, by);
            if (plan.empty())
                continue;
            for (const auto &p : plan) // a borrowed set's other wearers may read it with these colors on
                everPainted.insert(lower(entries[p.first].path));
            std::string identity = std::string(kRecolorVersion) + file_identity(source);
            std::wstring target = cache_folder() + L"\\" + wide(cache_name(file, identity, plan));
            if (cache_ready(target)) {
                touch(target);
            } else {
                std::string why;
                parts_making(by ? body_archive(by->character, by->costume) : file); // a borrowed set: for its borrower
                set_status("Recoloring " + file);
                if (!compose(source, entries, plan, target, why)) {
                    failed++;
                    log_line(("Parts: " + file + ": " + why).c_str());
                    continue;
                }
                made++;
            }
            (aside ? nextHair : next)[file] = Served{target, variant};
            inUse.insert(target);
        } catch (const std::exception &e) { // bad_alloc in a 32-bit game: skip this archive, keep the game running
            failed++;
            log_line(("Parts: " + file + ": " + e.what()).c_str());
        }
    }
    faces.wait();
    inUse.insert(facesInUse.begin(), facesInUse.end());
    const unsigned count = (unsigned)(next.size() + nextHair.size());
    locked([&] { return served.swap(next), servedHair.swap(nextHair), 0; });
    if (reload)
        figure_viewer_files_ready();
    char line[128];
    snprintf(line, sizeof line, "%u archives recolored (%u new)%s", count, made, failed ? ", some failed: see the log" : "");
    set_status(line);
}
// The cache tidied after a pass, `inUse` being its files; true: once more in two minutes (evict).
static bool tidy_cache(std::set<std::wstring> inUse) {
    for (const auto &c : live_worn()) // what the loaded models came from: another body shape is told apart by it
        for (const CostumeArchive &a : costume_archives(c.first, c.second))
            if (std::wstring was; archive_loaded_from(a.file, was) && !was.empty())
                inUse.insert(was);
    std::set<std::string> shuffled; // each mod drawn has files of its own: they are no older versions
    for (const auto &m : mod_choices())
        if (m.second == kModShuffle)
            for (const CostumeArchive &a : costume_archives(m.first >> 8, (uint8_t)(m.first & 0xff)))
                shuffled.insert(lower(a.file.substr(0, a.file.find('.'))));
    static bool clearing; // until nothing was left out for being just used: those files go in the pass two minutes later
    clearing = InterlockedExchange(&clearCache, 0) || clearing;
    const bool again = evict(inUse, clearing ? kCacheClearAll : locked([&] { return limitBytes; }), shuffled);
    clearing = clearing && again;
    return again;
}
// ---- Live: the look of the textures the players wear now, put into the loaded textures (live.cpp) ----
static std::string blinkCostume, blinkPath; // partsLock: a Tint list choice to blink
// A texture's file from the costume's archive as the game loads it (the mod's or the game's), painted as `paint` says.
// `keep`: through the cache of painted textures (not a blink's: its key does not name its lit color).
static bool texture_file(File &f, const ArcEntry &e, const TexturePaint *paint, std::vector<uint8_t> &out, bool keep = false) {
    if (paint && keep && paint->any())
        return painted_texture(f, e, *paint, out);
    std::vector<uint8_t> packed;
    if (!f.read(e.offset, e.packed, packed) || !zlib_inflate(packed.data(), packed.size(), e.size, out))
        return false;
    return !paint || paint_texture(out, *paint);
}
static const Wish *wish_of(const std::vector<Wish> &all, int character, uint8_t costume) {
    for (const Wish &w : all)
        if (w.character == character && w.costume == costume)
            return &w;
    return nullptr;
}
// Whether the costume's part data or tints name a texture (it can then be painted).
static bool paintable(const Wish *w, const std::string &worn) {
    if (!w || !w->paints)
        return false;
    const std::string path = outfit::texture_origin(worn);
    if (w->tints.count(lower(path)) || w->repaints.count(lower(path)))
        return true;
    for (size_t i = 0; w->defs && i < w->defs->size(); i++)
        for (const PartTexture &t : (*w->defs)[i].textures)
            if (lower(t.path) == lower(path))
                return true;
    for (size_t i = 0; w->legs && i < w->legs->textures.size(); i++)
        if (StockingMap map; stocking_map_of(*w->legs, i, path, false, map))
            return true;
    if (StockingMap map; w->legs && body_map_of(*w->legs, path, false, map))
        return true;
    return false;
}
// The textures by which `now` differs from `was` (the archive the game read), or false when more than textures differ
// (live.h texture_only); a model whose vertices alone moved (another body shape) counts as the same and goes into
// `moved` (its lower-case path). Remembered per pair of files as they are now (worker thread).
static bool mod_textures(const std::wstring &was, const std::wstring &now, std::set<std::string> &changed, std::set<std::string> *moved = nullptr) {
    struct Known {
        bool ok;
        std::set<std::string> changed, moved;
    };
    static std::map<std::string, Known> known;
    std::string key = file_identity(was) + "|" + file_identity(now);
    auto hit = known.find(key);
    if (hit != known.end()) {
        if (moved)
            *moved = hit->second.moved;
        return changed = hit->second.changed, hit->second.ok;
    }
    std::set<std::string> shaped;
    File a(open_unhooked(was, false)), b(open_unhooked(now, false));
    std::vector<ArcEntry> old, fresh;
    uint64_t size;
    bool ok = a.ok() && b.ok() && read_table(a, old, size) && read_table(b, fresh, size);
    ok = ok && texture_only(old, fresh, [&](size_t i, size_t j) {
        std::vector<uint8_t> x, y, ux, uy;
        if (old[i].size != fresh[j].size || !a.read(old[i].offset, old[i].packed, x) || !b.read(fresh[j].offset, fresh[j].packed, y))
            return false;
        if (x == y)
            return true;
        if (!zlib_inflate(x.data(), x.size(), old[i].size, ux) || !zlib_inflate(y.data(), y.size(), fresh[j].size, uy))
            return false;
        if (ux != uy && old[i].type == kModelType && outfit::vertices_only(ux, uy))
            return shaped.insert(lower(fresh[j].path)), true;
        return ux == uy;
    }, changed);
    if (!ok)
        changed.clear(), shaped.clear();
    known[key] = {ok, changed, shaped};
    if (moved)
        *moved = shaped;
    return ok;
}
static std::set<std::pair<int, uint8_t>> bodyWaits; // worker: the worn costumes whose body only shows at the next load
static void live_models(const std::vector<Wish> &all, const std::vector<std::pair<int, uint8_t>> &shown);
// Sends every texture of a worn costume whose wanted look is not the one its loaded object shows (live_send).
static void live_pass(const std::vector<Wish> &all) {
    std::vector<std::pair<int, uint8_t>> shown = live_worn();
    if (!live_ready() || shown.empty())
        return;
    // The chapter's own costume beside another of hers gives a cutscene only its hair, in the chosen one's color; alone it is
    // still what she wears, until the game loads the chosen one.
    std::set<std::pair<int, uint8_t>> aside;
    for (const auto &c : shown)
        if (unworn_in_campaign(c.first, c.second) && std::any_of(shown.begin(), shown.end(), [&](const auto &o) { return o.first == c.first && o.second != c.second; }))
            aside.insert(c);
    const auto worn = std::stable_partition(shown.begin(), shown.end(), [&](const auto &c) { return !aside.count(c); }); // what both load is the worn one's
    live_models(all, {shown.begin(), worn}); // before the painting, which takes longer
    auto waits = [&](const std::pair<int, uint8_t> &c) { // the next outfit's hair does not go with the clothes still worn, in a cutscene either
        return std::any_of(bodyWaits.begin(), bodyWaits.end(), [&](const auto &b) { return b == c || (b.first == c.first && aside.count(c)); });
    };
    const std::vector<Wish> hair = cutscene_hair();
    std::map<std::string, std::string> looks = live_shown();
    std::map<std::string, std::wstring> redirects = mod_redirects(), wear = wear_files();
    std::set<std::string> seen;
    std::map<int, std::string> chosen = mod_choices();
    struct Todo {
        std::pair<int, uint8_t> costume;
        std::wstring source;
        ArcEntry e;
        std::string want;
        TexturePaint p;
    };
    std::vector<Todo> todo; // found first, painted after: the panel shows how far
    for (size_t si = 0; si < shown.size(); si++)
        for (const CostumeArchive &a : costume_archives(shown[si].first, shown[si].second)) {
            if (waits(shown[si]))
                break;
            auto pick = chosen.find(shown[si].first << 8 | shown[si].second);
            const bool unworn = aside.count(shown[si]) > 0;
            std::wstring variant, source = source_of(a.file, unworn ? wear : redirects, variant), was;
            // another mod (or the game's own) chosen since the game read the archive: its textures go in at once when
            // nothing else differs; otherwise (or while shuffling: the files are the next draw's) it waits for a load
            std::set<std::string> swapped;
            if (archive_loaded_from(a.file, was)) {
                std::wstring none;
                was = was.empty() ? source_of(a.file, {}, none) : was;
                if (was != source && ((pick != chosen.end() && pick->second == kModShuffle) || !mod_textures(was, source, swapped)))
                    continue;
            }
            File f(source.empty() ? INVALID_HANDLE_VALUE : open_unhooked(source, false));
            std::vector<ArcEntry> entries;
            uint64_t size;
            if (!f.ok() || !read_table(f, entries, size))
                continue;
            const Wish *w = wish_of(unworn ? hair : all, shown[si].first, shown[si].second);
            for (const ArcEntry &e : entries) {
                std::string key = lower(e.path);
                if (e.type != kTexType || !seen.insert(key).second || live_painter(a.file, e.path, shown) != si)
                    continue;
                TexturePaint p;
                std::string want = w && paint_of(*w, e.path, p) ? p.key : std::string();
                bool fromMod = swapped.count(key) > 0; // the chosen mod's texture over the one the game read
                if (fromMod)
                    want = "mod " + utf8(source) + "|" + want;
                auto look = looks.find(key);
                if (live_send(want, look == looks.end() ? nullptr : &look->second, paintable(w, e.path) || everPainted.count(key) || fromMod))
                    todo.push_back(Todo{shown[si], source, e, want, p});
            }
        }
    unsigned sent = 0;
    for (size_t i = 0; i < todo.size(); i++) {
        const Todo &t = todo[i];
        step("Painting", (LONG)i, (LONG)todo.size());
        if (t.p.any()) // the mod's or the game's own texture put back is no work to wait for
            parts_making(body_archive(t.costume.first, t.costume.second));
        try {
            File f(open_unhooked(t.source, false));
            auto tex = std::make_shared<std::vector<uint8_t>>();
            if (!f.ok() || !texture_file(f, t.e, t.want.empty() ? nullptr : &t.p, *tex, true))
                continue;
            live_submit(LiveJob{t.e.path, t.want.empty() ? "as loaded" : "painted", t.want, tex, nullptr});
            everPainted.insert(lower(t.e.path)), sent++;
        } catch (const std::exception &x) {
            log_line(("Live: " + t.e.path + ": " + x.what()).c_str());
        }
    }
    if (sent) {
        char line[64];
        snprintf(line, sizeof line, "Live: %u textures sent", sent);
        log_line(line);
    }
}
// Sends each worn costume's body, head and hand models whose hidden or moved parts or shape are not the ones its loaded model shows: the
// model of the file the game would read now, with the wish's hidden maps drawn empty and its moved ones moved. Only where the game read that file,
// or one that differs in textures and vertex positions alone (another body shape; the head is tucked under the body, so
// it can move too). Another outfit or mod since: the next load.
static std::set<std::string> everHidden; // worker: lower-case model paths sent changed this session
static std::set<std::string> everShaped; // and with moved vertices
static void live_models(const std::vector<Wish> &all, const std::vector<std::pair<int, uint8_t>> &shown) {
    std::map<std::string, std::string> put = live_models_shown();
    std::map<std::string, std::wstring> redirects = mod_redirects();
    std::map<int, std::string> chosen = mod_choices();
    bodyWaits.clear();
    std::vector<std::pair<std::pair<int, uint8_t>, std::string>> archives; // costume, one of its archives, the body's first
    for (const auto &c : shown)
        for (const std::string &file : model_archives(c.first, c.second))
            archives.push_back({c, file});
    for (const auto &a : archives) {
        const auto &c = a.first;
        const std::string &file = a.second;
        const bool body = file == body_archive(c.first, c.second);
        if (!body && bodyWaits.count(c))
            continue; // the new clothes come with the next load, and what they hide on the head and the hands with them
        const Wish *w = wish_of(all, c.first, c.second);
        const outfit::Hidden maps = w && w->defs && w->skin ? hidden_of(*w, file == head_archive(c.first, c.second)) : outfit::Hidden();
        std::set<std::string> moved, other;
        const outfit::Places places = body && w && w->defs && w->skin ? w->places : outfit::Places();
        const std::string hidden = hidden_key(maps) + (places.empty() ? "" : "|") + places_key(places);
        const bool edits = !maps.empty() || !places.empty();
        std::wstring variant, source = source_of(file, redirects, variant), was;
        if (archive_loaded_from(file, was)) {
            was = was.empty() ? source_of(file, {}, variant) : was;
            auto pick = chosen.find(c.first << 8 | c.second); // while shuffling the file is the next draw's
            if (was != source && ((pick != chosen.end() && pick->second == kModShuffle) || !mod_textures(was, source, other, &moved))) {
                bodyWaits.insert(c);
                continue;
            }
        }
        File f(source.empty() ? INVALID_HANDLE_VALUE : open_unhooked(source, false));
        std::vector<ArcEntry> entries;
        uint64_t size;
        if (!f.ok() || !read_table(f, entries, size))
            continue;
        std::shared_ptr<const std::vector<uint8_t>> setMrl;
        for (size_t i = 0; i < entries.size(); i++) {
            std::string path = lower(entries[i].path), key = hidden + (moved.count(path) ? "|shape " + utf8(source) : "");
            auto shownKey = put.find(path);
            if (entries[i].type != kModelType || path.find("\\model\\pl") == std::string::npos ||
                (shownKey != put.end() ? shownKey->second == key : key.empty() && !everHidden.count(path)))
                continue;
            std::vector<uint8_t> packed, model, mrl;
            if (!f.read(entries[i].offset, entries[i].packed, packed) || !zlib_inflate(packed.data(), packed.size(), entries[i].size, model))
                continue;
            for (const ArcEntry &e : entries)
                if (edits && e.type == outfit::kMrlType && lower(e.path) == path && f.read(e.offset, e.packed, packed))
                    zlib_inflate(packed.data(), packed.size(), e.size, mrl);
            if (edits && mrl.size() <= 0x20) {
                setMrl = setMrl ? setMrl : set_mrl(c.first, c.second, entries);
                mrl = setMrl ? *setMrl : std::vector<uint8_t>();
            }
            outfit::Model m;
            const bool placed = !places.empty() && outfit::place_meshes(model, mrl, places) > 0; // before they are hidden
            if ((!maps.empty() && outfit::hide_meshes(model, mrl, maps) < 0) || !m.parse(model))
                continue;
            auto indices = std::make_shared<const std::vector<uint8_t>>(m.d.begin() + m.ib, m.d.begin() + m.ib + m.nidx * 2);
            uint32_t bytes = outfit::rd<uint32_t>(m.d, 0x18);
            std::shared_ptr<const std::vector<uint8_t>> positions; // only when a shape or a place is, or was, put in: hidden parts need none
            if ((moved.count(path) || placed || everShaped.count(path)) && (size_t)m.vb + bytes <= m.d.size())
                positions = std::make_shared<const std::vector<uint8_t>>(m.d.begin() + m.vb, m.d.begin() + m.vb + bytes), everShaped.insert(path);
            live_submit_model(LiveModelJob{entries[i].path, key, m.nverts, m.nidx, bytes, indices, positions});
            if (!key.empty())
                everHidden.insert(path);
        }
    }
}
static volatile LONG shapeChanged = 0;
void parts_shape_changed() {
    InterlockedExchange(&shapeChanged, 1);
    parts_changed();
}
void parts_live_wake() {
    if (wake)
        SetEvent(wake);
}
void parts_blink(int character, uint8_t costume, const std::string &path) {
    locked([&] { return blinkCostume = std::to_string(character << 8 | costume), blinkPath = path, 0; });
    if (wake)
        SetEvent(wake);
}
// A Tint list choice: the texture as it looks now and a lit (magenta) look of it, for live.cpp to alternate.
static void blink_pass(const std::vector<Wish> &all) {
    std::string costume, path;
    locked([&] { return costume.swap(blinkCostume), path.swap(blinkPath), 0; });
    if (path.empty() || !live_ready())
        return;
    int id = atoi(costume.c_str());
    std::map<std::string, std::wstring> redirects = mod_redirects();
    for (const CostumeArchive &a : costume_archives(id >> 8, (uint8_t)(id & 0xff))) {
        std::wstring variant, source = source_of(a.file, redirects, variant);
        File f(source.empty() ? INVALID_HANDLE_VALUE : open_unhooked(source, false));
        std::vector<ArcEntry> entries;
        uint64_t size;
        if (!f.ok() || !read_table(f, entries, size))
            continue;
        for (const ArcEntry &e : entries)
            if (e.type == kTexType && lower(outfit::texture_origin(e.path)) == lower(path)) {
                const Wish *w = wish_of(all, id >> 8, (uint8_t)(id & 0xff));
                TexturePaint p, lit;
                bool want = w && paint_of(*w, e.path, p);
                lit = want ? p : TexturePaint();
                lit.tinted = true, lit.tint[0] = 3, lit.tint[1] = 0.3f, lit.tint[2] = 3; // RE5's blink color
                auto now = std::make_shared<std::vector<uint8_t>>(), bright = std::make_shared<std::vector<uint8_t>>();
                if (texture_file(f, e, want ? &p : nullptr, *now) && texture_file(f, e, &lit, *bright))
                    live_blink(LiveJob{e.path, "blink", "", now, bright});
                return;
            }
    }
}

static DWORD WINAPI worker(void *) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::set<std::wstring> inUse; // the last full pass's files
    bool untidy = false;
    for (;;) {
        if (WaitForSingleObject(wake, untidy ? 125000 : INFINITE) == WAIT_TIMEOUT) {
            untidy = tidy_cache(inUse);
            continue;
        }
        if (!fullPass)
            Sleep(400); // a load: its textures come one after another
        LONG last = asked - 1;
        for (int i = 0; fullPass && i < 8 && last != asked; i++) // a burst of changes is composed once, 150 ms after the last
            last = asked, Sleep(150);
        ResetEvent(wake);
        LONG now = asked;
        bool full = InterlockedExchange(&fullPass, 0) != 0; // not for a blink or a load: the archives are as they were
        bool reload = full && figure_viewer_take_reload(), shape = InterlockedExchange(&shapeChanged, 0) != 0;
        try {
            if (full)
                inUse.clear(), step("Preparing", 0, 0), outfit_pass(inUse); // first: a new body shape shows from its composed file
            std::vector<Wish> all = wishes();
            blink_pass(all);
            if (!reload || figure_open() < 0) // else the new look (another mod's stockings) would go on the model about to be replaced
                live_pass(all); // first: the change shows at once; the archives below keep it for the next load
        } catch (const std::exception &e) {
            log_line((std::string("Live: ") + e.what()).c_str());
        }
        if (full)
            run_pass(inUse, reload || (shape && !bodyWaits.empty() && figure_open() >= 0));
        InterlockedExchange(&making, -1), InterlockedExchange(&handled, now); // all is made: nobody waits for the tidying
        if (full)
            untidy = tidy_cache(inUse);
    }
}
void parts_start() {
    CreateDirectoryW((game_folder() + L"Wardrobe").c_str(), nullptr);
    CreateDirectoryW(cache_folder().c_str(), nullptr);
    load_part_data(); // before the panel or the worker read it; never changed after
    wake = CreateEventW(nullptr, TRUE, TRUE, nullptr);
    workerThread = wake ? CreateThread(nullptr, 0, worker, nullptr, 0, nullptr) : nullptr;
    if (!workerThread)
        set_status("could not start; parts disabled");
}

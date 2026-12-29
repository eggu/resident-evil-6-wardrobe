// Costume mods: every folder below Wardrobe\_mods that holds player costume archives is a variant. When the game opens
// nativePC\arc\DX9\<costume archive> and a variant is selected for that costume, CreateFile gets the variant's file
// instead; the game's own files are never changed. A change shows the next time the game loads the costume. A
// recolored copy of the archive (parts.cpp) is served before either.
#include "wardrobe.h"
#include "shader_pack.h"
#include "shader_merge.h"
#include "archive_files.h"
#include "tints.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <mutex>
#include "MinHook.h"

static CRITICAL_SECTION modLock; // variants, redirects, loads
static std::vector<Variant> variants;
static std::map<std::string, std::wstring> redirects;
static std::deque<std::string> loads;
static CostumeLoads costumeLoads;              // modLock: how often each costume came on (character << 8 | costume)
static std::map<int, std::string> draws;      // modLock: the mod drawn per shuffled costume
static std::map<std::string, std::wstring> loadedFrom; // modLock: costume archive -> the file it was last served from (empty: the game's)
static std::map<int, std::string> loadedMod;   // modLock: costume -> the mod it wore when its body was last opened
static std::atomic<DWORD> lastOpen{0};        // tick of the last costume archive opened

std::string utf8(const std::wstring &w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
std::wstring mods_folder() { return game_folder() + L"Wardrobe\\_mods"; }

// Depth-first walk; a folder's own archives form one variant named by its path below _mods, or by the Fluffy Mod
// Manager option it is in (the nearest modinfo.ini's name). A mod folder (below _mods) that dresses more than
// kModWideCostumes costumes is a game-wide pack and is left out.
static std::string read_small(const std::wstring &path) {
    File f(open_unhooked(path, false));
    std::vector<uint8_t> b;
    LARGE_INTEGER size;
    if (!f.ok() || !GetFileSizeEx(f.h, &size) || size.QuadPart > 65536 || !f.read(0, (size_t)size.QuadPart, b))
        return {};
    return std::string(b.begin(), b.end());
}
static void read_modinfo(const std::wstring &file, Variant &v, std::string &option, ModAbout &about) {
    const std::string text = read_small(file), named = modinfo_name(text);
    option = named.empty() ? option : named;
    about = {modinfo_value(text, "author"), modinfo_version(modinfo_value(text, "version")), modinfo_value(text, "description")};
    v.wears = modinfo_value(text, "wears");
    v.stockings = lower(modinfo_value(text, "stockings")) == "yes";
    v.look = modinfo_value(text, "stocking");
    v.body = lower(modinfo_value(text, "body"));
    v.tuckHair = lower(modinfo_value(text, "tuckhair")) == "yes";
    v.figure = modinfo_value(text, "figure");
    v.hair = modinfo_value(text, "hair");
    bool on;
    float rgb[3], color[3], brightness;
    if (!v.hair.empty() && !part_state_parse(("on " + v.hair).c_str(), on, rgb))
        log_line(("Hair= is not a color like 27,28,34 in " + utf8(file)).c_str()), v.hair.clear();
    const std::string wet = modinfo_value(text, "wetness");
    v.wet = percent_value(wet);
    if (v.wet < 0 && !wet.empty())
        log_line(("Wetness= is not a number from 0 to 100 in " + utf8(file)).c_str());
    for (const auto &r : modinfo_rows(text)) {
        const bool part = lower(r.first.substr(0, 5)) == "part.", tint = lower(r.first.substr(0, 5)) == "tint.";
        if ((part && part_state_parse(r.second.c_str(), on, rgb)) || (tint && tint_controls_parse(r.second, color, brightness, rgb)))
            (part ? v.parts : v.tints).emplace_back(r.first.substr(5), r.second);
        else if (part || tint)
            log_line((r.first + "= is not as a preset has it in " + utf8(file)).c_str());
    }
}
static void scan_folder(const std::wstring &folder, const std::wstring &relative, std::vector<Variant> &out, int depth, std::string option = {}, ModAbout about = {}) {
    if (depth > 8)
        return;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE)
        return;
    Variant v{variant_name(utf8(relative)), {}};
    std::vector<std::wstring> subfolders;
    do {
        std::wstring name = f.cFileName;
        if (name == L"." || name == L"..")
            continue;
        if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            subfolders.push_back(name);
        else if (parse_archive(utf8(name)).character >= 0)
            v.files[lower(utf8(name))] = folder + L"\\" + name;
        else if (lower(utf8(name)) == "modinfo.ini")
            read_modinfo(folder + L"\\" + name, v, option, about);
    } while (FindNextFileW(h, &f));
    FindClose(h);
    if (!v.files.empty()) {
        std::string folderName = v.name;
        v.folder = folderName, v.name = option.empty() ? folderName : option, v.about = about;
        for (const Variant &o : out)
            if (o.name == v.name) {
                v.name += " (" + folderName + ")";
                break;
            }
        out.push_back(v);
    }
    for (const std::wstring &s : subfolders) {
        std::vector<Variant> sub;
        scan_folder(folder + L"\\" + s, relative.empty() ? s : relative + L"\\" + s, sub, depth + 1, option, about);
        size_t dressed = costumes_dressed(sub);
        if (depth == 0 && dressed > kModWideCostumes) {
            log_line(("Mods: " + utf8(s) + " left out: a game-wide pack (" + std::to_string(dressed) + " costumes); install it as its readme says").c_str());
            continue;
        }
        for (Variant &x : sub) {
            for (const Variant &o : out)
                if (o.name == x.name) {
                    x.name += " (" + utf8(s) + ")";
                    break;
                }
            out.push_back(x);
        }
    }
}
void rebuild_redirects() {
    std::map<int, std::string> selection = mod_selection();
    EnterCriticalSection(&modLock);
    redirects = build_redirects(variants, selection);
    size_t n = redirects.size();
    LeaveCriticalSection(&modLock);
    char line[64];
    snprintf(line, sizeof line, "%u archives redirected", (unsigned)n);
    log_line(line);
    parts_changed(); // recolored copies follow the selected variant
}
bool archive_loaded_from(const std::string &file, std::wstring &variant) {
    EnterCriticalSection(&modLock);
    auto it = loadedFrom.find(file);
    bool known = it != loadedFrom.end();
    variant = known ? it->second : std::wstring();
    LeaveCriticalSection(&modLock);
    return known;
}
// What redirect_for would serve now against what the game holds. Colors (parts_serve) do not count: they are painted on
// the textures in memory. The worn costume's accessory
// head follows the head opened before it (story_face_serve): the others tell.
bool archive_changed(const std::string &file) {
    const ArchiveName a = parse_archive(file);
    std::wstring was, now;
    if (a.character < 0 || a.character >= kCharacters || !archive_loaded_from(file, was))
        return false;
    const bool unworn = unworn_in_campaign(a.character, a.costume);
    if (!unworn && file.compare(5, 6, "achead") == 0)
        return false;
    if (!unworn) {
        EnterCriticalSection(&modLock);
        auto hit = redirects.find(file);
        now = hit == redirects.end() ? std::wstring() : hit->second;
        LeaveCriticalSection(&modLock);
    }
    std::wstring composed = unworn ? stage_head_serve(file) : outfit_serve(file, now);
    if (composed.empty())
        composed = wear_serve(file);
    if (composed.empty() && a.costume < 0) // a mod's texture set goes with the body it came with (lastCostumeFolder): the body tells
        return was.compare(0, cache_folder().size(), cache_folder()) == 0;
    return was != (composed.empty() ? now : composed);
}
// Helena's costume with Deborah counts for the one it shows too, whose shuffle it wears.
static void costume_came(int character, uint8_t costume, void (CostumeLoads::*how)(int)) {
    const uint8_t shown = shown_costume(character, costume); // takes modLock itself
    EnterCriticalSection(&modLock);
    (costumeLoads.*how)(character << 8 | costume);
    if (shown != costume)
        (costumeLoads.*how)(character << 8 | shown);
    LeaveCriticalSection(&modLock);
}
void costume_made(int character, uint8_t costume) { costume_came(character, costume, &CostumeLoads::made); }
unsigned costume_loads(int character, uint8_t costume) {
    EnterCriticalSection(&modLock);
    const unsigned n = costumeLoads.of(character << 8 | costume);
    LeaveCriticalSection(&modLock);
    return n;
}
bool archives_quiet(unsigned ms) { return GetTickCount() - lastOpen > ms; }
// The selected variants' files, with a composed outfit (outfit.cpp) in place of the body archive it replaces.
std::map<std::string, std::wstring> mod_redirects() {
    EnterCriticalSection(&modLock);
    std::map<std::string, std::wstring> out = redirects;
    LeaveCriticalSection(&modLock);
    for (const auto &kv : outfit_files())
        out[kv.first] = kv.second;
    for (const auto &kv : wear_files())
        out[kv.first] = kv.second;
    return out;
}
static std::wstring shaders_folder();
static void scan_shaders();
static std::atomic<bool> poolChanged{true}; // the mods or the shuffles' ticks: what is drawn may be gone from its shuffle
void scan_mods() {
    CreateDirectoryW((game_folder() + L"Wardrobe").c_str(), nullptr);
    CreateDirectoryW(mods_folder().c_str(), nullptr);
    CreateDirectoryW(shaders_folder().c_str(), nullptr);
    scan_shaders();
    std::vector<Variant> found;
    scan_folder(mods_folder(), L"", found, 0);
    bool renamed = false; // a selection kept by folder name before the mod's option name was read
    for (const auto &row : mod_choices())
        for (const Variant &v : found)
            if (row.second == v.folder && v.name != v.folder && std::none_of(found.begin(), found.end(), [&](const Variant &o) { return o.name == row.second; }))
                set_mod_selection(row.first >> 8, row.first & 0xff, v.name), renamed = true;
    if (renamed)
        save_settings();
    EnterCriticalSection(&modLock);
    variants.swap(found);
    size_t n = variants.size();
    LeaveCriticalSection(&modLock);
    poolChanged = true;
    char line[64];
    snprintf(line, sizeof line, "%u mod variants found", (unsigned)n);
    log_line(line);
    rebuild_redirects();
}
std::string look_tag(int character, uint8_t costume) {
    std::map<int, std::string> worn = mod_selection();
    auto it = worn.find(character << 8 | costume);
    if (it != worn.end())
        return " @ " + it->second;
    int donor;
    uint8_t donorCostume;
    std::string mod; // a mod worn as an outfit: only one with parts of its own, the others keep the costume's sections
    return outfit_choice(character, costume, donor, donorCostume, &mod) && !mod.empty() && mod_brings_parts(character, costume) ? " @ " + mod : std::string();
}
// The entries the costume's shuffle does not draw: [Shuffle off] "Helena.Usa|<mod>=1" leaves one out.
static std::string shuffle_key(int c, uint8_t id, const std::string &name) {
    const CostumeInfo *info = find_costume(c, id);
    return std::string(kCharacterInfo[c].key) + "." + (info ? info->suffix : "") + "|" + name;
}
std::set<std::string> shuffle_left_out(int c, uint8_t id) {
    const std::string mine = shuffle_key(c, id, "");
    std::set<std::string> out;
    for (const auto &r : ini_rows("Shuffle off"))
        if (r.first.compare(0, mine.size(), mine) == 0 && !r.second.empty())
            out.insert(r.first.substr(mine.size()));
    return out;
}
void set_in_shuffle(int c, uint8_t id, const std::vector<std::string> &entries, bool on) {
    const std::string one = "1";
    for (const std::string &e : entries)
        ini_put("Shuffle off", shuffle_key(c, id, e), on ? nullptr : &one);
    save_settings();
    poolChanged = true;
}
// What the costume's shuffle draws from: "original", the mods for the costume, and what it can wear as an outfit (other
// costumes' mods, the game's costumes), less those left out.
static std::vector<std::string> shuffle_pool(int c, uint8_t id) {
    std::vector<std::string> out{kModOriginal};
    for (const Variant &v : mod_variants())
        if (variant_covers(v, c, id))
            out.push_back(v.name);
    for (const ModDonor &d : outfit_mod_donors(c, id))
        out.push_back(kShuffleOutfit + outfit_value(d.character, d.costume, d.mod));
    for (const auto &d : outfit_donors(c, id))
        out.push_back(kShuffleOutfit + outfit_value(d.first, d.second, ""));
    const std::set<std::string> left = shuffle_left_out(c, id);
    out.erase(std::remove_if(out.begin(), out.end(), [&](const std::string &e) { return left.count(e) > 0; }), out.end());
    return out;
}
std::map<int, std::string> mod_draws() {
    EnterCriticalSection(&modLock);
    std::map<int, std::string> out = draws;
    LeaveCriticalSection(&modLock);
    return out;
}
// The mod whose clothes a costume wears now: the one chosen, but while its mod or its preset is shuffled that is the next load's.
std::string shown_mod(int character, uint8_t costume) {
    const std::map<int, std::string> choices = mod_choices();
    auto it = choices.find(character << 8 | costume);
    if ((it != choices.end() && it->second == kModShuffle) || preset_shuffled(character, costume)) {
        EnterCriticalSection(&modLock);
        auto was = loadedMod.find(character << 8 | costume);
        const bool known = was != loadedMod.end();
        const std::string mod = known ? was->second : std::string();
        LeaveCriticalSection(&modLock);
        if (known)
            return mod;
    }
    return seen_mod(character, costume);
}
// "(shuffle)": a costume set to it wears what is drawn now, and after every load of it (CostumeLoads) another one, drawn once no costume archive was opened for a few seconds so that one load never mixes two mods.
// The draw shows at the next load, with its outfit and recolors made in between. An open figure is not loaded again for
// it: that load would draw again.
void mods_frame() {
    static unsigned frame;
    static std::map<int, unsigned> seen; // costume -> its loads at the last draw
    if (++frame % 15)
        return;
    if (frame == 15)
        srand(GetTickCount()); // rand() is per thread here: seeded on the render thread that draws
    const std::map<int, std::string> choices = mod_choices();
    std::map<int, std::string> drawnNow;
    EnterCriticalSection(&modLock);
    for (const auto &d : draws) // a shuffle ended: it draws anew when it is chosen again
        if (auto is = choices.find(d.first); is != choices.end() && is->second == kModShuffle)
            drawnNow.insert(d);
    draws = drawnNow;
    LeaveCriticalSection(&modLock);
    if (std::none_of(choices.begin(), choices.end(), [](const auto &row) { return row.second == kModShuffle; }))
        return;
    const bool quiet = archives_quiet(3000), pool = poolChanged.exchange(false);
    bool changed = false;
    for (const auto &row : choices) {
        if (row.second != kModShuffle)
            continue;
        int c = row.first >> 8;
        uint8_t id = row.first & 0xff;
        const unsigned now = costume_loads(c, id);
        const std::string key = outfit_format(c, id), outfit = ini_get("Outfit", key); // also the last game's draw
        const std::string drawn = outfit.empty() ? drawnNow[row.first] : kShuffleOutfit + outfit;
        const bool due = drawn.empty() || (quiet && seen[row.first] != now);
        if (!due && !pool)
            continue;
        std::vector<std::string> list = shuffle_pool(c, id);
        auto at = std::find(list.begin(), list.end(), drawn);
        if (at == list.end() || due) { // not there: left the folder (Rescan) or the shuffle, another is drawn at once
            if (at != list.end())
                list.erase(at);
            seen[row.first] = now;
            if (list.empty()) // one left: it stays
                continue;
            const std::string next = list[(unsigned)rand() % list.size()], worn = shuffle_outfit(next) ? next.substr(strlen(kShuffleOutfit)) : "";
            dress_legs(c, id, worn.empty() ? next : outfit_mod_of(worn));
            ini_put("Outfit", key, worn.empty() ? nullptr : &worn);
            EnterCriticalSection(&modLock);
            draws[row.first] = worn.empty() ? next : kModOriginal;
            LeaveCriticalSection(&modLock);
            log_line(("Shuffle: " + std::string(kCharacterInfo[c].key) + " " + costume_label(c, id) + " <- " + (worn.empty() ? next : worn)).c_str());
            changed = true;
        }
    }
    if (changed) {
        save_settings();
        rebuild_redirects();
    }
}
Variant mod_variant(const std::string &name) {
    EnterCriticalSection(&modLock);
    auto it = std::find_if(variants.begin(), variants.end(), [&](const Variant &v) { return v.name == name; });
    Variant out = it == variants.end() ? Variant() : *it;
    LeaveCriticalSection(&modLock);
    return out;
}
std::vector<Variant> mod_variants() {
    EnterCriticalSection(&modLock);
    std::vector<Variant> out = variants;
    LeaveCriticalSection(&modLock);
    return out;
}
std::vector<std::string> recent_loads() {
    EnterCriticalSection(&modLock);
    std::vector<std::string> out(loads.begin(), loads.end());
    LeaveCriticalSection(&modLock);
    return out;
}

// The file to serve for a path the game opens (a recolored copy, a variant's file), or empty. Logs every costume
// archive the game opens. Only lookups: the copies are made by the parts worker.
// Stage shader packages (nativePC\sa\DX9\S0400.arc, rShaderPackage) hold only the shaders of the stage's own
// costumes, so another costume draws black. Fuller packages (as in the Ultimate Shader Pack) placed in
// Wardrobe\_shaders are served instead: lower-case file name -> path, read at the mods scan.
static std::map<std::string, std::wstring> shaderPackages; // modLock
static std::atomic<int> shadersMissing{kStagePackageCount};
bool story_shaders_ready() { return shadersMissing == 0 || shaders_approx(); } // approx: shader_synth.cpp and fallback_tone.cpp stand in
int story_shaders_missing() { return shadersMissing; }
static std::wstring shaders_folder() { return game_folder() + L"Wardrobe\\_shaders"; }
static std::wstring game_package(const char *name) { return game_folder() + L"nativePC\\sa\\DX9\\" + wide(name); }
static long long game_package_size(const char *name) { // -1: missing
    WIN32_FILE_ATTRIBUTE_DATA a;
    return GetFileAttributesExW(game_package(name).c_str(), GetFileExInfoStandard, &a) ? (long long)a.nFileSizeLow : -1;
}
static void scan_shaders() {
    std::map<std::string, std::wstring> found;
    WIN32_FIND_DATAW f;
    HANDLE h = FindFirstFileW((shaders_folder() + L"\\*.arc").c_str(), &f);
    if (h != INVALID_HANDLE_VALUE) {
        do
            found[lower(utf8(f.cFileName))] = shaders_folder() + L"\\" + f.cFileName;
        while (FindNextFileW(h, &f));
        FindClose(h);
    }
    std::vector<std::string> missing = stages_without_full_shaders(
        [&](const char *name) { return found.count(lower(name)) > 0; },
        game_package_size);
    EnterCriticalSection(&modLock);
    shaderPackages.swap(found);
    size_t n = shaderPackages.size();
    LeaveCriticalSection(&modLock);
    shadersMissing = (int)missing.size();
    char line[160];
    snprintf(line, sizeof line, "%u shader packages in Wardrobe\\_shaders; %d stages without full shaders%s%s", (unsigned)n,
             shadersMissing.load(), missing.empty() ? "" : " (first ", missing.empty() ? "" : (missing[0] + ")").c_str());
    log_line(line);
}

static bool read_package(File &f, std::vector<ArcEntry> &entries, spk::Bytes &out) {
    uint64_t size;
    std::vector<uint8_t> packed;
    return f.ok() && read_table(f, entries, size) && entries.size() == 1 && f.read(entries[0].offset, entries[0].packed, packed) &&
           zlib_inflate(packed.data(), packed.size(), entries[0].size, out);
}
// The package of a thin stage (shader_pack.h) with the donor's shaders after its own, from the game's own two files into Wardrobe\_cache when the
// game first opens it (some 50 ms). Empty: the game's own is opened, as for any other stage. Never a file that does not read: the game stops at one.
static std::wstring filled_package(const std::string &file) {
    const char *stage = thin_stage(file, game_package_size);
    if (!stage)
        return {};
    static std::mutex making;
    std::lock_guard<std::mutex> guard(making);
    const std::wstring own = game_package(stage), donor = game_package(kDonorStage);
    uint32_t h = 2166136261u;
    for (unsigned char c : "s1|" + file_identity(own) + "|" + file_identity(donor))
        h = (h ^ c) * 16777619u;
    char hex[16];
    snprintf(hex, sizeof hex, "%08x", h);
    const std::wstring target = cache_folder() + L"\\" + wide(file.substr(0, file.size() - 4) + ".more." + hex + ".arc"), tmp = target + L".tmp";
    std::vector<ArcEntry> entries, other;
    const bool made = [&] {
        uint64_t size;
        File f(open_unhooked(target, false));
        return f.ok() && read_table(f, entries, size);
    }();
    if (made)
        return touch(target), target;
    spk::Bytes a, b;
    File in(open_unhooked(own, false)), from(open_unhooked(donor, false));
    if (!read_package(from, other, b) || !read_package(in, entries, a) || (a = spk::merged(a, b)).empty())
        return log_line(("Shader package " + file + ": the game's own (it could not be joined with another)").c_str()), std::wstring();
    bool okay;
    {
        File out(open_unhooked(tmp, true));
        okay = out.ok() && arc_rebuild(
                               entries, {{0, ArcReplacement{zlib_stored(a.data(), a.size()), a.size()}}},
                               [&](size_t at, size_t n, std::vector<uint8_t> &o) { return in.read(at, n, o); }, [&](const uint8_t *p, size_t n) { return out.write(p, n); }) &&
               FlushFileBuffers(out.h); // on the disk before it has its name: a power cut leaves no file of zeros that would be served from then on
    }
    if (okay && MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
        return target;
    DeleteFileW(tmp.c_str());
    return log_line(("Shader package " + file + ": the game's own (the cache file could not be written)").c_str()), std::wstring();
}
// Helena's chosen outfit with Deborah on her back takes seconds to make: only where Deborah comes, from two stages before
// hers (2-4, deborah_stage) until another stage or a figure opens, or something is chosen in the menus (deborah_left). A
// stage's package opens before its costumes.
static std::atomic<bool> deborahNear{false}, deborahLate{false};
bool deborah_near() { return deborahNear; }
void deborah_left() { // a stage being loaded has no players yet either: its costumes were just opened
    if (deborahNear && !players_in_play() && archives_quiet(10000))
        deborahNear = false;
}
static void deborah_comes() {
    if (!deborahNear.exchange(true) && shown_costume(1, 0x02) != 0x02)
        parts_ask();
}
static void stage_opening(const std::string &package) {
    const int has = deborah_stage(package);
    if (has > 0)
        deborah_comes();
    else if (!has)
        deborahNear = false;
}
// A game continued right at 2-6, or an outfit chosen a moment before: the game's loader waits for it. False: not in time, all
// of this load's costume with Deborah is the game's (the outfit's hands, or their materials in the sets it borrows, do not go with that body).
static bool deborah_ready(const std::string &file) {
    const ArchiveName a = archive_owner(file);
    const bool hers = a.costume >= 0 && carries_deborah(a.character, (uint8_t)a.costume);
    if (hers && file == body_archive(a.character, (uint8_t)a.costume)) {
        deborah_comes();
        deborahLate = shown_costume(a.character, (uint8_t)a.costume) != a.costume && !parts_wait(20000);
    }
    return !deborahLate || !(hers || (carrying_deborah(1) && borrows_hands(1, 0x02, file)));
}
static std::wstring shader_package_for(const std::string &path) {
    std::string low = lower(path);
    size_t at = low.find("\\sa\\dx9\\");
    if (at == std::string::npos || low.find("wardrobe") != std::string::npos)
        return {};
    std::string file = low.substr(at + 8);
    stage_opening(file);
    EnterCriticalSection(&modLock);
    auto hit = shaderPackages.find(file);
    std::wstring target = hit == shaderPackages.end() ? std::wstring() : hit->second;
    LeaveCriticalSection(&modLock);
    if (!target.empty())
        return log_line(("Shader package " + file + " <- Wardrobe\\_shaders").c_str()), target;
    try {
        target = filled_package(file);
    } catch (const std::exception &) { // no memory: the game's own
        target.clear();
    }
    if (!target.empty())
        log_line(("Shader package " + file + " <- Wardrobe\\_cache (with the shaders of " + kDonorStage + ")").c_str());
    else if (developer_mode())
        log_line(("Shader package " + file + " (game)").c_str());
    return target;
}

// A figure archive (nativePC\arc\DX9\figNN.arc) composed for another costume (figures.cpp), or empty.
static std::wstring figure_for(const std::string &path) {
    std::string low = lower(path);
    size_t slash = low.find_last_of("\\/");
    std::string file = slash == std::string::npos ? low : low.substr(slash + 1);
    if (low.find("nativepc") == std::string::npos || file.size() != 9 || file.compare(0, 3, "fig") || !isdigit((unsigned char)file[3]) ||
        !isdigit((unsigned char)file[4]) || file.compare(5, 4, ".arc"))
        return {};
    deborahNear = false;
    std::wstring target = figure_serve(file);
    if (!target.empty())
        log_line(("Figure " + file + " <- " + utf8(target.substr(cache_folder().size() + 1))).c_str());
    return target;
}
// A menu archive (menujake.arc: the campaign select's pair) brings its own body models, then opens their texture sets
// by the usual name; a mod's or an outfit's set there put other materials on them (checkerboard, or a fatal "Failed
// open file" for a donor texture only its body archive has). Sets opened after a menu archive and before any costume
// archive are the game's.
static std::atomic<bool> menuSets{false};
static bool texture_set(const std::string &file) { return file.compare(0, 6, "upltex") == 0; }
// The folder of the mod a character's last costume archive came from (empty: the game's). A mod's uPlTex sets are
// shared by the character's costumes: served under its own body only, or a game body gets the mod's materials
// (checkerboard: Sherry Europe from the game with the Requiem mod chosen for Asia and Snow). Under modLock.
// ponytail: a mod keeping its uPlTex sets in another folder than its bodies loses them; compare variant names if one does.
static std::wstring lastCostumeFolder[kCharacters];
static std::wstring folder_of(const std::wstring &path) { return path.substr(0, path.find_last_of(L"\\/") + 1); }
// A texture set that only the chapter's own costume uses, while another is worn (unworn_in_campaign): a cutscene's face takes its hair from it.
static bool set_unworn(int character, const std::string &file) {
    if (character < 0 || character >= kCharacters || !texture_set(file))
        return false;
    bool unworn = false;
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++) {
        const uint8_t id = kCharacterInfo[character].costumes[i].id;
        for (const CostumeArchive &a : costume_archives(character, id))
            if (a.file == file && id == story_choice(character))
                return false;
            else if (a.file == file)
                unworn = unworn || unworn_in_campaign(character, id);
    }
    return unworn;
}
static std::wstring redirect_for(const std::string &path) {
    if (std::wstring shader = shader_package_for(path); !shader.empty())
        return shader;
    if (std::wstring figure = figure_for(path); !figure.empty())
        return figure;
    std::string file = game_archive(path);
    if (file.empty()) {
        if (developer_mode()) { // which menu archive loads when (MenuLeon/Chris/Jake/Ada carry the campaign pair's models)
            std::string low = lower(path);
            size_t slash = low.find_last_of("\\/");
            std::string name = slash == std::string::npos ? low : low.substr(slash + 1);
            if (name.compare(0, 4, "menu") == 0)
                log_line(("Open " + name + " (menu)").c_str());
        }
        std::string low = lower(path);
        size_t slash = low.find_last_of("\\/");
        if (low.compare(slash == std::string::npos ? 0 : slash + 1, 4, "menu") == 0)
            menuSets = true;
        return {};
    }
    if (!texture_set(file))
        menuSets = false;
    else if (menuSets) {
        if (developer_mode())
            log_line(("Open " + file + " (game: a menu's)").c_str());
        return {};
    }
    const bool ready = deborah_ready(file); // may wait: no lock held
    EnterCriticalSection(&modLock);
    auto hit = redirects.find(file);
    std::wstring variant = hit == redirects.end() ? std::wstring() : hit->second;
    ArchiveName a = parse_archive(file);
    // The chapter's own costume while another is worn: its mod's or outfit's head came on the worn costume in cutscenes.
    const bool unworn = unworn_in_campaign(a.character, a.costume);
    if (unworn)
        variant.clear();
    const std::wstring modFile = variant;
    if (a.character >= 0 && a.character < kCharacters) {
        std::string name = lower(kCharacterInfo[a.character].name);
        if (a.costume >= 0 && file.compare(5, name.size(), name) == 0) // the body, not a head or a hand
            lastCostumeFolder[a.character] = variant.empty() ? std::wstring() : folder_of(variant);
        else if (a.costume < 0 && !variant.empty() && folder_of(variant) != lastCostumeFolder[a.character])
            variant.clear();
    }
    LeaveCriticalSection(&modLock);
    std::wstring outfit = unworn || !ready ? std::wstring() : outfit_serve(file, modFile);
    note_head_open(file, !outfit.empty());
    if (outfit.empty())
        outfit = figure_face_serve(file);
    if (outfit.empty())
        outfit = unworn ? stage_head_serve(file) : story_face_serve(file); // cutscene heads (figures.cpp)
    if (outfit.empty())
        outfit = wear_serve(file); // a chosen state of wear (never with a mod or an outfit on that costume)
    if (!outfit.empty()) // another costume's body, before a mod
        variant = outfit;
    // the unworn costume's own colors (its outfit's hair) are not for the face of the one worn, whose hair color it gets
    std::wstring target = unworn ? std::wstring() : set_unworn(a.character, file) ? hair_serve(file, variant) : parts_serve(file, variant);
    std::string from = variant.empty() ? "" : !outfit.empty() ? " <- " + utf8(outfit.substr(cache_folder().size() + 1)) : " <- " + utf8(variant.substr(mods_folder().size() + 1));
    std::string entry = file + from +
                        (!target.empty() ? " (recolored)" : variant.empty() ? " (game)" : "");
    target = target.empty() ? variant : target;
    lastOpen = GetTickCount();
    const bool body = a.costume >= 0 && file == body_archive(a.character, (uint8_t)a.costume);
    const std::string mod = body ? seen_mod(a.character, (uint8_t)a.costume) : std::string();
    if (body)
        costume_came(a.character, (uint8_t)a.costume, &CostumeLoads::open);
    EnterCriticalSection(&modLock);
    if (body)
        loadedMod[a.character << 8 | a.costume] = mod;
    loadedFrom[file] = variant;
    loads.push_front(entry);
    if (loads.size() > 12)
        loads.pop_back();
    LeaveCriticalSection(&modLock);
    if (body)
        wet_changed(); // after loadedMod, which it is read from
    if (developer_mode())
        log_line(("Open " + entry).c_str());
    return target;
}

typedef HANDLE(WINAPI *CreateFileAFn)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
typedef HANDLE(WINAPI *CreateFileWFn)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
static CreateFileAFn originalCreateFileA;
static CreateFileWFn originalCreateFileW;
// Cheap filter before any conversion: CreateFile is a hot path.
template <typename C> static bool maybe_archive(const C *path) {
    size_t n = 0;
    while (path[n])
        n++;
    return n > 4 && path[n - 4] == '.' && (path[n - 3] | 0x20) == 'a' && (path[n - 2] | 0x20) == 'r' && (path[n - 1] | 0x20) == 'c';
}
static std::wstring from_acp(LPCSTR path) {
    int n = MultiByteToWideChar(CP_ACP, 0, path, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_ACP, 0, path, -1, &w[0], n);
    return w;
}
// The file to open in the place of `path` (empty: itself); the game's code hears of it first.
static std::wstring open_archive(const std::wstring &path) {
    const std::string name = utf8(path);
    std::wstring target = redirect_for(name);
    archive_opening(game_archive(name), target.empty() ? path : target);
    return target;
}
// The file served; invalid: none, or it was deleted just now (the cache tidied): the game's own is opened, for the game stops at a file it cannot open.
static HANDLE open_target(const std::wstring &target, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags, HANDLE templ) {
    if (target.empty())
        return INVALID_HANDLE_VALUE;
    std::shared_ptr<Linked> list; // a composed archive read from the game's and the mods' own files (linked.cpp)
    HANDLE h = linked_open(target, list) ? originalCreateFileW(target.c_str(), access, share, sa, disposition, flags, templ) : INVALID_HANDLE_VALUE;
    if (h != INVALID_HANDLE_VALUE && list && !linked_serve(h, list))
        CloseHandle(h), h = INVALID_HANDLE_VALUE;
    if (h == INVALID_HANDLE_VALUE)
        log_line(("Not opened, the game's own instead: " + utf8(target.substr(target.find_last_of(L"\\/") + 1))).c_str());
    return h;
}
static HANDLE WINAPI create_file_a(LPCSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags,
                                   HANDLE templ) {
    std::wstring target = path && maybe_archive(path) ? open_archive(from_acp(path)) : std::wstring();
    if (HANDLE h = open_target(target, access, share, sa, disposition, flags, templ); h != INVALID_HANDLE_VALUE)
        return h;
    return originalCreateFileA(path, access, share, sa, disposition, flags, templ);
}
static HANDLE WINAPI create_file_w(LPCWSTR path, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disposition, DWORD flags,
                                   HANDLE templ) {
    std::wstring target = path && maybe_archive(path) ? open_archive(path) : std::wstring();
    if (HANDLE h = open_target(target, access, share, sa, disposition, flags, templ); h != INVALID_HANDLE_VALUE)
        return h;
    return originalCreateFileW(path, access, share, sa, disposition, flags, templ);
}
// Opens a file past the redirect (the parts worker's own reads and writes). write: create or replace; existing: open an
// existing file to set its time.
HANDLE open_unhooked(const std::wstring &path, bool write, bool existing) {
    CreateFileWFn open = originalCreateFileW ? originalCreateFileW : CreateFileW;
    if (!write)
        return open(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    return open(path.c_str(), existing ? FILE_WRITE_ATTRIBUTES : GENERIC_WRITE, FILE_SHARE_READ, nullptr, existing ? OPEN_EXISTING : CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL, nullptr);
}
bool install_file_hooks() {
    InitializeCriticalSection(&modLock);
    HMODULE k = GetModuleHandleA("kernel32.dll");
    void *a = (void *)GetProcAddress(k, "CreateFileA"), *w = (void *)GetProcAddress(k, "CreateFileW");
    if (!a || !w || MH_CreateHook(a, (void *)create_file_a, (void **)&originalCreateFileA) != MH_OK ||
        MH_CreateHook(w, (void *)create_file_w, (void **)&originalCreateFileW) != MH_OK || MH_EnableHook(a) != MH_OK ||
        MH_EnableHook(w) != MH_OK)
        return log_line("CreateFile hooks failed; costume mods disabled"), false;
    log_line("CreateFile hooks enabled");
    install_linked_hooks();
    return true;
}

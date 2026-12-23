// Wear on the game side (wear.h): the [Wear] rows ("Helena.Usa=0") choose a state of wear per costume. The parts
// worker composes every other state's texture set as the chosen one into Wardrobe\_cache and publishes it; the
// CreateFile hook (mods.cpp) serves it, and recolors (parts) are made from it. A change shows the next time the game
// loads the costume. Only for the game's own costume (no mod, no outfit: both bring their own sets) and with the
// Ultimate Shader Pack (a state's hands and head materials may use shaders the stage does not ship).
#include <cstdio>
#include "archive_files.h"
#include "wear.h"

static CRITICAL_SECTION wearLock; // composed, status, statesOf
static std::map<std::string, std::wstring> composed; // lower-case set archive -> composed file
static std::string status = "none chosen";
static std::map<int, std::vector<int>> statesOf; // costume -> the states its own texture set has on disk
static const char *const kWearVersion = "w1|";   // part of every cache name: a new compose makes new files
static const int kMaxStates = 10;
static struct LockInit {
    LockInit() { InitializeCriticalSection(&wearLock); }
} lockInit;
template <typename F> static auto locked(F f) {
    EnterCriticalSection(&wearLock);
    auto out = f();
    LeaveCriticalSection(&wearLock);
    return out;
}

// The costume's own texture set number, or -1 (none, or it wears another costume's).
static int own_set(int character, uint8_t costume) {
    for (const TextureSetRow &r : kTextureSetRows)
        if (r.character == character && r.costume == costume && r.set == costume)
            return r.set;
    return -1;
}
static std::string set_file(int character, int set, int state) {
    char name[32];
    snprintf(name, sizeof name, "upltex%02d%d0_%d.arc", character, set, state);
    return name;
}
static std::wstring game_file(const std::string &file) {
    std::wstring variant;
    return source_of(file, {}, variant);
}
std::vector<int> wear_states(int character, uint8_t costume) {
    int id = character << 8 | costume;
    bool known = locked([&] { return statesOf.count(id) > 0; });
    if (!known) {
        std::vector<int> found;
        int set = own_set(character, costume);
        for (int n = 0; set >= 0 && n < kMaxStates; n++)
            if (!game_file(set_file(character, set, n)).empty())
                found.push_back(n);
        if (found.size() < 2) // one state: nothing to choose
            found.clear();
        locked([&] { return statesOf[id] = found, 0; });
    }
    return locked([&] { return statesOf[id]; });
}
// Why a costume cannot take a state of wear now, or empty.
std::string wear_blocked(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    if (mod_selection().count(character << 8 | costume))
        return "Only on the original costume.";
    if (outfit_choice(character, costume, donor, donorCostume))
        return "Not with an outfit.";
    if (!story_shaders_ready())
        return "Needs the Ultimate Shader Pack.";
    return {};
}
// The chosen state, or false (the game's).
bool wear_choice(int character, uint8_t costume, int &state) {
    if (!wear::parse_state(ini_get("Wear", outfit_format(character, costume)), state))
        return false;
    for (int n : wear_states(character, costume))
        if (n == state)
            return true;
    return false;
}
void set_wear_choice(int character, uint8_t costume, int state) {
    std::string v = state < 0 ? std::string() : std::to_string(state);
    ini_put("Wear", outfit_format(character, costume), v.empty() ? nullptr : &v);
    save_settings();
    figure_viewer_reload();
    parts_changed();
}
std::wstring wear_serve(const std::string &file) {
    return locked([&] {
        auto hit = composed.find(file);
        return hit == composed.end() ? std::wstring() : hit->second;
    });
}
std::map<std::string, std::wstring> wear_files() {
    return locked([&] { return composed; });
}
std::string wear_status() {
    return locked([&] { return status; });
}

// Set n composed as state k into `target` (through a .tmp file); false with the reason in `why`.
static bool compose_state(const std::wstring &setPath, int n, const std::wstring &chosenPath, int k, const std::wstring &target, std::string &why) {
    File set(open_unhooked(setPath, false)), chosen(open_unhooked(chosenPath, false));
    std::vector<ArcEntry> setTable, chosenTable;
    uint64_t size;
    if (!set.ok() || !chosen.ok() || !read_table(set, setTable, size) || !read_table(chosen, chosenTable, size))
        return why = "a texture set cannot be read", false;
    outfit::Sources sources;
    sources.tables = {&setTable, &chosenTable};
    File *files[2] = {&set, &chosen};
    std::vector<outfit::PlanEntry> plan = wear::plan(setTable, n, 0, chosenTable, k, 1);
    std::wstring tmp = target + L".tmp";
    bool okay;
    {
        File out(open_unhooked(tmp, true));
        okay = out.ok() && outfit::write_plan(
                               plan, sources, [&](int source, size_t at, size_t len, std::vector<uint8_t> &b) { return files[source]->read(at, len, b); },
                               [&](const uint8_t *p, size_t len) { return out.write(p, len); });
    }
    if (!okay || !MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        return why = "the cache file could not be written (disk full?)", false;
    }
    return true;
}
// One costume's chosen state under every other state's file: lower-case set archive -> composed file.
static bool compose_costume(int c, uint8_t id, int k, std::map<std::string, std::wstring> &next, std::set<std::wstring> &inUse, std::string &why) {
    int set = own_set(c, id);
    std::wstring chosenPath = game_file(set_file(c, set, k));
    std::string chosenId = file_identity(chosenPath);
    if (chosenId.empty())
        return why = "the chosen texture set cannot be read", false;
    for (int n : wear_states(c, id)) {
        if (n == k)
            continue;
        std::string file = set_file(c, set, n);
        std::wstring setPath = game_file(file);
        std::string key = std::string(kWearVersion) + std::to_string(k) + "|" + file_identity(setPath) + "|" + chosenId;
        uint32_t h = 2166136261u;
        for (unsigned char ch : key)
            h = (h ^ ch) * 16777619u;
        char hex[16];
        snprintf(hex, sizeof hex, "%08x", h);
        std::wstring target = cache_folder() + L"\\" + wide(file.substr(0, file.size() - 4) + ".wear." + hex + ".arc");
        if (GetFileAttributesW(target.c_str()) != INVALID_FILE_ATTRIBUTES)
            touch(target);
        else if (!compose_state(setPath, n, chosenPath, k, target, why))
            return false;
        next[file] = target;
        inUse.insert(target);
    }
    return true;
}

// The parts worker's step after outfits: every chosen state composed (or found in the cache) and published.
void wear_pass(std::set<std::wstring> &inUse) {
    std::map<std::string, std::wstring> next;
    unsigned chosen = 0, ready = 0, failed = 0;
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            int k;
            if (!wear_choice(c, id, k) || !wear_blocked(c, id).empty())
                continue;
            chosen++;
            std::string why, name = std::string(kCharacterInfo[c].key) + " " + costume_label(c, id);
            try {
                if (compose_costume(c, id, k, next, inUse, why))
                    ready++;
                else
                    failed++, log_line(("Wear: " + name + ": " + why).c_str());
            } catch (const std::exception &e) { // bad_alloc in a 32-bit game: skip this costume
                failed++;
                log_line(("Wear: " + name + ": " + e.what()).c_str());
            }
        }
    char line[96];
    snprintf(line, sizeof line, chosen ? "%u chosen, %u ready%s" : "none chosen", chosen, ready, failed ? ", some failed: see the log" : "");
    locked([&] { return composed.swap(next), status = line, 0; });
}

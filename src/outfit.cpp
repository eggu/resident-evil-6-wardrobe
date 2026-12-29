// Outfit swaps on the game side (outfit.h): the [Outfit] rows ("Sherry.Omake00=Ada.Omake00") choose a donor costume
// per receiver costume. The parts worker (parts.cpp run_pass) composes each chosen pair from the game's own archives
// into Wardrobe\_cache once and publishes it; the CreateFile hook (mods.cpp) serves it for the receiver's body archive
// before a costume mod, and recolors (parts) are made from it. A change shows the next time the game loads the costume.
#include <cstdio>
#include <memory>
#include "archive_files.h"
#include "briefs.h"
#include "figure.h"
#include "fit.h"
#include "garment.h"
#include "passenger.h"

static CRITICAL_SECTION outfitLock; // composed, shapedFrom, status
static std::map<std::string, std::wstring> composed; // lower-case body archive -> composed file
static std::map<std::string, std::wstring> shapedFrom; // a shaped own body in `composed` -> the mod's file it is made of (empty: the game's)
static std::string status = "none chosen";
static const char *const kOutfitVersion = "o26|"; // part of every cache name: a new compose makes new files
static struct LockInit {
    LockInit() { InitializeCriticalSection(&outfitLock); }
} lockInit;

// The donors listed for a costume: the character's other costumes and the checked pairs.
std::vector<std::pair<int, uint8_t>> outfit_donors(int character, uint8_t costume) {
    std::vector<std::pair<int, uint8_t>> out;
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            if (outfit_own(character, costume, c, id) || outfit_pair(character, costume, c, id))
                out.emplace_back(c, id);
        }
    return out;
}
// Costume mods dressing another costume of the same character: (that costume, mod variant). A mod dressing several
// costumes with one outfit (Requiem Sherry: Europe, Asia, Snow) lets the others wear it and keep their own. A mod
// that dresses this costume too is not listed: its own version is in the Mod list (worn as another costume's, the
// receiver's head met a body made for another head).
// After them, the mods of other characters' costumes that name this one in their modinfo.ini (outfit_wears).
std::vector<ModDonor> outfit_mod_donors(int character, uint8_t costume) {
    std::vector<ModDonor> out;
    std::vector<Variant> all = mod_variants();
    float cut;
    for (int k = 0; k < kCharacters; k++) {
        int c = (character + k) % kCharacters; // the character's own first
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            if (c == character && id == costume)
                continue;
            for (const Variant &v : all)
                if (v.files.count(body_archive(c, id)) && !v.files.count(body_archive(character, costume)) &&
                    (c == character || (outfit_candidate(c, id) && outfit_wears(v.wears, character, costume, cut))))
                    out.push_back({c, id, v.name});
        }
    }
    return out;
}
// The path of a file in a mod variant, or empty.
static std::wstring mod_file(const std::string &variant, const std::string &file) {
    const Variant v = mod_variant(variant);
    const auto hit = v.files.find(lower(file));
    return hit == v.files.end() ? std::wstring() : hit->second;
}
static std::string mod_wears(const std::string &variant) { return mod_variant(variant).wears; }
static bool mod_tucks_hair(const std::string &variant) { return mod_variant(variant).tuckHair; }
// The character whose figure a mod says it is made on, or -1.
static int mod_body(const std::string &variant) {
    const std::string body = mod_variant(variant).body;
    for (int c = 0; c < kCharacters && !body.empty(); c++)
        if (lower(kCharacterInfo[c].key) == body && fit::model_of(c))
            return c;
    return -1;
}
// The height the wearer's neck is grafted from: the mod's own for another character's mod, else the checked pair's.
float outfit_worn_cut(int character, uint8_t costume, int donor, uint8_t donorCostume, const std::string &mod) {
    float cut = -1;
    if (mod.empty() || donor == character)
        return outfit_cut(character, costume, donor, donorCostume);
    return outfit_wears(mod_wears(mod), character, costume, cut) ? cut : -1;
}
// Helena's costume with Deborah, where she can come: the chosen one, unless it was given an outfit or a mod of its own.
uint8_t shown_costume(int character, uint8_t costume) {
    if (!carries_deborah(character, costume) || !deborah_outfit() || !deborah_near()) // nearly every call
        return costume;
    const bool own = !ini_get("Outfit", outfit_format(character, costume)).empty() || mod_selection().count(character << 8 | costume);
    return clothes_of(character, costume, !own, chosen_costume(character));
}
// The chosen donor, or false; a choice no longer allowed counts as none. Another character's clothes are allowed when
// any costume of this one may wear them (a shared preset), though only the checked ones are listed. `mod`: the donor's costume mod (empty: the game's).
bool outfit_choice(int character, uint8_t costume, int &donor, uint8_t &donorCostume, std::string *mod) {
    std::string value = ini_get("Outfit", outfit_format(character, costume)), from = outfit_mod_of(value);
    if (!outfit_parse(value, donor, donorCostume)) {
        const uint8_t shown = shown_costume(character, costume);
        if (shown == costume)
            return false;
        if (outfit_choice(character, shown, donor, donorCostume, mod)) // that costume's own outfit; this one's clothes have her already
            return donor != character || donorCostume != costume;
        const auto worn = mod_selection();
        const auto over = worn.find(character << 8 | shown); // or its mod
        donor = character, donorCostume = shown;
        if (mod)
            *mod = over == worn.end() || mod_file(over->second, body_archive(character, shown)).empty() ? std::string() : over->second;
        return true;
    }
    if (mod)
        *mod = from;
    if (!from.empty()) {
        float cut;
        bool fits = donor == character ? donorCostume != costume
                                       : outfit_candidate(donor, donorCostume) &&
                                             outfit_any_costume(character, [&, wears = mod_wears(from)](uint8_t id) { return outfit_wears(wears, character, id, cut); });
        return fits && !mod_file(from, body_archive(donor, donorCostume)).empty();
    }
    return outfit_own(character, costume, donor, donorCostume) ||
           outfit_any_costume(character, [&](uint8_t id) { return outfit_pair(character, id, donor, donorCostume) != nullptr; });
}
bool outfit_from_mod(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    std::string mod;
    return outfit_choice(character, costume, donor, donorCostume, &mod) && !mod.empty();
}
// The costume mod whose body a costume wears, its own or one worn as an outfit; empty: none. `donor`: the costume it is made for.
static std::string worn_mod(int character, uint8_t costume, int &donor, uint8_t &donorCostume) {
    std::string mod;
    if (outfit_choice(character, costume, donor, donorCostume, &mod) && !mod.empty())
        return mod;
    donor = character, donorCostume = costume;
    const auto worn = mod_selection();
    auto it = worn.find(character << 8 | costume);
    return it == worn.end() ? std::string() : it->second;
}
bool outfit_on_man(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    std::string over;
    if (fit::woman(character) >= 0 || (outfit_choice(character, costume, donor, donorCostume, &over) && over.empty()))
        return false; // another costume of the game's is worn over the mod
    return mod_body(worn_mod(character, costume, donor, donorCostume)) == fit::kJake;
}
// The folder of the worn mod's body archive, where its parts.ini and stockings.ini lie; empty: no mod worn.
std::wstring worn_mod_folder(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    std::string mod = worn_mod(character, costume, donor, donorCostume);
    std::wstring file = mod.empty() ? std::wstring() : mod_file(mod, body_archive(donor, donorCostume));
    size_t slash = file.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring() : file.substr(0, slash);
}
// The stocking data fits the legs worn: the game's own, or a costume mod's that keeps them (modinfo.ini Stockings=yes).
bool stockings_fit(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    std::string mod = worn_mod(character, costume, donor, donorCostume);
    return mod.empty() || mod_variant(mod).stockings;
}
// The briefs' steps a mod's body archive has beside it (briefs.h); false: none.
static bool briefs_beside(const std::wstring &archive, briefs::Steps &out, std::wstring *path = nullptr) {
    size_t slash = archive.find_last_of(L"\\/");
    if (slash == std::wstring::npos)
        return false;
    std::wstring file = archive.substr(0, slash + 1) + briefs::kFile;
    File f(open_unhooked(file, false));
    LARGE_INTEGER size;
    std::vector<uint8_t> bytes;
    if (!f.ok() || !GetFileSizeEx(f.h, &size) || size.QuadPart > (LONGLONG)briefs::kMaxFile || !f.read(0, (size_t)size.QuadPart, bytes) || !out.parse(bytes))
        return false;
    if (path)
        *path = file;
    return true;
}
// The steps chosen for a costume's briefs ([Briefs] "Sherry.Monitor=4,2"); plain when none.
briefs::Look briefs_choice(int character, uint8_t costume) {
    briefs::Look l;
    briefs::parse(ini_get("Briefs", outfit_format(character, shown_costume(character, costume))), l);
    return l;
}
void set_briefs_choice(int character, uint8_t costume, const briefs::Look &l) {
    std::string v = briefs::format(l);
    ini_put("Briefs", outfit_format(character, costume), l.plain() ? nullptr : &v);
    save_settings();
    parts_shape_changed();
}
// Whether the mod worn has briefs to set, and their steps (panel: the head of a file is read once).
bool briefs_worn(int character, uint8_t costume, briefs::Steps &steps) {
    static std::map<std::wstring, std::pair<bool, briefs::Steps>> known;
    std::wstring folder = worn_mod_folder(character, costume);
    if (folder.empty())
        return false;
    auto it = known.find(folder);
    if (it == known.end()) {
        briefs::Steps s;
        bool ok = briefs_beside(folder + L"\\", s);
        s.packed.clear();
        it = known.emplace(folder, std::make_pair(ok, s)).first;
    }
    return steps = it->second.second, it->second.first;
}
void set_outfit_choice(int character, uint8_t costume, int donor, uint8_t donorCostume, const std::string &mod) {
    const std::string v = donor < 0 ? std::string() : outfit_value(donor, donorCostume, mod);
    ini_put("Outfit", outfit_format(character, costume), v.empty() ? nullptr : &v);
    save_settings();
    figure_viewer_reload(character, costume);
    parts_changed();
}
// The mod whose clothes a costume shows; empty: the game's, or another costume of the game's is worn over the mod.
std::string seen_mod(int character, uint8_t costume) {
    int donor;
    uint8_t donorCostume;
    std::string mod = worn_mod(character, costume, donor, donorCostume), over;
    return outfit_choice(character, costume, donor, donorCostume, &over) && over.empty() ? std::string() : mod;
}
static Variant seen_variant(int character, uint8_t costume) {
    const std::string mod = seen_mod(character, costume);
    return mod.empty() ? Variant() : mod_variant(mod);
}
IniRows outfit_parts_rows(int character, uint8_t costume) { return seen_variant(character, costume).parts; }
IniRows outfit_tint_rows(int character, uint8_t costume) { return seen_variant(character, costume).tints; }
// The hair color the worn mod brings (modinfo.ini Hair=), as a row of the Hair part; empty: none.
// ponytail: Ada and Carla share one hair map, so where both are on the stage Carla's hair follows Ada's; a map of her own would need her heads composed.
std::string outfit_hair(int character, uint8_t costume) {
    const std::string hair = seen_variant(character, costume).hair;
    return hair.empty() ? hair : "on " + hair;
}
figure::Figure figure_default(int character, uint8_t costume, std::string *key) {
    costume = shown_costume(character, costume);
    const Variant v = seen_variant(character, costume);
    std::string mod = v.name;
    const figure::Figure own = figure::shapeable(character) ? figure::brought(v.figure) : figure::Figure();
    std::replace(mod.begin(), mod.end(), '=', '-'); // the INI's keys end at the first '='
    if (key)
        *key = outfit_format(character, costume) + (own.plain() ? "" : " @ " + mod);
    return own;
}
// The figure chosen for a costume's outfit ([Figure] "Sherry.Omake00=110,95,100"), the mod's own or plain when none.
figure::Figure figure_choice(int character, uint8_t costume) {
    std::string key;
    figure::Figure f = figure_default(character, costume, &key);
    figure::parse(ini_get("Figure", key), f);
    return f;
}
void put_figure_choice(int character, uint8_t costume, const figure::Figure &f) {
    std::string key, v = figure::format(f);
    const bool own = figure_default(character, costume, &key) == f;
    ini_put("Figure", key, own ? nullptr : &v);
}
void set_figure_choice(int character, uint8_t costume, const figure::Figure &f) {
    put_figure_choice(character, costume, f);
    save_settings();
    parts_shape_changed();
}
// A set whose hands' materials the worn costume borrows: the owner's outfit put its gloves' there, which that costume's
// hands do not have (a checkerboard: Jake and Sherry in Snow, an outfit on Europe, 2026-12-29). It is served the set made
// for its own outfit, kept under this name, or the game's.
static std::string worn_name(const std::string &file) {
    if (file.compare(0, 6, "upltex"))
        return file;
    const int character = parse_archive(file).character;
    const uint8_t worn = worn_in_campaign(character);
    return borrows_hands(character, worn, file) ? file + "@" + std::to_string(worn) : file;
}
std::wstring outfit_serve(const std::string &file, const std::wstring &modFile) {
    const std::string name = worn_name(file);
    EnterCriticalSection(&outfitLock);
    auto hit = composed.find(name);
    auto from = shapedFrom.find(file); // another mod chosen or drawn since: its body as it is until composed
    std::wstring out = hit == composed.end() || (from != shapedFrom.end() && from->second != modFile) ? std::wstring() : hit->second;
    LeaveCriticalSection(&outfitLock);
    return out;
}
std::map<std::string, std::wstring> outfit_files() {
    EnterCriticalSection(&outfitLock);
    std::map<std::string, std::wstring> all = composed, out;
    LeaveCriticalSection(&outfitLock);
    for (const auto &kv : all) { // each set as outfit_serve gives it
        const std::string file = kv.first.substr(0, kv.first.find('@'));
        if (worn_name(file) == kv.first)
            out[file] = kv.second;
    }
    return out;
}
std::string outfit_status() {
    EnterCriticalSection(&outfitLock);
    std::string out = status;
    LeaveCriticalSection(&outfitLock);
    return out;
}

static std::wstring game_file(const std::string &file) {
    std::wstring variant;
    return source_of(file, {}, variant);
}
// "upl01headhelenausa.arc" -> "upl01acheadhelenausa.arc"
static std::string accessory_head(const std::string &head) { return head.empty() ? head : head.substr(0, 5) + "ac" + head.substr(5); }
// The archives one pair reads: the receiver's body, the donor's body, the receiver's head, then the texture sets
// (outfit::Sources). Files are the game's own (nativePC, nativePC_dlc); the donor's may be a costume mod's.
struct PairFiles {
    std::vector<std::unique_ptr<File>> files;
    std::vector<std::unique_ptr<std::vector<ArcEntry>>> tables;
    std::vector<std::wstring> paths;
    outfit::Sources src;
    std::string donorMod; // the donor's body, hands and texture sets from this costume mod when it has them
    briefs::Steps steps;  // its briefs', opened when `look` is another step than its own
    briefs::Look look;
    // Takes the briefs' step the wearer chose; what it adds to the cache name (empty: the mod's own).
    std::string wear_briefs(size_t body, const briefs::Look &chosen) {
        std::wstring path;
        if (donorMod.empty() || chosen.plain() || !briefs_beside(paths[body], steps, &path) || steps.within(chosen) == steps.own || !steps.open())
            return {};
        look = steps.within(chosen);
        return "|b" + briefs::format(look) + "|" + file_identity(path);
    }
    bool plan_briefs(outfit::Plan &plan, const outfit::Unpack &unpack, std::string &why) const {
        return look.plain() || figure::plan_edit(plan, src, unpack, [&](std::vector<uint8_t> &model) { return briefs::wear(model, steps, look) > 0; }, "the mod's briefs are not in its body model", why);
    }
    int open(const std::string &file, bool donor = false) { // the table index, or -1
        std::wstring path = donor && !donorMod.empty() ? mod_file(donorMod, file) : std::wstring();
        if (path.empty())
            path = game_file(file);
        if (path.empty())
            return -1;
        auto f = std::make_unique<File>(open_unhooked(path, false), path);
        auto t = std::make_unique<std::vector<ArcEntry>>();
        uint64_t size;
        if (!f->ok() || !read_table(*f, *t, size))
            return -1;
        files.push_back(std::move(f));
        tables.push_back(std::move(t));
        paths.push_back(path);
        src.tables.push_back(tables.back().get());
        return (int)tables.size() - 1;
    }
    // head "": a hand pair; hands: (receiver hand archive, donor hand archive) whose states the body's sets carry.
    // donorBody: a hand pair's donor body, whose archive and sets may hold textures the hand names.
    bool load(const std::string &recv, const std::string &donor, const std::string &head,
              const std::vector<std::pair<std::string, std::string>> &hands = {}, const std::string &donorBody = "",
              const std::string &donorHead = "") {
        if (open(recv) != 0 || open(donor, true) != 1 || (!head.empty() && open(head) != 2))
            return false;
        for (const auto &h : hands) {
            int r = open(h.first), d = r < 0 ? -1 : open(h.second, true);
            if (d < 0)
                continue;
            std::string dpath = outfit::body_path(*tables[(size_t)d]);
            for (size_t i = 0; i < tables[(size_t)d]->size(); i++) {
                const ArcEntry &e = (*tables[(size_t)d])[i];
                if (e.type == outfit::kMrlType && e.path == dpath && e.size > 28) // a real MRL, not a set's stub
                    src.hands.push_back({outfit::body_path(*tables[(size_t)r]), {d, i}});
            }
        }
        for (const std::string &name : outfit::set_archive_names(*tables[0])) {
            int t = open(name);
            if (t >= 0 && outfit::holds_variant(*tables[(size_t)t], outfit::body_path(*tables[0])))
                src.receiverSets.emplace_back(name, t);
        }
        const ArchiveName wearer = parse_archive(recv);
        for (const std::string &name : src.hands.empty() ? std::vector<std::string>() : borrowed_hand_sets(wearer.character, wearer.costume))
            if (int t = open(name); t >= 0)
                src.receiverSets.emplace_back(name, t);
        for (const std::string &name : outfit::set_archive_names(*tables[1])) {
            int t = open(name, true);
            if (t >= 0 && outfit::holds_variant(*tables[(size_t)t], outfit::body_path(*tables[1])))
                src.donorSets.push_back(t);
        }
        const std::string handPath = outfit::body_path(*tables[1]);
        bool ownMaterials = std::any_of(tables[1]->begin(), tables[1]->end(), [&](const ArcEntry &e) {
            return e.type == outfit::kMrlType && e.path == handPath && e.size > 28;
        }); // a stub's states are in the donor's sets: not composed (the receiver's own hands stay)
        int body = donorBody.empty() || !ownMaterials ? -1 : open(donorBody, true);
        if (body >= 0) {
            src.donorSets.push_back(body);
            for (const std::string &name : outfit::set_archive_names(*tables[(size_t)body]))
                if (int t = open(name, true); t >= 0)
                    src.donorSets.push_back(t);
        }
        for (const std::string &name : head.empty() ? std::vector<std::string>() : outfit::head_set_names(*tables[2])) {
            int t = open(name);
            if (t >= 0)
                src.headSets.push_back(t);
        }
        if (!donorHead.empty()) { // a pair with a chest height
            src.donorHead = open(donorHead, true);
            if (src.donorHead < 0)
                return false;
            for (const std::string &name : outfit::head_set_names(*tables[(size_t)src.donorHead]))
                if (int t = open(name, true); t >= 0)
                    src.donorHeadSets.push_back(t);
        }
        if (!head.empty())
            src.acHead = open(accessory_head(head));
        return true;
    }
};
// Composes one pair: every archive of the plan into its target (through .tmp files); false with the reason in `why`.
// The wearer's own chest for a body made on another woman's (tools/re6_skins.py); empty: none installed.
static std::wstring skin_file(const fit::Fits &fits) {
    if (fit::woman(fits.first) < 0 || fit::woman(fits.second) < 0 || fits.first == fits.second)
        return std::wstring();
    std::wstring path = game_folder() + L"Wardrobe\\_skins\\" + wide(kCharacterInfo[fits.second].key) + L".skin";
    return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES ? std::wstring() : path;
}
static std::vector<uint8_t> own_skin(const fit::Fits &fits) {
    std::vector<uint8_t> data;
    std::wstring path = skin_file(fits);
    if (path.empty())
        return data;
    File f(open_unhooked(path, false));
    LARGE_INTEGER size;
    if (!f.ok() || !GetFileSizeEx(f.h, &size) || size.QuadPart > 64 << 20 || !f.read(0, (size_t)size.QuadPart, data)) {
        log_line("Outfit: a file in Wardrobe\\_skins cannot be read");
        data.clear();
    }
    return data;
}
static bool write_plan_files(PairFiles &pf, outfit::Plan &plan, const std::map<std::string, std::wstring> &targets, std::string &why,
                             const fit::Fits &fits = {});
// `tag`: the donor's textures renamed (outfit::texture_alias). `fits`: (made on whose figure, worn by whom), fit.h.
static bool compose_outfit(PairFiles &pf, const std::string &head, double cut, bool tuck, double chest, const figure::Figure &shape, const fit::Fits &fits, const std::string &tag,
                           const std::map<std::string, std::wstring> &targets, std::string &why, std::string &note) {
    std::vector<uint8_t> packed, model; // the largest model unpacked, until it is asked for again: a body of 11 MB (plan_swap, then plan_align_bones)
    std::pair<int, size_t> modelAt{-1, 0};
    outfit::Unpack unpack = [&](int source, size_t index, std::vector<uint8_t> &out) {
        if (modelAt == std::make_pair(source, index))
            return modelAt.first = -1, out.swap(model), model.clear(), true;
        const ArcEntry &e = (*pf.tables[(size_t)source])[index];
        if (!pf.files[(size_t)source]->read(e.offset, e.packed, packed) || !zlib_inflate(packed.data(), packed.size(), e.size, out))
            return false;
        if (e.type == kModelType && out.size() > model.size())
            modelAt.first = -1, model = out, modelAt = {source, index};
        return true;
    };
    outfit::Plan plan;
    if (!outfit::plan_swap(pf.src, unpack, plan, why))
        return false;
    if (!pf.plan_briefs(plan, unpack, why))
        return false;
    std::set<std::string> heads = {head, accessory_head(head)};
    if (head.empty()) // ponytail: a hand is its model, MRL and textures; the donor's under the receiver's names is all it needs
        return outfit::plan_alias_textures(plan, pf.src, unpack, tag, {}, why) && write_plan_files(pf, plan, targets, why, fits);
    if (cut >= 0 || chest > 0) {
        size_t triangles = 0;
        double pushed = 0;
        if (!outfit::plan_graft(plan, pf.src, unpack, cut, why, &triangles, &pushed, chest))
            return false;
        char line[96];
        snprintf(line, sizeof line, "; neck: %u triangles, collar eased up to %.2f", (unsigned)triangles, pushed);
        note = line;
    }
    if (!outfit::plan_align_bones(plan, pf.src, unpack, why))
        return false;
    if (fits.first != fits.second) { // one that does not fit is worn as it is made
        std::string failed;
        auto to = [&](const outfit::Vec3 &p) { return fit::fitted(p, fits.first, fits.second); };
        note += figure::plan_points(plan, pf.src, unpack, to, failed) ? "; fitted" : "; not fitted: " + failed;
    }
    if (!shape.plain()) {
        if (!figure::plan_figure(plan, pf.src, unpack, shape, why))
            return false;
        note += "; figure " + figure::format(shape);
    }
    int tucked = 0;
    if (!outfit::plan_tuck_head(plan, pf.src, unpack, head, why, &tucked, pf.src.acHead >= 0 ? accessory_head(head) : "", cut, tuck, fit::neck_of(fits.first, fits.second)))
        return false;
    note += "; head: " + std::to_string(tucked) + " vertices tucked";
    if (passenger::carried_in(outfit::body_path(pf.src[pf.src.receiver]))) {
        if (!passenger::plan_carry(plan, pf.src, unpack, why))
            return false;
        note += "; Deborah carried";
    }
    return outfit::plan_alias_textures(plan, pf.src, unpack, tag, heads, why) && outfit::plan_complete_sets(plan, pf.src, unpack, why) &&
           write_plan_files(pf, plan, targets, why, fits);
}
static fit::Toned toned; // the worker's: one costume's, let go after it (outfit_pass)
static bool write_plan_files(PairFiles &pf, outfit::Plan &plan, const std::map<std::string, std::wstring> &targets, std::string &why,
                             const fit::Fits &fits) {
    std::vector<uint8_t> packed;
    auto unpack = [&](int source, size_t index, std::vector<uint8_t> &out) {
        const ArcEntry &e = (*pf.tables[(size_t)source])[index];
        return pf.files[(size_t)source]->read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, out);
    };
    const std::vector<uint8_t> skin = own_skin(fits);
    auto name = [&](int source, size_t index) {
        const ArcEntry &e = (*pf.tables[(size_t)source])[index];
        return pf.files[(size_t)source]->read(e.offset, e.packed, packed) ? arclink::blob_name(packed.data(), packed.size()) : std::string();
    };
    for (auto &archive : plan) {
        auto t = targets.find(archive.first);
        if (t == targets.end())
            return why = "an unexpected archive " + archive.first, false;
        if (!fit::tone_entries(archive.second, fits, unpack, skin, &toned, name, keep_blob))
            return why = "the skin's map cannot be read", false;
        ArcWriter out(t->second);
        if (!outfit::write_plan(archive.second, pf.src,
                                [&](int source, size_t at, size_t n, std::vector<uint8_t> &b) { return out.copy(*pf.files[(size_t)source], at, n, b); },
                                [&](const uint8_t *p, size_t n) { return out.write(p, n); }, [&](const std::string &file, size_t n) { return out.link(file, n); }) ||
            !out.finish())
            return why = "the cache file could not be written (disk full?)", false;
        archive.second.clear();
    }
    return true;
}

// One archive pair (head "": a hand) composed into the cache, or found there, and added to `next` and `inUse`; false
// (logged) when it cannot be.
static bool compose_cached(const std::string &file, const std::string &donorFile, const std::string &head, double cut, bool tuck,
                           const figure::Figure &shape, const std::string &tag, const std::string &name, std::map<std::string, std::wstring> &next,
                           std::set<std::wstring> &inUse, const std::vector<std::pair<std::string, std::string>> &hands = {},
                           const std::string &donorMod = "", const std::string &donorBody = "", double chest = 0,
                           const std::string &donorHead = "", const fit::Fits &fits = {}, const briefs::Look &look = {}) {
    try {
        PairFiles pf;
        pf.donorMod = donorMod;
        if (!pf.load(file, donorFile, head, hands, donorBody, chest > 0 ? donorHead : "")) {
            log_line(("Outfit: " + name + ": a game archive is missing").c_str());
            return false;
        }
        pf.src.tuckHair = !head.empty() && !donorMod.empty() && mod_tucks_hair(donorMod);
        pf.src.fromMod = !donorMod.empty() && file.substr(0, 5) != donorFile.substr(0, 5); // uPlNN: another character's
        std::string key = std::string(kOutfitVersion) + std::to_string((int)(cut * 10)) + (tuck ? "" : "|t0") + (chest > 0 ? "|c" + std::to_string((int)(chest * 10)) : "") + "|" + tag;
        if (!shape.plain()) // the plain figure keeps the names composed before figures
            key += "|f" + std::string(figure::kFieldVersion) + figure::format(shape);
        if (fits.first != fits.second)
            key += "|w6" + std::to_string(fits.first) + "," + std::to_string(fits.second);
        if (fits.first == fit::kJake)
            key += "|m1"; // his head under the clothes
        if (!head.empty())
            key += "|s1"; // the chest's chain fitted to the wearer's joints (outfit::fit_chains)
        if (pf.src.tuckHair)
            key += "|h1";
        if (!head.empty() && passenger::carried_in(outfit::body_path(pf.src[pf.src.receiver])))
            key += "|d2"; // Deborah in it
        for (float tone : fits.neck) // the hands' too: they open no head
            key += "," + std::to_string((int)std::lround(tone * 1000));
        const std::wstring skin = skin_file(fits);
        if (!skin.empty())
            key += "|k2" + file_identity(skin);
        key += pf.wear_briefs(1, look);
        for (const std::wstring &p : pf.paths)
            key += "|" + file_identity(p);
        uint32_t h = 2166136261u;
        for (unsigned char ch : key)
            h = (h ^ ch) * 16777619u;
        char hex[16];
        snprintf(hex, sizeof hex, "%08x", h);
        std::map<std::string, std::wstring> targets; // plan archive ("" the body or hand) -> cache file
        std::map<std::string, std::string> names;   // plan archive -> lower-case game file name
        names[""] = file;
        if (!head.empty()) // its skin tucked under the donor's (outfit::plan_tuck_head)
            names[head] = head;
        if (pf.src.acHead >= 0) // and its cutscene face
            names[accessory_head(head)] = accessory_head(head);
        for (const auto &set : pf.src.receiverSets)
            names[set.first] = set.first;
        bool cached = true;
        for (const auto &kv : names) {
            targets[kv.first] = cache_folder() + L"\\" + wide(kv.second.substr(0, kv.second.size() - 4) + ".outfit." + hex + ".arc");
            cached = cached && cache_ready(targets[kv.first]);
        }
        if (cached) {
            for (const auto &kv : targets)
                touch(kv.second);
        } else {
            std::string why, note;
            parts_making(file);
            if (!compose_outfit(pf, head, cut, tuck, chest, shape, fits, tag, targets, why, note)) {
                log_line(("Outfit: " + name + ": " + why).c_str());
                return false;
            }
            log_line(("Outfit: " + name + " composed (" + std::to_string(targets.size()) + " archives)" + note).c_str());
        }
        const ArchiveName wearer = parse_archive(file);
        for (const auto &kv : targets) {
            const std::string &made = names[kv.first];
            next[borrows_hands(wearer.character, wearer.costume, made) ? made + "@" + std::to_string(wearer.costume) : made] = kv.second;
            inUse.insert(kv.second);
        }
        return true;
    } catch (const std::exception &e) { // bad_alloc in a 32-bit game: skip this pair
        log_line(("Outfit: " + name + ": " + e.what()).c_str());
        return false;
    }
}

// A costume without an outfit: its own body, or that of the mod it wears (a shuffle's: the one drawn), with its figure.
// Only the body archive is composed; false (logged) leaves the body as it is.
static bool shape_cached(int c, uint8_t id, const std::wstring &garmentPath, std::map<std::string, std::wstring> &next, std::map<std::string, std::wstring> &from,
                         std::set<std::wstring> &inUse) {
    const std::string file = body_archive(c, id);
    std::map<int, std::string> worn = mod_selection();
    auto mod = worn.find(c << 8 | id);
    figure::Figure shape = figure_choice(c, id);
    PairFiles pf;
    pf.donorMod = mod == worn.end() ? std::string() : mod->second;
    std::string name = std::string(kCharacterInfo[c].key) + " " + costume_label(c, id) + (pf.donorMod.empty() ? "" : " (" + pf.donorMod + ")");
    try {
        if (pf.open(file, true) != 0) {
            log_line(("Outfit: " + name + ": the body archive cannot be read").c_str());
            return false;
        }
        std::string key = std::string(kOutfitVersion) + "own|f" + figure::kFieldVersion + figure::format(shape) + "|" + file_identity(pf.paths[0]);
        key += pf.wear_briefs(0, briefs_choice(c, id));
        if (!garmentPath.empty())
            key += "|wgr1|" + file_identity(garmentPath);
        uint32_t h = 2166136261u;
        for (unsigned char ch : key)
            h = (h ^ ch) * 16777619u;
        char hex[16];
        snprintf(hex, sizeof hex, "%08x", h);
        std::wstring target = cache_folder() + L"\\" + wide(file.substr(0, file.size() - 4) + ".outfit." + hex + ".arc");
        if (cache_ready(target)) {
            touch(target);
        } else {
            parts_making(file);
            std::vector<uint8_t> packed;
            outfit::Unpack unpack = [&](int source, size_t index, std::vector<uint8_t> &out) {
                const ArcEntry &e = (*pf.tables[(size_t)source])[index];
                return pf.files[(size_t)source]->read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, out);
            };
            outfit::Plan plan;
            std::string why;
            if (!garmentPath.empty()) {
                File input(open_unhooked(garmentPath, false));
                LARGE_INTEGER size;
                garment::Bytes bytes;
                if (!input.ok() || !GetFileSizeEx(input.h, &size) || size.QuadPart < 88 || size.QuadPart > 5 * 1024 * 1024 ||
                    !input.read(0, (size_t)size.QuadPart, bytes))
                    return log_line("Garment: unreadable ARC"), false;
                const auto &table = pf.src[pf.src.receiver];
                const auto path = outfit::body_path(table);
                bool added = false;
                for (size_t i = 0; i < table.size(); ++i) {
                    outfit::PlanEntry e{pf.src.receiver, i, table[i], {}};
                    if (e.entry.type == kModelType && e.entry.path == path) {
                        if (added || !unpack(e.source, i, e.data) || !garment::apply(e.data, bytes))
                            return log_line(("Garment: incompatible " + file).c_str()), false;
                        e.source = -1;
                        added = true;
                    }
                    plan[""].push_back(std::move(e));
                }
                if (!added || (!shape.plain() && !figure::plan_figure(plan, pf.src, unpack, shape, why)))
                    return log_line(("Garment: " + file + " " + why).c_str()), false;
            } else if (!figure::plan_shaped(plan, pf.src, unpack, figure::Figure(), why) || !pf.plan_briefs(plan, unpack, why) ||
                       (!shape.plain() && !figure::plan_figure(plan, pf.src, unpack, shape, why))) {
                return log_line(("Outfit: " + name + ": " + why).c_str()), false;
            }
            if (!write_plan_files(pf, plan, {{"", target}}, why)) {
                log_line(("Outfit: " + name + ": " + why).c_str());
                return false;
            }
            log_line(("Outfit: " + name + " composed; figure " + figure::format(shape)).c_str());
        }
        if (!garmentPath.empty())
            log_line(("Garment: ready " + file + " " + hex).c_str());
        next[file] = target;
        from[file] = pf.donorMod.empty() ? std::wstring() : mod_file(pf.donorMod, file);
        inUse.insert(target);
        return true;
    } catch (const std::exception &e) { // bad_alloc in a 32-bit game: the body as it is
        log_line(("Outfit: " + name + ": " + e.what()).c_str());
        return false;
    }
}

static bool briefs_worn_by(int c, uint8_t id, const std::map<int, std::string> &worn, briefs::Steps &steps) {
    auto mod = worn.find(c << 8 | id);
    return mod != worn.end() && briefs_beside(mod_file(mod->second, body_archive(c, id)), steps);
}

// The tone of the wearer's neck in the head this costume has now (fit::neck_tone), read once per set of files.
static void wearer_neck(int character, uint8_t costume, float (&tone)[3]) {
    static std::map<std::string, std::array<float, 3>> known; // the parts worker's alone
    PairFiles pf;
    const std::string body = body_archive(character, costume), head = head_archive(character, costume);
    if (pf.open(body) != 0 || pf.open(body) != 1 || pf.open(head) != 2)
        return;
    for (const std::string &name : outfit::set_archive_names(*pf.tables[0]))
        if (int t = pf.open(name); t >= 0)
            pf.src.receiverSets.emplace_back(name, t);
    for (const std::string &name : outfit::head_set_names(*pf.tables[2]))
        if (int t = pf.open(name); t >= 0)
            pf.src.headSets.push_back(t);
    std::string key;
    for (const std::wstring &p : pf.paths)
        key += "|" + file_identity(p);
    auto hit = known.find(key);
    if (hit == known.end()) {
        std::vector<uint8_t> packed;
        outfit::Unpack unpack = [&](int source, size_t index, std::vector<uint8_t> &out) {
            const ArcEntry &e = (*pf.tables[(size_t)source])[index];
            return pf.files[(size_t)source]->read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, out);
        };
        float measured[3] = {};
        if (!fit::neck_tone(pf.src, unpack, measured))
            log_line(("Outfit: " + head + ": the neck's color cannot be read, the game's is used").c_str());
        hit = known.insert({key, {measured[0], measured[1], measured[2]}}).first;
    }
    std::copy(hit->second.begin(), hit->second.end(), tone);
}

// The parts worker's first step: every chosen pair composed (or found in the cache) and published, with the donor's
// hands (its arms end where its own hands begin). The files in use go into `inUse` so the cache eviction keeps them.
void outfit_pass(std::set<std::wstring> &inUse) {
    std::map<std::string, std::wstring> next, nextFrom;
    unsigned chosen = 0, ready = 0, failed = 0;
    const auto folder = game_folder() + L"Wardrobe\\_garments\\";
    const bool hasGarments = GetFileAttributesW(folder.c_str()) != INVALID_FILE_ATTRIBUTES;
    const auto worn = mod_selection();
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            uint8_t id = kCharacterInfo[c].costumes[i].id;
            int donor;
            uint8_t donorCostume;
            std::string mod;
            if (!outfit_choice(c, id, donor, donorCostume, &mod)) {
                if (!figure::shapeable(c))
                    continue;
                std::wstring garmentPath;
                if (hasGarments && !worn.count(c << 8 | id)) {
                    auto path = folder + wide(body_archive(c, id));
                    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
                        garmentPath = path;
                }
                briefs::Steps steps;
                briefs::Look look = briefs_choice(c, id);
                if (!garmentPath.empty() || !figure_choice(c, id).plain() || (!look.plain() && briefs_worn_by(c, id, worn, steps) && !(steps.within(look) == steps.own)))
                    chosen++, shape_cached(c, id, garmentPath, next, nextFrom, inUse) ? ready++ : failed++;
                continue;
            }
            chosen++;
            const struct Forget {
                ~Forget() { toned.clear(); }
            } forget;
            std::string tag = outfit::texture_tag(c, id);
            std::string name = kCharacterInfo[c].key + std::string(" ") + costume_label(c, id) + " <- " + kCharacterInfo[donor].key + " " +
                               costume_label(donor, donorCostume) + (mod.empty() ? "" : " (" + mod + ")");
            int madeOn = mod.empty() ? -1 : mod_body(mod);
            if (madeOn < 0 && fit::woman(c) >= 0 && fit::woman(donor) >= 0) // the game's costumes, and mods that do not say: the donor's own
                madeOn = fit::made_on(donor, donorCostume);
            fit::Fits fits;
            if (madeOn >= 0) {
                fits.first = madeOn, fits.second = c;
                if (fit::woman(madeOn) >= 0 && fit::woman(c) >= 0 && fit::woman(madeOn) != fit::woman(c))
                    wearer_neck(c, id, fits.neck);
            }
            const uint8_t neck = carries_deborah(c, id) ? 0x00 : id; // that costume has the first one's head
            std::vector<std::pair<std::string, std::string>> hands;
            std::map<std::string, std::wstring> handFiles;
            for (bool left : {true, false}) { // a hand that fails keeps the receiver's own (logged), its states in the sets too
                std::string own = hand_archive(c, id, left), theirs = hand_archive(donor, donorCostume, left);
                if (compose_cached(own, theirs, "", -1, true, figure::Figure(), tag, name + (left ? " left hand" : " right hand"), handFiles, inUse, {},
                                   mod, body_archive(donor, donorCostume), 0, "", fits))
                    hands.push_back({own, theirs});
                else
                    failed++;
            }
            if (!compose_cached(body_archive(c, id), body_archive(donor, donorCostume), head_archive(c, id),
                                outfit_worn_cut(c, neck, donor, donorCostume, mod),
                                outfit_tuck(c, neck, donor, donorCostume),
                                figure_choice(c, id), tag, name, next, inUse, hands, mod, "",
                                mod.empty() ? outfit_chest(c, neck, donor, donorCostume) : 0, head_archive(donor, donorCostume),
                                fits, briefs_choice(c, id))) {
                failed++;
                continue;
            }
            ready++;
            next.insert(handFiles.begin(), handFiles.end());
        }
    char line[96];
    snprintf(line, sizeof line, chosen ? "%u chosen, %u ready%s" : "none chosen", chosen, ready, failed ? ", some failed: see the log" : "");
    EnterCriticalSection(&outfitLock);
    composed.swap(next);
    shapedFrom.swap(nextFrom);
    status = line;
    LeaveCriticalSection(&outfitLock);
}

// Figures on the game side (figures.h): [Figures] rows ("05.Sherry=Omake00") choose the costume a figure's player
// shows. The parts worker composes figNN.arc with fig_main's model paths moved to that costume (Wardrobe\_cache) and
// then sets the costume byte of the figure's rows in the game's table; the CreateFile hook (mods.cpp) serves the
// archive. The costume's own archives load under their usual names, so its mod, outfit and colors come along. It
// shows the next time the figure is opened. Off when the table or the loader is not the expected one.
#include <algorithm>
#include <cstdio>
#include "archive_files.h"
#include "figures.h"
#include "outfit.h"
#include "resolve.h"

static const size_t kTableRows = 186;
static const uint32_t kTableHash = 0xb4bd7319; // FNV-1a of the 186 rows and the end mark as shipped
static const char *const kFigureVersion = "f1|";
static const uint16_t kEventFace = 11; // table kind: the shipped costume's accessory head archive (event face)
static CRITICAL_SECTION figureLock; // composed, status, wanted
static std::map<std::string, std::wstring> composed; // "figNN.arc" -> composed file
static std::map<std::string, std::wstring> faces;    // accessory head archive -> its event face cut at the neck
static std::map<std::string, std::wstring> storyFaces; // "<head or accessory head>|<body archive>": the same, for a costume with an outfit
static std::map<std::string, std::wstring> modFaces;   // "<head or accessory head>|<body archive>": with the cutscene head of the mod on that costume
static std::string wornBody[kCharacters];              // the body archive of the head last opened from an outfit, else empty
static DWORD wornAt[kCharacters];                      // when it was opened (GetTickCount)
static std::string status = "none chosen";
static std::vector<figures::Row> shipped; // the rows as the game has them (empty: figures off)
static struct LockInit {
    LockInit() { InitializeCriticalSection(&figureLock); }
} lockInit;
template <typename F> static auto locked(F f) {
    EnterCriticalSection(&figureLock);
    auto out = f();
    LeaveCriticalSection(&figureLock);
    return out;
}

bool figures_start() {
    const uint8_t *table = (const uint8_t *)exe.figureTable;
    if (!exe.ok(Group::Figures) || !readable(table, kTableRows * 8 + 2))
        return log_line("Figures: the figure table was not found; figures keep their costumes"), false;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < kTableRows * 8 + 2; i++)
        h = (h ^ table[i]) * 16777619u;
    if (h != kTableHash) {
        log_line("Figures: the figure table differs; figures keep their costumes");
        return false;
    }
    shipped = figures::rows_of((const uint16_t *)exe.figureTable, kTableRows + 1);
    return true;
}
bool figures_ready() { return !shipped.empty(); }
// The figures that show a player: (figure, character, costume as shipped), once per figure and character.
std::vector<std::array<int, 3>> figure_players() {
    std::vector<std::array<int, 3>> out;
    for (const figures::Row &r : shipped)
        if (r.kind == figures::kPlayer && r.a < kCharacters) {
            std::array<int, 3> v{r.figure, r.a, r.b};
            bool seen = false;
            for (const auto &o : out)
                seen = seen || (o[0] == v[0] && o[1] == v[1]);
            if (!seen)
                out.push_back(v);
        }
    return out;
}
static std::string figure_key(int figure, int character) {
    char key[24];
    snprintf(key, sizeof key, "%02d.%s", figure, kCharacterInfo[character].key);
    return key;
}
// The costume chosen for a figure's character, or -1 (as the game has it).
int figure_choice(int figure, int character) {
    std::string v = lower(ini_get("Figures", figure_key(figure, character)));
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        if (lower(kCharacterInfo[character].costumes[i].suffix) == v)
            return kCharacterInfo[character].costumes[i].id;
    return -1;
}
static volatile LONG reloadWanted = 0, reloadAt = 0; // GetTickCount() | 1 when armed, else 0
static int viewer_figure();
void set_figure_choice(int figure, int character, int costume) {
    const CostumeInfo *info = costume < 0 ? nullptr : find_costume(character, (uint8_t)costume);
    std::string v = info ? info->suffix : "";
    ini_put("Figures", figure_key(figure, character), info ? &v : nullptr);
    save_settings();
    if (viewer_figure() == figure)
        InterlockedExchange(&reloadWanted, 1);
    parts_changed();
}
std::wstring figure_serve(const std::string &file) {
    return locked([&] {
        auto hit = composed.find(file);
        return hit == composed.end() ? std::wstring() : hit->second;
    });
}
// The accessory head archive a dressed figure's kind 11 row brings, its event face cut below the head's own neck
// (figure_pass), while the viewer loads or shows a figure; else empty.
std::wstring figure_face_serve(const std::string &file) {
    if (!figure_viewer_active())
        return {};
    return locked([&] {
        auto hit = faces.find(file);
        return hit == faces.end() ? std::wstring() : hit->second;
    });
}
// A cutscene loads the event face from the stage costume's accessory head archive (Helena Usa's, while she wears
// Extra 2), which no outfit composes: its skin, down over the chest, came through the outfit's clothes. While the
// character's head was last opened from an outfit, that archive is served with the face tucked under that outfit's body.
void note_head_open(const std::string &file, bool outfit) {
    ArchiveName a = parse_archive(file);
    std::string low = lower(file);
    if (a.character >= 0 && low.compare(5, 4, "head") == 0)
        locked([&] {
            // A chapter loads the worn costume and its own (Helena EX1 from an outfit, then Asia for the cutscenes, 0.2 s
            // later): the shipped head opened with an outfit's keeps the outfit's body for the cutscene face.
            // ponytail: a 5 s window, not the game's load phase
            DWORD now = GetTickCount();
            if (outfit)
                wornBody[a.character] = low.substr(0, 5) + low.substr(9), wornAt[a.character] = now;
            else if (now - wornAt[a.character] > 5000)
                wornBody[a.character].clear();
            return 0;
        });
}
// The head archives of the chapter's own costume while another is worn (unworn_in_campaign), for cutscenes: the worn
// costume's mod brings a cutscene head, so it is that one; else the game's, fitted to the worn costume's outfit.
std::wstring stage_head_serve(const std::string &file) {
    const ArchiveName a = parse_archive(file);
    if (a.character < 0 || a.character >= kCharacters || !find_costume(a.character, story_choice(a.character)))
        return {};
    const std::string key = lower(file) + "|" + body_archive(a.character, story_choice(a.character));
    return locked([&] {
        auto mod = modFaces.find(key), own = storyFaces.find(key);
        return mod != modFaces.end() ? mod->second : own != storyFaces.end() ? own->second : std::wstring();
    });
}
std::wstring story_face_serve(const std::string &file) {
    ArchiveName a = parse_archive(file);
    if (a.character < 0 || lower(file).compare(5, 6, "achead")) // a gameplay head: stage_head_serve only
        return {};
    return locked([&] {
        auto hit = wornBody[a.character].empty() ? storyFaces.end() : storyFaces.find(lower(file) + "|" + wornBody[a.character]);
        return hit == storyFaces.end() ? std::wstring() : hit->second;
    });
}
std::map<std::string, std::wstring> figure_files() {
    return locked([&] { return composed; });
}
std::string figure_status() {
    return locked([&] { return status; });
}

// ---- Composing (parts worker) ----
static std::wstring game_file(const std::string &file) {
    std::wstring variant;
    return source_of(file, {}, variant);
}
static bool table_of(const std::string &file, std::vector<ArcEntry> &out) {
    std::wstring path = game_file(file);
    File f(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false));
    uint64_t size;
    return f.ok() && read_table(f, out, size);
}
static const char *const kParts[figures::kRoles] = {"", "head", "achead", "handleft", "handright"};
static void roles(int c, uint8_t costume, std::string (&out)[figures::kRoles]) {
    const CostumeInfo *info = find_costume(c, costume);
    char cc[4];
    snprintf(cc, sizeof cc, "%02d", c);
    for (int k = 0; k < figures::kRoles; k++) {
        std::vector<ArcEntry> t;
        out[k] = info && table_of(lower("upl" + std::string(cc) + kParts[k] + kCharacterInfo[c].name + info->suffix + ".arc"), t) ? outfit::body_path(t) : "";
    }
}
// What a figure archive becomes when its character wears `costume`: the SDL rewritten, or false with `why`.
struct FigurePlan {
    std::wstring figPath;
    std::vector<ArcEntry> entries;
    std::vector<uint8_t> sdl;
    std::map<std::string, std::string> paths;
    std::vector<std::pair<std::string, ArcEntry>> carried; // (archive, texture): what the figure's materials lack now
};
static bool load_figure(int figure, FigurePlan &p, std::string &why) {
    char name[16];
    snprintf(name, sizeof name, "fig%02d.arc", figure);
    p.figPath = game_file(name);
    File f(p.figPath.empty() ? INVALID_HANDLE_VALUE : open_unhooked(p.figPath, false));
    uint64_t size;
    if (!f.ok() || !read_table(f, p.entries, size))
        return why = "the figure archive cannot be read", false;
    std::vector<uint8_t> packed;
    for (const ArcEntry &e : p.entries)
        if (e.type == figures::kSdlType && !(f.read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, p.sdl)))
            return why = "the figure's scheduler cannot be read", false;
    return !p.sdl.empty() || (why = "the figure has no scheduler", false);
}
// The textures the figure archive's own materials name that the shipped costume brought and `to` does not: fig50's
// event face material names pl0100_00eye_s_BM, which only Helena Asia's head archive carries (fig01 carries it
// itself), so worn as Usa the game stopped with "Failed open file". Those come along from the shipped costume, and so
// do its cloth files: the game still loads the shipped costume's (its list in the exe: Sherry Europe's names
// soft\chara\pl\plcommon\pl_common), which fig05 worn as Monitor (pl0510 only) did not have: "Failed open file".
static void carry_textures(FigurePlan &p, int c, uint8_t from, uint8_t to) {
    std::set<std::string> have; // textures and cloth files (their paths differ)
    auto carried = [](const ArcEntry &e) { return e.type == kTexType || e.type == outfit::kSoftType; };
    for (const ArcEntry &e : p.entries)
        if (carried(e))
            have.insert(lower(e.path));
    for (const auto &x : p.carried)
        have.insert(lower(x.second.path));
    std::map<std::string, int> inSets; // one state of a texture set is loaded: only what every state holds is there
    int sets = 0;
    for (const CostumeArchive &x : costume_archives(c, to)) {
        std::vector<ArcEntry> t;
        if (!table_of(x.file, t))
            continue;
        bool set = x.file.compare(0, 6, "upltex") == 0;
        sets += set;
        std::set<std::string> held;
        for (const ArcEntry &e : t)
            if (carried(e))
                held.insert(lower(e.path));
        for (const std::string &path : held)
            if (!set)
                have.insert(path);
            else
                inSets[path]++;
    }
    for (const auto &kv : inSets)
        if (kv.second == sets)
            have.insert(kv.first);
    std::set<std::string> want;
    File f(open_unhooked(p.figPath, false));
    std::vector<uint8_t> packed, data;
    for (const ArcEntry &e : p.entries) {
        outfit::Mrl m;
        if (e.type != figures::kMrlType || !f.ok() || !f.read(e.offset, e.packed, packed) ||
            !zlib_inflate(packed.data(), packed.size(), e.size, data) || !m.parse(data))
            continue;
        for (uint32_t i = 0; i < m.texs; i++)
            if (!have.count(lower(m.texture(i))))
                want.insert(lower(m.texture(i)));
    }
    for (const CostumeArchive &x : costume_archives(c, from)) {
        std::vector<ArcEntry> t;
        if (!table_of(x.file, t))
            continue;
        for (const ArcEntry &e : t)
            if ((e.type == kTexType && want.erase(lower(e.path))) ||
                (e.type == outfit::kSoftType && have.insert(lower(e.path)).second))
                p.carried.push_back({x.file, e});
    }
}
// One character of a loaded figure moved from costume `from` to `to` (its paths in p.sdl).
static bool wear_on(FigurePlan &p, int c, uint8_t from, uint8_t to, std::string &why) {
    char prefix[32];
    snprintf(prefix, sizeof prefix, "data\\chara\\pl\\pl%02d00\\", c);
    std::vector<figures::Ref> refs = figures::refs_of(p.sdl, prefix);
    std::string a[figures::kRoles], b[figures::kRoles];
    roles(c, from, a), roles(c, to, b);
    std::set<std::string> have;
    auto add = [&](const std::vector<ArcEntry> &v) {
        for (const ArcEntry &e : v)
            if (e.type == kModelType || (e.type == figures::kMrlType && e.size > 28)) // 28 bytes: a texture set's stub
                have.insert(std::to_string(e.type) + "|" + lower(e.path));
    };
    for (const CostumeArchive &x : costume_archives(c, to)) {
        std::vector<ArcEntry> t;
        if (table_of(x.file, t))
            add(t);
    }
    add(p.entries);
    std::map<std::string, std::string> paths;
    if (!figures::plan_paths(refs, a, b, have, paths, why))
        return false;
    if (!figures::rewrite(p.sdl, refs, paths))
        return why = "a path changed length", false;
    p.paths.insert(paths.begin(), paths.end());
    carry_textures(p, c, from, to);
    return true;
}
// Whether a figure's character can wear a costume (panel), with why not.
bool figure_can_wear(int figure, int character, int costume, std::string &why) {
    for (const auto &v : figure_players())
        if (v[0] == figure && v[1] == character) {
            FigurePlan p;
            return v[2] == costume || (load_figure(figure, p, why) && wear_on(p, character, (uint8_t)v[2], (uint8_t)costume, why));
        }
    return why = "not a figure of that character", false;
}
static bool compose(const FigurePlan &p, const std::wstring &target, std::string &why) {
    File in(open_unhooked(p.figPath, false), p.figPath);
    std::vector<outfit::PlanEntry> plan;
    for (size_t k = 0; k < p.entries.size(); k++)
        plan.push_back(p.entries[k].type == figures::kSdlType ? outfit::PlanEntry{-1, 0, p.entries[k], p.sdl} : outfit::PlanEntry{0, k, p.entries[k], {}});
    for (const auto &x : p.carried) { // whole files, so read and stored as new data
        File from(open_unhooked(game_file(x.first), false));
        std::vector<uint8_t> packed, data;
        if (!from.ok() || !from.read(x.second.offset, x.second.packed, packed) || !zlib_inflate(packed.data(), packed.size(), x.second.size, data))
            return why = "a texture of the figure cannot be read from " + x.first, false;
        plan.push_back(outfit::PlanEntry{-1, 0, x.second, data});
    }
    outfit::Sources src;
    src.tables = {&p.entries};
    ArcWriter out(target);
    if (!in.ok() ||
        !outfit::write_plan(
            plan, src, [&](int, size_t at, size_t n, std::vector<uint8_t> &b) { return out.copy(in, at, n, b); },
            [&](const uint8_t *q, size_t n) { return out.write(q, n); }) ||
        !out.finish())
        return why = "the cache file could not be written (disk full?)", false;
    return true;
}
// A figure's event face (kind 11 rows: data\event\face\plCC00\cs_plCC00 in the shipped costume's accessory head
// archive) reaches down over the chest (Helena Usa's to y 137.8, Sherry Europe's to 141.7), under the shipped body's
// collar. Worn with another costume's body (an outfit's open neckline) it covered the chest like a plate, so it is
// tucked under the worn body's skin (outfit::tuck_cover, as an outfit's head): nothing is taken away. Cut at a fixed
// y 148 instead, Sherry's neck was gone above Sherry EX1's body (its skin ends at 145.9).
static bool event_face(const std::string &path) { // data\event\face\plCC00\cs_plCC00, not its eyes or hair
    std::string low = lower(path), name = low.substr(low.find_last_of('\\') + 1);
    return low.find("\\event\\face\\") != std::string::npos && name.size() == 9 && name.compare(7, 2, "00") == 0;
}
// The worn body archive's player model as the game is served it (an outfit's, a mod's or the game's) and its material
// file (none for a stub: texture-set costumes); null when it cannot be read. The parts worker's alone, good until the next call.
struct ServedBody {
    std::string id;
    outfit::Model body;
    outfit::Mrl mrl;
    bool haveMrl = false;
};
static const ServedBody *served_body(const std::string &bodyFile) {
    std::wstring variant, path = source_of(bodyFile, mod_redirects(), variant);
    const std::string identity = path.empty() ? std::string() : file_identity(path);
    static ServedBody last; // every head of a character is fitted to the same body in turn
    if (!identity.empty() && identity == last.id)
        return &last;
    File in(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false));
    std::vector<ArcEntry> entries;
    uint64_t size;
    if (!in.ok() || !read_table(in, entries, size))
        return nullptr;
    last = ServedBody();
    std::string model = outfit::body_path(entries);
    std::vector<uint8_t> packed, data;
    bool haveBody = false;
    for (const ArcEntry &e : entries)
        if (e.path == model && (e.type == kModelType || e.type == outfit::kMrlType) && in.read(e.offset, e.packed, packed) &&
            zlib_inflate(packed.data(), packed.size(), e.size, data)) {
            if (e.type == kModelType)
                haveBody = last.body.parse(data);
            else
                last.haveMrl = last.mrl.parse(data);
        }
    if (haveBody)
        last.id = identity;
    return haveBody ? &last : nullptr;
}
// The cache file of `file` made from `identity` ("<archive>.face.<hash>.arc").
static std::wstring face_target(const std::string &file, const std::string &identity) {
    uint32_t h = 2166136261u;
    for (unsigned char ch : identity)
        h = (h ^ ch) * 16777619u;
    char hex[16];
    snprintf(hex, sizeof hex, "%08x", h);
    return cache_folder() + L"\\" + wide(file.substr(0, file.size() - 4) + ".face." + hex + ".arc");
}
// `plan` written to `target` (through a .tmp file) from the open archives `in` with their `tables`.
static bool write_cache(const std::wstring &target, const std::vector<outfit::PlanEntry> &plan, const std::vector<File *> &in,
                        const std::vector<const std::vector<ArcEntry> *> &tables, std::string &why) {
    outfit::Sources src;
    src.tables = tables;
    ArcWriter out(target);
    if (outfit::write_plan(
            plan, src, [&](int from, size_t at, size_t n, std::vector<uint8_t> &b) { return out.copy(*in[(size_t)from], at, n, b); },
            [&](const uint8_t *q, size_t n) { return out.write(q, n); }) &&
        out.finish())
        return true;
    return why = "the cache file could not be written (disk full?)", false;
}
static bool read_entry(File &in, const ArcEntry &e, std::vector<uint8_t> &data) {
    std::vector<uint8_t> packed;
    return in.read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, data);
}
static bool has_event_face(const std::vector<ArcEntry> &entries) {
    return std::any_of(entries.begin(), entries.end(), [](const ArcEntry &e) { return e.type == kModelType && event_face(e.path); });
}
static std::string head_file(int c, const CostumeInfo &costume, bool accessory) {
    char cc[4];
    snprintf(cc, sizeof cc, "%02d", c);
    return lower("upl" + std::string(cc) + (accessory ? "achead" : "head") + kCharacterInfo[c].name + costume.suffix + ".arc");
}
// The materials of the campaign head in an archive (costumes.h stage_head), empty without one.
static std::set<uint32_t> stage_head_materials(File &in, const std::vector<ArcEntry> &entries) {
    std::set<uint32_t> out;
    std::vector<uint8_t> data;
    outfit::Model m;
    for (const ArcEntry &e : entries)
        if (e.type == kModelType && stage_head(e.path) >= 0 && read_entry(in, e, data) && m.parse(data))
            for (uint32_t i = 0; i < m.materials; i++)
                out.insert(m.material_hash(i));
    return out;
}
// The game's `file` with the files of the mod's archive `modPath` over its own, as next[key].
static bool merge_head(const std::string &file, const std::wstring &modPath, const std::string &key, std::map<std::string, std::wstring> &next,
                       std::set<std::wstring> &inUse, std::string &why) {
    std::wstring path = game_file(file);
    File base(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false), path), over(open_unhooked(modPath, false), modPath);
    std::vector<ArcEntry> a, b;
    uint64_t size;
    if (!base.ok() || !over.ok() || !read_table(base, a, size) || !read_table(over, b, size))
        return why = file + " or its mod's cannot be read", false;
    if (file.compare(5, 6, "achead") == 0) {
        if (!has_event_face(a))
            return why.clear(), false; // an extra costume's: no cutscene asks it for one
    } else { // the game's texture sets dress it: only a model with the same materials
        const std::set<uint32_t> own = stage_head_materials(base, a);
        if (own.empty() || own != stage_head_materials(over, b))
            return why.clear(), false;
    }
    std::wstring target = face_target(file, "mod1|" + file_identity(path) + "|" + file_identity(modPath));
    if (cache_ready(target))
        touch(target);
    else if (parts_making(key.substr(key.find('|') + 1)), !write_cache(target, outfit::merge_archives(a, b), {&base, &over}, {&a, &b}, why))
        return false;
    else
        log_line(("Mods: " + file + ": the cutscene head of " + utf8(modPath.substr(mods_folder().size() + 1))).c_str());
    return next[key] = target, inUse.insert(target), true;
}
// The skin of the campaign head `head`, whose materials are in texture sets (the first state's; none: not found).
static std::set<uint32_t> stage_head_skin(File &in, const std::vector<ArcEntry> &entries) {
    std::vector<std::vector<ArcEntry>> tables{entries};
    std::vector<std::wstring> paths;
    for (const std::string &name : outfit::head_set_names(entries)) {
        std::vector<ArcEntry> t;
        if (table_of(name, t))
            tables.push_back(t), paths.push_back(game_file(name));
    }
    outfit::Sources src;
    src.head = 0;
    for (size_t i = 0; i < tables.size(); i++) {
        src.tables.push_back(&tables[i]);
        if (i)
            src.headSets.push_back((int)i);
    }
    auto unpack = [&](int t, size_t i, std::vector<uint8_t> &out) {
        if (!t)
            return read_entry(in, tables[0][i], out);
        File set(open_unhooked(paths[(size_t)t - 1], false));
        return set.ok() && read_entry(set, tables[(size_t)t][i], out);
    };
    outfit::Model head;
    outfit::Mrl mrl;
    return outfit::head_model(src, unpack, head, mrl) < 0 ? std::set<uint32_t>() : outfit::head_skin(head, mrl);
}
// `file` (an accessory head archive, or a campaign head's) with its event face or campaign head tucked under
// `bodyFile`'s body, as next[key]. False with an empty `why` when it has neither.
static bool tuck_face(const std::string &file, const std::string &bodyFile, const std::string &key, std::map<std::string, std::wstring> &next,
                      std::set<std::wstring> &inUse, std::string &why) {
    std::wstring path = game_file(file);
    File in(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false), path);
    std::vector<ArcEntry> entries;
    uint64_t size;
    if (!in.ok() || !read_table(in, entries, size))
        return why = file + " cannot be read", false;
    const bool accessory = file.compare(5, 6, "achead") == 0;
    const std::string headPath = accessory ? std::string() : outfit::body_path(entries);
    auto fitted = [&](const ArcEntry &e) { return e.type == kModelType && (accessory ? event_face(e.path) : e.path == headPath); };
    if (accessory ? !has_event_face(entries) : stage_head(headPath) < 0)
        return why.clear(), false; // nothing to tuck
    const ServedBody *on = served_body(bodyFile);
    if (!on)
        return why = bodyFile + " cannot be read", false;
    ArchiveName worn = parse_archive(bodyFile);
    int donor;
    uint8_t donorCostume;
    std::string mod;
    double below = outfit::kNoGraft;
    if (worn.character >= 0 && worn.costume >= 0 && outfit_choice(worn.character, (uint8_t)worn.costume, donor, donorCostume, &mod)) {
        float cut = outfit_worn_cut(worn.character, (uint8_t)worn.costume, donor, donorCostume, mod);
        if (!accessory && mod.empty() && !outfit_tuck(worn.character, (uint8_t)worn.costume, donor, donorCostume))
            return why.clear(), false; // a checked pair whose head stays as it is
        below = mod.empty() && outfit_chest(worn.character, (uint8_t)worn.costume, donor, donorCostume) > 0 ? 0 : cut >= 0 ? cut : below; // the receiver's own neck is above a graft's cut: the face fits it
    }
    const bool man = worn.character >= 0 && worn.costume >= 0 && outfit_on_man(worn.character, (uint8_t)worn.costume);
    std::string name = "face7|" + file_identity(path) + "|" + on->id + "|" + std::to_string(below) + (man ? "|m1" : "");
    std::wstring target = face_target(file, name);
    if (cache_ready(target)) {
        touch(target);
        return next[key] = target, inUse.insert(target), true;
    }
    parts_making(bodyFile);
    std::vector<outfit::PlanEntry> plan;
    for (size_t k = 0; k < entries.size(); k++) {
        const ArcEntry &e = entries[k];
        std::vector<uint8_t> data;
        if (!fitted(e)) {
            plan.push_back(outfit::PlanEntry{0, k, e, {}});
            continue;
        }
        outfit::Model face;
        if (!read_entry(in, e, data) || !face.parse(data))
            return why = "the face in " + file + " cannot be read", false;
        std::set<uint32_t> skin = accessory || man ? std::set<uint32_t>() : stage_head_skin(in, entries);
        for (uint32_t m = 0; (accessory || man) && m < face.materials; m++)
            skin.insert(m); // an event face is skin only, and a man's necklace goes under too
        if (skin.empty())
            return why = "the head in " + file + " has no skin material", false;
        if (outfit::seat_head(data, skin, on->body, on->haveMrl ? &on->mrl : nullptr, below, man ? outfit::kMansNeck : outfit::Neck()) < 0)
            return why = "the face in " + file + " left its model box", false;
        plan.push_back(outfit::PlanEntry{-1, 0, e, data});
    }
    if (!write_cache(target, plan, {&in}, {&entries}, why))
        return false;
    log_line(("Figures: " + file + ": the face tucked under " + bodyFile).c_str());
    return next[key] = target, inUse.insert(target), true;
}
// The parts worker's step: every chosen figure composed (or found in the cache) and published, then the table's
// costume bytes set (those not chosen, or not composed, back to the game's).
void figure_pass(std::set<std::wstring> &inUse) {
    if (shipped.empty())
        return;
    std::map<std::string, std::wstring> next, nextFaces;
    std::map<std::pair<int, int>, int> wear; // (figure, character) -> costume to load
    std::map<int, std::vector<std::array<int, 3>>> byFigure; // figure -> (character, shipped costume, chosen costume)
    for (const auto &v : figure_players()) {
        int to = figure_choice(v[0], v[1]);
        if (to >= 0 && to != v[2])
            byFigure[v[0]].push_back({v[1], v[2], to});
    }
    unsigned chosen = (unsigned)byFigure.size(), ready = 0, failed = 0;
    for (const auto &fig : byFigure) { // a figure of two players: both moved in one archive
        std::string why, name = "Figure " + std::to_string(fig.first);
        try {
            FigurePlan p;
            bool ok = load_figure(fig.first, p, why);
            for (const auto &w : fig.second)
                ok = ok && wear_on(p, w[0], (uint8_t)w[1], (uint8_t)w[2], why);
            if (!ok) {
                failed++, log_line(("Figures: " + name + ": " + why).c_str());
                continue;
            }
            std::string key = std::string(kFigureVersion) + file_identity(p.figPath);
            for (const auto &kv : p.paths)
                key += "|" + kv.first + ">" + kv.second;
            for (const auto &x : p.carried)
                key += "|+" + x.first + ":" + x.second.path;
            uint32_t h = 2166136261u;
            for (unsigned char ch : key)
                h = (h ^ ch) * 16777619u;
            char file[16], hex[48];
            snprintf(file, sizeof file, "fig%02d.arc", fig.first);
            snprintf(hex, sizeof hex, "fig%02d.fig.%08x.arc", fig.first, h);
            std::wstring target = cache_folder() + L"\\" + wide(hex);
            if (cache_ready(target))
                touch(target);
            else if (parts_making(body_archive(fig.second[0][0], (uint8_t)fig.second[0][2])), !compose(p, target, why)) {
                failed++, log_line(("Figures: " + name + ": " + why).c_str());
                continue;
            }
            next[file] = target, inUse.insert(target), ready++;
            for (const auto &w : fig.second) {
                wear[{fig.first, w[0]}] = w[2];
                for (const figures::Row &r : shipped) // its event face, cut at the neck
                    if (r.figure == fig.first && r.kind == kEventFace && r.a == w[0]) {
                        const CostumeInfo *info = find_costume(w[0], (uint8_t)r.b);
                        char cc[4];
                        snprintf(cc, sizeof cc, "%02d", w[0]);
                        std::string ac = info ? lower("upl" + std::string(cc) + "achead" + kCharacterInfo[w[0]].name + info->suffix + ".arc") : "";
                        // ponytail: one face per accessory head archive (the first figure's body); figures sharing one show one at a time
                        if (!ac.empty() && !nextFaces.count(ac) && !tuck_face(ac, body_archive(w[0], (uint8_t)w[2]), ac, nextFaces, inUse, why) &&
                            !why.empty())
                            log_line(("Figures: " + name + ": " + why).c_str());
                    }
            }
        } catch (const std::exception &e) {
            failed++, log_line(("Figures: " + name + ": " + e.what()).c_str());
        }
    }
    // The head archives of every costume of a character, for cutscenes under each costume with an outfit (nextStory) or
    // with a mod that brings a cutscene head (nextMods).
    std::map<std::string, std::wstring> nextStory, nextMods;
    const std::map<std::string, std::wstring> redirects = mod_redirects();
    for (int c = 0; c < kCharacters; c++)
        for (int k = 0; k < kCharacterInfo[c].costumeCount; k++) {
            int donor;
            const CostumeInfo &worn = kCharacterInfo[c].costumes[k];
            uint8_t donorCostume;
            const bool outfitWorn = outfit_choice(c, worn.id, donor, donorCostume);
            std::wstring modHead[2]; // accessory head, head: the mod's
            for (int i = 0; i < 2 && !outfitWorn; i++)
                if (auto hit = redirects.find(head_file(c, worn, i == 0)); hit != redirects.end() && hit->second.compare(0, mods_folder().size(), mods_folder()) == 0)
                    modHead[i] = hit->second;
            if (!modHead[0].empty()) {
                File f(open_unhooked(modHead[0], false));
                std::vector<ArcEntry> t;
                uint64_t size;
                if (!f.ok() || !read_table(f, t, size) || !has_event_face(t))
                    modHead[0].clear();
            }
            if (!outfitWorn && (modHead[0].empty() || is_carla(c, worn.id)))
                continue;
            const std::string body = body_archive(c, worn.id);
            for (int i = 0; i < kCharacterInfo[c].costumeCount; i++)
                for (int part = 0; part < 2; part++) {
                    const CostumeInfo &stage = kCharacterInfo[c].costumes[i];
                    const std::string file = head_file(c, stage, part == 0);
                    std::string why;
                    if ((part && (stage.id == worn.id || is_carla(c, stage.id) || is_carla(c, worn.id))) || game_file(file).empty())
                        continue; // the worn costume's own head is the outfit's or the mod's
                    if (outfitWorn ? !tuck_face(file, body, file + "|" + body, nextStory, inUse, why)
                                   : stage.id != worn.id && !is_carla(c, stage.id) && !modHead[part].empty() &&
                                         !merge_head(file, modHead[part], file + "|" + body, nextMods, inUse, why))
                        if (!why.empty())
                            log_line(((outfitWorn ? "Outfit: " : "Mods: ") + why).c_str());
                }
        }
    locked([&] { return composed.swap(next), faces.swap(nextFaces), storyFaces.swap(nextStory), modFaces.swap(nextMods), 0; });
    uint16_t *table = (uint16_t *)exe.figureTable;
    DWORD old;
    if (VirtualProtect(table, kTableRows * 8, PAGE_READWRITE, &old)) {
        for (size_t i = 0; i < shipped.size(); i++) {
            const figures::Row &r = shipped[i];
            auto w = wear.find({r.figure, r.a});
            table[i * 4 + 3] = r.kind == figures::kPlayer && w != wear.end() ? (uint16_t)w->second : r.b;
        }
        VirtualProtect(table, kTableRows * 8, old, &old);
    }
    char line[96];
    snprintf(line, sizeof line, chosen ? "%u chosen, %u ready%s" : "none chosen", chosen, ready, failed ? ", some failed: see the log" : "");
    locked([&] { return status = line, 0; });
}

// ---- The open figure shown again (figure viewer, state machine 0x9fb3d0 on its object, state byte +0x38) ----
// A change the textures cannot show (outfit, body shape, wear, mod, a figure's costume) shows when the figure loads
// again. The viewer's own pose switch (0x9f6f50, asked every frame while a figure is shown, state 0x28) does that for
// another figure number: it lets the figure's objects (0x9f3de0) and resources (group 7, 0x588280) go, then the
// viewer loads +0x240 (state 0x1e). Soon after the worker has made the files, the switch is made to the same figure.
// Only the call at 0x9fb3d0's viewing state calls Wardrobe instead (the game's functions stay as they are: other mods
// such as FusionFix find them by their bytes).
static const DWORD kReloadWindow = 3000;
static volatile DWORD figureLoadAt = 0;
static volatile LONG reloadStarted = 0, loadIsReload = 0; // the viewer's next load, its last one: Wardrobe's own
static bool take(volatile LONG &at) {
    LONG was = at;
    return was && GetTickCount() - (DWORD)was < kReloadWindow && InterlockedCompareExchange(&at, 0, was) == was;
}
static BYTE *volatile viewer;           // the figure viewer, seen viewing a figure (state 0x28) ...
static volatile DWORD viewerSeen = 0; // ... at this time
int figure_open() {
    BYTE *v = viewer;
    return v && GetTickCount() - viewerSeen < 500 && readable(v + 0x240, 4) ? *(int *)(v + 0x240) : -1; // +0x240: the figure it loaded (0x9fb9c1)
}
// Auto-rotate off ([Panel] FigureAutoRotate=0): the viewer spins the figure (+0x278 += 0.3 at 0x9f8559) once its idle
// timer +0x294 (seconds, set to 10 at 0x9f8541 when the player turns it, counted down at 0x9f717f) runs out; the timer
// is kept full instead of changing the game's code (UI Speed Tweaks finds the spin by its bytes). FigureRotateSpeed
// (times the game's) and FigureRotateDelay (seconds) are made on the same two numbers (figures.h spin_frame).
bool figure_auto_rotate() { return ini_get("Panel", "FigureAutoRotate") != "0"; }
void set_figure_auto_rotate(bool on) {
    std::string off = "0";
    ini_put("Panel", "FigureAutoRotate", on ? nullptr : &off);
}
float figure_rotate_speed() { return figures::setting(ini_get("Panel", "FigureRotateSpeed"), figures::kSpeedMin, figures::kSpeedMax, 1); }
float figure_rotate_delay() { return figures::setting(ini_get("Panel", "FigureRotateDelay"), 0, figures::kDelayMax, figures::kGameDelay); }
void set_figure_rotate(float speed, float delay) {
    char a[16], b[16];
    snprintf(a, sizeof a, "%.2f", speed), snprintf(b, sizeof b, "%.0f", delay);
    const std::string s = a, d = b;
    ini_put("Panel", "FigureRotateSpeed", s == "1.00" ? nullptr : &s); // the game's own: no row
    ini_put("Panel", "FigureRotateDelay", d == "10" ? nullptr : &d);
}
static bool THISCALL viewer_switch(BYTE *self) { // this: the viewer
    viewer = self, viewerSeen = GetTickCount();
    static figures::Spin spin;
    figures::spin_frame(spin, *(float *)(self + 0x278), *(float *)(self + 0x294), figure_auto_rotate(), figure_rotate_speed(), figure_rotate_delay());
    if (!take(reloadAt))
        return ((bool(THISCALL *)(BYTE *))exe.switchFigure)(self);
    ((void(THISCALL *)(BYTE *))exe.letObjectsGo)(self); // as 0x9f6ff6..0x9f7015 do, the figure number kept
    ((void(THISCALL *)(void *, int))exe.releaseGroup)(*(void **)exe.loader, 7);
    ((void(THISCALL *)(void *, int))exe.figureLeft)(*(void **)exe.notices, *(int *)(self + 0x240));
    InterlockedExchange(&reloadStarted, 1);
    log_line("Figures: the open figure loads again");
    return true;
}
typedef void(THISCALL *LoadFigureFn)(void *, int);
static void THISCALL viewer_load(void *loader, int figure) {
    figureLoadAt = GetTickCount() | 1;
    InterlockedExchange(&loadIsReload, InterlockedExchange(&reloadStarted, 0));
    ((LoadFigureFn)exe.loadFigure)(loader, figure);
}
// The figure viewer loads or shows a figure (Special Features counts as campaign mode in the game's flags: the story
// costume swaps of game.cpp must keep away from the figures).
bool figure_viewer_active() {
    DWORD now = GetTickCount();
    return (figureLoadAt && now - figureLoadAt < 10000) || (viewer && now - viewerSeen < 2000);
}
bool figure_reloaded() { return loadIsReload && figure_viewer_active(); }
// The figure the viewer shows or is loading, or -1.
static int viewer_figure() {
    BYTE *v = viewer;
    return v && figure_viewer_active() && readable(v + 0x240, 4) ? *(int *)(v + 0x240) : -1;
}
std::vector<std::pair<int, uint8_t>> figure_open_worn() {
    std::vector<std::pair<int, uint8_t>> out;
    const int open = viewer_figure();
    for (const auto &v : open < 0 ? std::vector<std::array<int, 3>>() : figure_players())
        if (v[0] == open) {
            const int choice = figure_choice(open, v[1]);
            out.emplace_back(v[1], (uint8_t)(choice < 0 ? v[2] : choice));
        }
    return out;
}
void figure_viewer_reload(int character, uint8_t costume) {
    const auto worn = figure_open_worn();
    if (std::find(worn.begin(), worn.end(), std::make_pair(character, costume)) != worn.end())
        InterlockedExchange(&reloadWanted, 1);
}
bool figure_viewer_take_reload() { return InterlockedExchange(&reloadWanted, 0) != 0; }
void figure_viewer_files_ready() { InterlockedExchange(&reloadAt, (LONG)(GetTickCount() | 1)); }
// A call rel32 at `site` to `from` made to call `to`; false when the site is not that call.
static bool redirect_call(uintptr_t site, uintptr_t from, void *to) {
    BYTE *p = (BYTE *)site;
    int32_t rel;
    memcpy(&rel, p + 1, 4);
    if (p[0] != 0xe8 || site + 5 + rel != from)
        return false;
    DWORD old;
    if (!VirtualProtect(p, 5, PAGE_EXECUTE_READWRITE, &old))
        return false;
    rel = (int32_t)((uintptr_t)to - (site + 5));
    memcpy(p + 1, &rel, 4);
    VirtualProtect(p, 5, old, &old);
    FlushInstructionCache(GetCurrentProcess(), p, 5);
    return true;
}
void install_figure_viewer_hooks() {
    if (!exe.ok(Group::Viewer))
        return log_line(("Figures: the figure viewer was not found (" + exe.missing[(int)Group::Viewer] + "); open figures show changes when opened again").c_str());
    if (!redirect_call(exe.loadCall, exe.loadFigure, (void *)viewer_load))
        log_line("Figures: the figure loader call differs; story costumes may show on figures");
    if (!redirect_call(exe.switchCall, exe.switchFigure, (void *)viewer_switch))
        log_line("Figures: the figure viewer differs; open figures show changes when opened again");
}

// Story costumes. In campaign mode the game copies each stage's costume bytes from the stage table into the cGameInfo
// player slots (0x567020, only when [0x17c5454]+0xac == 0), preloads the costume classes' archives from those slots
// (0x4dd1e0 -> 0x58a350) and creates each player from its slot (0x592be0, class id 0x1000000 | char << 8 | costume).
// The slot keeps the stage's costume through the preload: event face materials (event\face\pl0500\cs_pl0500_N) use the
// default costume's textures (uPlTex0500_N), and a missing one is a fatal "Failed open file". RE6 Wardrobe preloads the
// chosen costume's classes next to the stage's (0x58a350) and writes the choice into the slot only when the player is
// created, so the body and its head/hand classes (which follow the body's id) all use it. Cutscenes load the stage
// costume's models by path; load_resource sends those loads to the chosen costume's models.
#include "archive_files.h"
#include "resolve.h"
#include "arc.h"
#include "wet.h"
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <set>
#include "MinHook.h"

Addresses exe;
// exe.loadResource: sResource (vtable 0x16db4f8) +0x30, a resource by descriptor and path, (dti, path, flags).
static const unsigned kGameSlot = 0x20, kGameSlotStride = 0x3ce4, kPlayers = 0x3f798 + 0x35e4, kPlayerStride = 0x70;
static const unsigned kModeNotCampaign = 0xac;

static BYTE *player_slots() {
    BYTE *game = *(BYTE **)exe.gameInfo;
    if (!readable(game, kGameSlot + 4))
        return nullptr;
    BYTE *slots = game + *(int *)(game + kGameSlot) * kGameSlotStride + kPlayers;
    return readable(slots, kPlayerStride * 8) ? slots : nullptr;
}
static bool campaign_mode() {
    BYTE *mode = *(BYTE **)exe.mode;
    return readable(mode + kModeNotCampaign, 4) && *(int *)(mode + kModeNotCampaign) == 0 && !figure_viewer_active();
}
// The costume the stage table gave each character at the last stage copy (kGameDefault: none yet).
static volatile uint8_t stageCostume[kCharacters] = {kGameDefault, kGameDefault, kGameDefault, kGameDefault,
                                                     kGameDefault, kGameDefault, kGameDefault, kGameDefault};
bool carrying_deborah(int character) { // the stage first: it is only known once the addresses are
    return character >= 0 && character < kCharacters && carries_deborah(character, stageCostume[character]) && campaign_mode();
}
// The costume whose models show clothes from elsewhere: the chosen one, or the one with Deborah dressed as it.
static uint8_t dressed_costume(int character) {
    const uint8_t stage = character >= 0 && character < kCharacters ? stageCostume[character] : kGameDefault;
    return carrying_deborah(character) && clothes_of(character, stage, deborah_outfit(), chosen_costume(character)) != stage ? stage : story_choice(character);
}
bool unworn_in_campaign(int character, int costume) {
    return character >= 0 && character < kCharacters && stage_only(character, costume, stageCostume[character], story_choice(character)) &&
           campaign_mode();
}
uint8_t worn_in_campaign(int character) {
    return character >= 0 && character < kCharacters && campaign_mode() ? resolve_costume(character, stageCostume[character], story_choice(character))
                                                                        : kGameDefault;
}
// Game thread only. True when the slot's costume was changed.
static bool apply(BYTE *slot, int index, const char *when) {
    uint8_t character = slot[0], game = slot[1];
    if (character >= kCharacters)
        return false;
    uint8_t costume = resolve_costume(character, game, story_choice(character));
    if (costume == game)
        return false;
    slot[1] = costume;
    char line[128];
    snprintf(line, sizeof line, "%s: slot %d %s costume %#x -> %#x (class %#x)", when, index, kCharacterInfo[character].key, game,
             costume, class_id(character, costume));
    log_line(line);
    return true;
}

// Resource loads run on several threads: the diagnostic "log once" state below is guarded by this lock.
static struct LogOnce {
    CRITICAL_SECTION lock;
    std::map<std::string, int> seen;
    LogOnce() { InitializeCriticalSection(&lock); }
    int count(const std::string &key) { // how often key was seen before this call
        EnterCriticalSection(&lock);
        int n = seen[key]++;
        LeaveCriticalSection(&lock);
        return n;
    }
} logOnce;
typedef void(THISCALL *StageCostumesFn)(BYTE *);
static StageCostumesFn originalStageCostumes;
// The slot takes the chosen costume right after the stage copy (0x567020), as in 0.1.0, so everything the
// stage sets up for the player uses it; the stage's own costume is still preloaded for cutscene faces (preload_class).
static void THISCALL stage_costumes(BYTE *game) {
    originalStageCostumes(game);
    BYTE *slots = campaign_mode() ? player_slots() : nullptr;
    if (!slots)
        return;
    if (carries_deborah(1, stageCostume[1])) // over with that stage, also where the next one has no Helena among its players
        stageCostume[1] = kGameDefault;
    for (int i = 0; i < 8; i++) {
        BYTE *slot = slots + i * kPlayerStride;
        if (slot[0] < kCharacters)
            stageCostume[slot[0]] = slot[1];
        apply(slot, i, "stage");
    }
}
typedef void(THISCALL *PreloadClassFn)(BYTE *, int, int, int, int);
typedef void *(THISCALL *CreatePlayerFn)(BYTE *, int);
typedef void *(THISCALL *LoadResourceFn)(BYTE *, void *, const char *, unsigned);
static PreloadClassFn originalPreloadClass;
static LoadResourceFn originalLoadResource;

// Cutscenes load the stage costume's body and hands by path (event file e.g. e3000: data\chara\pl\pl0500\model\pl0500,
// pl0501, pl0502); the chosen costume's models are used instead when they are already loaded (the player's archive
// brought them). Flag 0x80 makes the loader return a loaded resource only (0xf283f9), never read a file: the menus
// load the same paths before any chosen archive is in memory, and a missing model is a fatal "Failed open file".
// Their own materials come with them. The face (data\event\face\...\cs_pl0500) stays. Any thread.
static const unsigned kLoadedOnly = 0x80;
static void *THISCALL load_resource(BYTE *self, void *dti, const char *path, unsigned flags) {
    // A cutscene's material of the stage costume's model (pl0010_2: a state of its texture set) would be set on the
    // chosen costume's model put in its place: its materials are not there (checkerboard, missing hands). The chosen
    // model's material of that state, else its own, when loaded. e3120 names Sherry's and Jake's without a state (pl0510).
    if ((uintptr_t)dti == exe.materialDti && path && campaign_mode()) {
        std::string p(path), tail;
        size_t us = p.rfind('_');
        if (us != std::string::npos && us + 2 == p.size() && isdigit((unsigned char)p[us + 1]))
            tail = p.substr(us), p.resize(us);
        std::string to = chosen_model_path(p, story_choice);
        if (!to.empty())
            for (const std::string &want : {to + tail, to + (tail.empty() ? "_0" : tail), to + (tail.empty() ? "_1" : tail),
                                             to + (tail.empty() ? "_2" : tail), to + (tail.empty() ? "_3" : tail), to}) // a set's state, else its own
                if (void *loaded = originalLoadResource(self, dti, want.c_str(), kLoadedOnly)) {
                    if (!logOnce.count("material " + std::string(path)))
                        log_line(("Material " + std::string(path) + " -> " + want).c_str());
                    return loaded;
                }
    }
    if ((uintptr_t)dti == exe.modelDti && path && campaign_mode()) {
        std::string to = chosen_model_path(path, story_choice);
        if (!to.empty())
            if (void *loaded = originalLoadResource(self, dti, to.c_str(), kLoadedOnly)) {
                if (!logOnce.count("model " + std::string(path))) {
                    log_line(("Model " + std::string(path) + " -> " + to).c_str());
                }
                return loaded;
            }
    }
    bool watched = path && developer_mode() && (strstr(path, "pl0") || strstr(path, "plcommon") || strstr(path, "DX9\\S"));
    if (watched && !logOnce.count("load " + std::string(path))) {
        char line[320];
        snprintf(line, sizeof line, "Load %s (dti %p, flags %#x, from %p)", path, dti, flags, __builtin_return_address(0));
        log_line(line);
    }
    void *loaded = originalLoadResource(self, dti, path, flags);
    if (watched && !loaded && !logOnce.count("missing " + std::string(path))) { // what a checkerboard texture stands for
        char line[320];
        snprintf(line, sizeof line, "Not loaded: %s (dti %p, flags %#x, from %p)", path, dti, flags, __builtin_return_address(0));
        log_line(line);
    }
    // Developer mode: each object a texture path gives, once per object. A texture freed and asked again later (a
    // cutscene face after the stage head went) shows as a new object; a stand-in shows as one object for many paths.
    if (watched && (uintptr_t)dti == exe.textureDti) {
        char key[24];
        snprintf(key, sizeof key, " %p", loaded);
        if (!logOnce.count("texture " + std::string(path) + key) && logOnce.count("texture lines") < 4000) {
            char line[320];
            snprintf(line, sizeof line, "Texture %s -> %p (from %p)", path, loaded, __builtin_return_address(0));
            log_line(line);
        }
    }
    return loaded;
}
static CreatePlayerFn originalCreatePlayer;



// kind: 1 body, 8/9 hands, 0xa head, 0xb accessory (class id = kind << 24 | char << 8 | costume).
static void THISCALL preload_class(BYTE *self, int kind, int character, int costume, int flag) {
    if (character >= 0 && character < kCharacters && campaign_mode()) {
        uint8_t chosen = resolve_costume(character, (uint8_t)costume, story_choice(character)), stage = stageCostume[character];
        if (chosen != costume)
            originalPreloadClass(self, kind, character, chosen, flag);
        if (stage != kGameDefault && stage != costume && stage != chosen && find_costume(character, stage))
            originalPreloadClass(self, kind, character, stage, flag); // cutscene faces use the stage costume's textures
    }
    originalPreloadClass(self, kind, character, costume, flag);
}
// The state of wear (texture set n) for a costume, or -1; every user of it asks here (preload, materials).
typedef int(THISCALL *VariantFn)(void *, int, int, int *, int *);
static VariantFn originalCostumeVariant;
static std::atomic<wet::Start> wetStart[kCharacters];
wet::Start comes_in_wet(int character) { return character >= 0 && character < kCharacters && !figure_viewer_active() ? wetStart[character].load() : wet::kDry; }
static int THISCALL costume_variant(void *mode, int character, int costume, int *set, int *mask) {
    if (character >= 0 && character < kCharacters) { // asked for whatever costume is worn, at each stage's start; looked up for the stage's own
        int own = 0;
        const int given = campaign_mode() && stageCostume[character] != kGameDefault ? originalCostumeVariant(mode, character, stageCostume[character], &own, nullptr) : -1;
        wetStart[character] = given < 0 ? wet::kDry : wet::start_of(character, own, given);
    }
    int digit = 0, state = originalCostumeVariant(mode, character, costume, &digit, mask);
    if (state < 0)
        return state;
    if (set)
        *set = digit;
    return existing_state(character, digit, state);
}
static void *THISCALL create_player(BYTE *players, int index) {
    BYTE *slots = player_slots();
    bool story = campaign_mode();
    if (slots && index >= 0 && index < 8 && story)
        apply(slots + index * kPlayerStride, index, "create");
    void *player = originalCreatePlayer(players, index);
    if (slots && index >= 0 && index < 8) {
        const BYTE *s = slots + index * kPlayerStride;
        char line[128];
        snprintf(line, sizeof line, "Player created: slot %d char %d costume %#x campaign=%d %s", index, s[0], s[1], story,
                 player ? "ok" : "FAILED (class not found)");
        log_line(line);
        if (player && s[0] < kCharacters)
            costume_made(s[0], s[1]);
    }
    return player;
}

// exe.playerManager, sPlayer: +0x24 up to 8 players
static const unsigned kPlayerList = 0x24, kDtiId = 0x1c;

// The model draw (0xfe4130) sends a model whose flag +0x128 bit 31 is clear down another path (0xfe4256), and
// 0xfe1900 sets that bit only when every material of the model qualifies (0xfe19b0). In the campaigns a costume that
// is not the stage's own loses it and draws black or not at all; RE6 Ultimate Trainer's "Render Everything" jumps over
// the check for every model (0xfe4254 jne -> jmp). Here the bit is kept on the player wearing a chosen costume and
// its hand and head models (+0x4508, +0x450c, +0x4518), every frame since 0xfe1900 recomputes it.
static const unsigned kModelFlags = 0x128, kPartModels[] = {0x4508, 0x450c, 0x4518};
static const uint32_t kMainPass = 0x80000000;

// The same bit on every model instance of a chosen costume (cutscene actors, figures, the player's parts): 0xfe1900
// recomputes the flags whenever a model's materials are set, and the bit is added right after. The instance's
// resource ([+0x10c] rModel, path at +8) names the model: data\chara\pl\plCC00\model\plNNNN.
typedef void(THISCALL *ModelFlagsFn)(BYTE *);
static ModelFlagsFn originalModelFlags;
// The character wearing the instance's model when it is a chosen costume's, or -1; path: the model's path.
static int chosen_costume_model(const BYTE *unit, const char **pathOut = nullptr) {
    const BYTE *model = readable(unit + 0x110, 4) ? *(BYTE **)(unit + 0x10c) : nullptr;
    if (!readable(model + 8, 40))
        return -1;
    const char *path = (const char *)(model + 8);
    // "data\chara\pl\pl0500\model\pl0590": 33 characters, character digits at 16, model number at 29
    if (strncmp(path, "data\\chara\\pl\\pl", 16) || strnlen(path, 40) != 33 || !isdigit((unsigned char)path[16]) ||
        !isdigit((unsigned char)path[17]))
        return -1;
    int character = (path[16] - '0') * 10 + (path[17] - '0'), number = atoi(path + 29);
    const CostumeInfo *chosen = character >= 0 && character < kCharacters ? find_costume(character, dressed_costume(character)) : nullptr;
    if (!chosen || (chosen->models[0] != number && chosen->models[1] != number && chosen->models[2] != number))
        return -1;
    if (pathOut)
        *pathOut = path;
    return character;
}

// A costume's color variant: the player gets the material <model>_<variant> (pl0590_1: Sherry Extra 1's shirt, pants
// and shoes from pl0570) on top of the model's own (0xa6afa0 -> 0xa68040 -> 0xa5b230, set with 0xfe72b0 into
// [+0x114]). Cutscene actors load the bare model by path and keep its own material: other colors. An instance of a
// chosen costume without a material of its own gets the player's, when the game has it loaded.
static const unsigned kMaterialOverride = 0x114;
static void give_variant_material(BYTE *unit, int character, const char *modelPath) {
    if (!readable(unit + kMaterialOverride, 4) || *(void **)(unit + kMaterialOverride) || !readable(*(void **)exe.mode, 4))
        return;
    typedef void(THISCALL * SetMaterialFn)(BYTE *, void *);
    typedef void(THISCALL * ReleaseFn)(void *);
    int set = 0, mask = 0;
    int variant = ((VariantFn)exe.costumeVariant)(*(void **)exe.mode, character, dressed_costume(character), &set, &mask);
    int part = modelPath[32] - '0';
    char path[48];
    snprintf(path, sizeof path, "%s_%d", modelPath, variant);
    void *material = variant < 0 || part < 0 || part > 3 || !(mask & 1 << part) ? nullptr : loaded_resource(exe.materialDti, path);
    if (developer_mode() && !logOnce.count("variant " + std::string(path) + (material ? "+" : "-"))) {
        char line[160];
        snprintf(line, sizeof line, "Variant %s: set %d mask %#x part %d -> %s", path, set, mask, part, material ? "given" : "none");
        log_line(line);
    }
    if (!material)
        return;
    ((SetMaterialFn)exe.setMaterial)(unit, material); // counts its own reference
    ((ReleaseFn)exe.release)(material);
    if (!logOnce.count("material " + std::string(path)))
        log_line(("Material " + std::string(path) + " given to a costume model without one").c_str());
}
// A scene played in the stage (s0203Demo) shows the stage costume's head (pl0003), and the game picks its material by the
// costume the player wears: an extra one has no row in the texture set table (0x54e840 gives -1), nothing is set, and
// the head draws as a checkerboard. It gets the one the stage's costume would have had; its set is loaded (preload_class).
static void give_head_material(BYTE *unit) {
    const BYTE *model = readable(unit + 0x110, 8) ? *(BYTE **)(unit + 0x10c) : nullptr;
    if (!readable(model + 8, 40) || *(void **)(unit + kMaterialOverride) || !readable(*(void **)exe.mode, 4))
        return;
    const char *path = (const char *)(model + 8);
    const int character = stage_head(std::string(path, strnlen(path, 40)));
    const uint8_t stage = character < 0 ? kGameDefault : stageCostume[character], worn = character < 0 ? kGameDefault : story_choice(character);
    if (stage == kGameDefault || worn == kGameDefault)
        return;
    typedef void(THISCALL * SetMaterialFn)(BYTE *, void *);
    typedef void(THISCALL * ReleaseFn)(void *);
    int set = 0, mask = 0;
    const VariantFn variant_of = (VariantFn)exe.costumeVariant;
    if (variant_of(*(void **)exe.mode, character, worn, &set, &mask) >= 0) // the game sets it itself
        return;
    const int variant = variant_of(*(void **)exe.mode, character, stage, &set, &mask);
    if (variant < 0)
        return;
    for (int from : {set, 0}) { // state 0 of some sets is the first costume's (pl0113_0 is not there: pl0103_0)
        char name[48];
        snprintf(name, sizeof name, "data\\chara\\pl\\pl%02d00\\model\\pl%02d%d3_%d", character, character, from, variant);
        if (void *material = loaded_resource(exe.materialDti, name)) {
            if (!logOnce.count("head " + std::string(name)))
                log_line(("Material " + std::string(name) + " given to a scene's head").c_str());
            ((SetMaterialFn)exe.setMaterial)(unit, material); // counts its own reference; calls 0xfe1900 again, with it set
            ((ReleaseFn)exe.release)(material);
            return;
        }
    }
    if (!logOnce.count("no head " + std::string(path)))
        log_line(("No material loaded for a scene's head: " + std::string(path)).c_str());
}
static void THISCALL model_flags(BYTE *unit) {
    originalModelFlags(unit);
    if (campaign_mode())
        give_head_material(unit);
    if (developer_mode()) { // each cutscene face or player head drawn, with the material set on it
        const BYTE *model = readable(unit + 0x110, 12) ? *(BYTE **)(unit + 0x10c) : nullptr;
        const char *name = readable(model + 8, 48) ? (const char *)model + 8 : "";
        size_t len = strnlen(name, 48);
        if (!strncmp(name, "data\\event\\face\\pl", 18) || (len == 33 && !strncmp(name, "data\\chara\\pl\\pl", 16) && name[32] == '3')) {
            const BYTE *material = *(BYTE **)(unit + kMaterialOverride);
            char key[240];
            snprintf(key, sizeof key, "Face %.48s: instance %p, material %.60s (%p), flags %#x", name, (void *)unit,
                     readable(material + 8, 64) ? (const char *)material + 8 : "-", (const void *)material, (unsigned)*(uint32_t *)(unit + kModelFlags) & kMainPass);
            if (!logOnce.count(key) && logOnce.count("face lines") < 2000)
                log_line(key);
        }
    }
    const char *path = nullptr;
    int character = campaign_mode() ? chosen_costume_model(unit, &path) : -1;
    if (character < 0)
        return;
    *(volatile uint32_t *)(unit + kModelFlags) |= kMainPass;
    if (developer_mode()) { // which instances of a chosen costume get their materials set, with which material
        void *material = readable(unit + kMaterialOverride, 4) ? *(void **)(unit + kMaterialOverride) : nullptr;
        const char *name = readable((BYTE *)material + 8, 40) ? (const char *)material + 8 : "-";
        char key[200];
        snprintf(key, sizeof key, "Costume model %s: instance %p, material %.48s", path, (void *)unit, name);
        if (!logOnce.count(key))
            log_line(key);
    }
    give_variant_material(unit, character, path); // calls 0xfe1900 again (with the material set: no third time)
}
static void keep_main_pass(BYTE *player) {
    BYTE *units[4] = {player, nullptr, nullptr, nullptr};
    if (!readable(player + kPartModels[2], 4))
        return;
    for (int i = 0; i < 3; i++)
        units[i + 1] = *(BYTE **)(player + kPartModels[i]);
    for (BYTE *u : units)
        if (readable(u + kModelFlags, 4) && !(*(volatile uint32_t *)(u + kModelFlags) & kMainPass))
            *(volatile uint32_t *)(u + kModelFlags) |= kMainPass;
}

void keep_costume_models() {
    if (!campaign_mode())
        return;
    BYTE *players = *(BYTE **)exe.playerManager;
    if (!readable(players + kPlayerList, 8 * 4))
        return;
    for (int i = 0; i < 8; i++) {
        BYTE *p = *(BYTE **)(players + kPlayerList + i * 4);
        if (!readable(p, 4) || !readable(*(void **)p, 0x14))
            continue;
        const BYTE *getDti = (*(BYTE ***)p)[4]; // vtable +0x10: mov eax, dti; ret
        if (!readable(getDti, 6) || getDti[0] != 0xb8 || getDti[5] != 0xc3)
            continue;
        const BYTE *dti = *(BYTE **)(getDti + 1);
        if (!readable(dti + kDtiId, 4))
            continue;
        uint32_t id = *(const uint32_t *)(dti + kDtiId);
        if (id >> 24 == 1 && (id >> 8 & 0xff) < kCharacters && dressed_costume(id >> 8 & 0xff) == (id & 0xff))
            keep_main_pass(p);
    }
}

// ---- For live textures (live.cpp) ----
// A resource the game has loaded, by descriptor and path, or null; never reads a file (flag 0x80, the loader's own
// trampoline: not hooked again). The caller drops the counted reference with release_resource.
void *loaded_resource(uintptr_t dti, const char *path) {
    BYTE *manager = *(BYTE **)exe.resourceManager;
    return originalLoadResource && readable(manager, 4) ? originalLoadResource(manager, (void *)dti, path, kLoadedOnly) : nullptr;
}
// The costumes the players wear now (body class id 0x1000000 | character << 8 | costume), in any mode.
// Without players (the figure viewer, menus) the costumes shown are those whose body model is loaded: the figures
// load the costume's own archives (uPl...arc), so their textures are the ones Parts paints. The lookup never reads a
// file (flag 0x80) and its counted reference is dropped at once (0xf2e590).
static void add_loaded_costumes(std::vector<std::pair<int, uint8_t>> &out) {
    typedef void(THISCALL * ReleaseFn)(void *);
    for (int c = 0; c < kCharacters; c++)
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            const CostumeInfo &costume = kCharacterInfo[c].costumes[i];
            if (!costume.models[0])
                continue;
            char path[64];
            snprintf(path, sizeof path, "data\\chara\\pl\\pl%02d00\\model\\pl%04d", c, costume.models[0]);
            if (void *model = loaded_resource(exe.modelDti, path)) {
                ((ReleaseFn)exe.release)(model);
                out.emplace_back(c, costume.id);
            }
        }
}
static std::vector<std::pair<int, uint8_t>> played_costumes() {
    std::vector<std::pair<int, uint8_t>> out;
    BYTE *players = *(BYTE **)exe.playerManager;
    if (!readable(players + kPlayerList, 8 * 4))
        return out;
    for (int i = 0; i < 8; i++) {
        BYTE *p = *(BYTE **)(players + kPlayerList + i * 4);
        if (!readable(p, 4) || !readable(*(void **)p, 0x14))
            continue;
        const BYTE *getDti = (*(BYTE ***)p)[4]; // vtable +0x10: mov eax, dti; ret
        if (!readable(getDti, 6) || getDti[0] != 0xb8 || getDti[5] != 0xc3)
            continue;
        const BYTE *dti = *(BYTE **)(getDti + 1);
        if (!readable(dti + kDtiId, 4))
            continue;
        uint32_t id = *(const uint32_t *)(dti + kDtiId);
        if (id >> 24 == 1 && (id >> 8 & 0xff) < (uint32_t)kCharacters &&
            std::find(out.begin(), out.end(), std::make_pair((int)(id >> 8 & 0xff), (uint8_t)id)) == out.end())
            out.emplace_back(id >> 8 & 0xff, (uint8_t)id);
    }
    return out;
}
bool players_in_play() { return !played_costumes().empty(); }
std::vector<std::pair<int, uint8_t>> shown_costumes() {
    std::vector<std::pair<int, uint8_t>> out = played_costumes();
    if (out.empty())
        add_loaded_costumes(out);
    return out;
}

GameView game_view() {
    GameView v;
    BYTE *slots = player_slots();
    if (!slots)
        return v;
    v.valid = true;
    v.story = campaign_mode();
    for (int i = 0; i < 8; i++)
        v.slots[i] = {slots[i * kPlayerStride], slots[i * kPlayerStride + 1]};
    return v;
}

// ---- A costume read again at a restart ----
// Before a stage loads (a checkpoint too) the game marks its archive list (group 3) unused, asks for what the stage needs
// (0x589380), then lets go what nobody asked for. An archive asked for again stays in memory, so another mod or outfit on
// the same costume never showed. When a character's files would come from elsewhere now, each of their entries is let go
// as the game does (0x5888a6) and set to be loaded. All of them together: they share textures and materials by path.
// The old player still stands then, and holds its model and textures. The game finds what is loaded by path, so it took
// those for the new archive's and only the materials were new: a checkerboard where the two mods name them differently.
// Its cloth's chains too: hair and cloth on bones the old outfit had no chains for stood still (2026-12-28).
// What the new archive holds is forgotten as it opens (0xf25e60 takes the name off the list; whoever holds the resource
// keeps it, and its last release frees it).
static const uint32_t kMaterialType = 0x2749c8a8, kChainType = 0x535d969f, kCclType = 0x0026e7ff; // MRL, CTC, CCL (as in outfit.h)
static uintptr_t class_of(uint32_t type) { // what a costume's archive holds under its own path, or 0
    switch (type) {
    case kModelType: return exe.modelDti;
    case kTexType: return exe.textureDti;
    case kMaterialType: return exe.materialDti;
    case kChainType: return exe.chainDti;
    case kCclType: return exe.chainCollisionDti;
    default: return 0;
    }
}
static const unsigned kGroupNow = 0x304b0, kGroupCount = 0x30400, kGroupEntries = 0x3040c, kGroupStride = 0x14, kEntryPath = 4,
                      kEntryResource = 8, kEntryState = 0xc, kResourceFlags = 0x50;
static const int kStageGroup = 3, kUnused = 0, kToLoad = 1, kLoaded = 1; // the entry's states; the resource's flag
typedef void(THISCALL *RequestArchiveFn)(BYTE *, const char *, int, int);
static RequestArchiveFn originalRequestArchive;
static std::string entry_file(BYTE *entry) { // "arc\DX9\uPl06AdaA" -> "upl06adaa.arc"
    const char *text = readable(entry, kEntryState + 4) ? *(const char **)(entry + kEntryPath) : nullptr;
    if (!readable(text, 9))
        return {};
    std::string path = lower(text + 8);
    return path.substr(path.find_last_of('\\') + 1) + ".arc";
}
static std::mutex rereadLock;                // the game's thread asks, its loader thread opens
static std::set<std::string> rereadFiles;    // let go, not opened yet
static std::set<std::string> rereadNames[kCharacters]; // forgotten this time: the next archives share the new ones
static DWORD rereadAt[kCharacters];
static void reread(const std::string &file, int who) {
    std::lock_guard<std::mutex> hold(rereadLock);
    const DWORD now = GetTickCount();
    if (now - rereadAt[who] > 1000) // one restart asks for all of them within milliseconds
        rereadNames[who].clear();
    rereadAt[who] = now;
    rereadFiles.insert(file);
}
static std::vector<ArcEntry> archive_table(const std::wstring &path) {
    File f(open_unhooked(path, false));
    std::vector<ArcEntry> entries;
    uint64_t size = 0;
    return f.ok() && read_table(f, entries, size) ? entries : std::vector<ArcEntry>();
}
void archive_opening(const std::string &file, const std::wstring &from) {
    std::lock_guard<std::mutex> hold(rereadLock);
    if (!rereadFiles.erase(file))
        return;
    const std::vector<ArcEntry> table = archive_table(from);
    if (table.empty())
        log_line(("Costume changed: the contents of " + file + " cannot be read, the old model may stay").c_str());
    std::set<std::string> &names = rereadNames[parse_archive(file).character];
    std::string kept;
    int count = 0;
    for (const ArcEntry &e : table) {
        const uintptr_t dti = class_of(e.type);
        if (!dti || e.path.compare(0, 14, "data\\chara\\pl\\") || !names.insert(std::to_string(e.type) + e.path).second)
            continue;
        void *old = loaded_resource(dti, e.path.c_str());
        if (!old)
            continue;
        ((void(THISCALL *)(void *, void *, int))exe.forgetResource)(*(void **)exe.resourceManager, old, 0);
        ((void(THISCALL *)(void *))exe.release)(old);
        kept = count++ ? kept : e.path;
    }
    if (count)
        log_line(("Costume changed: " + std::to_string(count) + " of " + file + " were still held by the old costume, read anew (" + kept + ")").c_str());
}
static void drop_changed(BYTE *loader, const std::string &file) {
    const int who = parse_archive(file).character;
    BYTE *group = loader + kStageGroup * kGroupStride;
    const int count = *(int *)(group + kGroupCount);
    BYTE **entries = *(BYTE ***)(group + kGroupEntries), *mine = nullptr;
    if (who < 0 || count <= 0 || count > 4096 || !readable(entries, count * sizeof *entries))
        return;
    bool changed = false;
    for (int i = 0; i < count; i++) {
        const std::string name = entry_file(entries[i]);
        if (name == file)
            mine = entries[i];
        changed = changed || (parse_archive(name).character == who && archive_changed(name));
    }
    BYTE *resource = mine ? *(BYTE **)(mine + kEntryResource) : nullptr;
    if (!changed || !resource || *(int *)(mine + kEntryState) != kUnused || !(*(uint32_t *)(resource + kResourceFlags) & kLoaded))
        return;
    typedef void(THISCALL * ReleaseFn)(void *);
    reread(file, who);
    ((ReleaseFn)exe.release)(resource);
    *(BYTE **)(mine + kEntryResource) = nullptr;
    *(int *)(mine + kEntryState) = kToLoad;
    log_line(("Costume changed: " + file + " is read again").c_str());
}
static void THISCALL request_archive(BYTE *loader, const char *path, int priority, int flag) {
    if (path && *(int *)(loader + kGroupNow) == kStageGroup)
        drop_changed(loader, lower(path) + ".arc");
    originalRequestArchive(loader, path, priority, flag);
}
static void install_reload() {
    if (!exe.ok(Group::Reload))
        log_line(("Another mod on the same costume shows from the next chapter or the title, not found: " + exe.missing[(int)Group::Reload]).c_str());
    else if (MH_CreateHook((void *)exe.requestArchive, (void *)request_archive, (void **)&originalRequestArchive) != MH_OK ||
             MH_EnableHook((void *)exe.requestArchive) != MH_OK)
        log_line("Archive request hook failed: another mod on the same costume shows from the next chapter or the title");
    else if (!exe.ok(Group::Chains))
        log_line(("The hair and cloth of another mod on the same costume may hang still until the next chapter or the title, not found: " + exe.missing[(int)Group::Chains]).c_str());
}

bool install_game_hooks() {
    if (MH_CreateHook((void *)exe.stageCostumes, (void *)stage_costumes, (void **)&originalStageCostumes) != MH_OK ||
        MH_EnableHook((void *)exe.stageCostumes) != MH_OK)
        return log_line("Stage costume hook failed; story costumes disabled"), false;
    if (MH_CreateHook((void *)exe.costumeVariant, (void *)costume_variant, (void **)&originalCostumeVariant) != MH_OK ||
        MH_EnableHook((void *)exe.costumeVariant) != MH_OK)
        return log_line("State of wear hook failed; story costumes disabled"), false;
    if (MH_CreateHook((void *)exe.preloadClass, (void *)preload_class, (void **)&originalPreloadClass) != MH_OK ||
        MH_CreateHook((void *)exe.createPlayer, (void *)create_player, (void **)&originalCreatePlayer) != MH_OK ||
        MH_CreateHook((void *)exe.modelFlags, (void *)model_flags, (void **)&originalModelFlags) != MH_OK ||
        MH_EnableHook((void *)exe.modelFlags) != MH_OK ||
        MH_CreateHook((void *)exe.loadResource, (void *)load_resource, (void **)&originalLoadResource) != MH_OK ||
        MH_EnableHook((void *)exe.preloadClass) != MH_OK || MH_EnableHook((void *)exe.createPlayer) != MH_OK ||
        MH_EnableHook((void *)exe.loadResource) != MH_OK)
        return log_line("Costume hooks failed; story costumes disabled"), false;
    install_reload();
    log_line("Costume hooks enabled");
    return true;
}

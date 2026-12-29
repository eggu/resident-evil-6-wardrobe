// Cloth in cutscenes. The game gives a player's body its cloth chains (uCnsTinyChain) as it makes the player, an
// event's body (uActorPlayer) none: there the stage costumes' cloth moves by the scene's own motions. Another outfit's
// bones have none, so its cloth stood stiff on the bones it hangs from: a kneeling Ada's front panel straight out over her
// raised thigh (e1090, 2026-12-29). A body dressed in an outfit, or in a costume mod with cloth of its own, gets its chains
// here, as the game gives a cutscene's head its hair's (0xaa81a0): attached with the model, let go with the body (0xaa7d60).
// An event stops the chains' own line of units for as long as it plays (0x544540), so the body's pose has them worked out
// each frame. The schedules of the scenes played in a stage bring the body's chain themselves: ours is let go there.
// A scene is many shots, and Photo Mode moves its timeline: where the pose jumps, the cloth's points are put on the new
// pose and worked out until the cloth hangs, within a few frames, by the solver's own count of steps to make up for.
// The figure viewer's bodies are of the same kind: there the cloth moves as scene_cloth.h has it, or not at all ([Panel] FigureCloth).
#include "wardrobe.h"
#include "resolve.h"
#include "scene_cloth.h"
#include <mutex>
#include <set>
#include "archive_files.h"
#include "outfit.h"
#include "MinHook.h"

using scene_cloth::Stance;
using scene_cloth::Vec;
typedef void(THISCALL *BodyFn)(BYTE *);
typedef void *(THISCALL *SetModelFn)(BYTE *, void *);
typedef BYTE *(THISCALL *AttachFn)(BYTE *, void *);
typedef void(THISCALL *SwitchFn)(BYTE *, int);
static BodyFn originalPose, originalKill;
static SetModelFn originalSetModel;

// uModel, uCnsTinyChain (sizes 0x340) and their virtual functions; the signatures of Group::SceneCloth hold them.
static const unsigned kModel = 0x10c, kJoints = 0x394, kRows = 0x398, kJoint = 0xa0, kPlace = 0x40, kTurn = 0x10;
static const unsigned kUnit = 0x10, kKept = 0x2000, kParent = 0x64, kGroupCount = 0x78, kGroups = 0x7c, kSolved = 0x85, kSteps = 0xb8,
                      kHull = 0xbc, kHullBody = 0xc0, kRestart = 0x330, kChainSize = 0x340;
static const unsigned kFlags = 0x88, kAnyStep = 0x10; // steps as short as the frame, not of a 60th of a second only
static const unsigned kSolvedAt = 0x2f0, kCarry = 0x335; // the body's place at the last step; the points go along with the body from there, once
static const unsigned kBodyPlace = 0xc0, kFall = 0x30;   // a body's own matrix; a group's gravity
static const unsigned kLink = 0x14, kBefore = 0x48, kAfter = 0x4c, kLinked = 0x50; // a group's first link; the links of one joint, the joint
static const unsigned kJointState = 0x90, kPlaced = 0x20;                           // the joint pass leaves such a joint where it is
static const unsigned kKill = 0x3c / 4, kSwitch = 0x48 / 4;

struct Cloth {
    BYTE *chain;
    void *table; // its virtual functions: whether the pointer still is that chain
    scene_cloth::Watch watch;
    std::vector<Vec> pull = {}; // each group's gravity, as the chain file has it
    bool figure = false, known = false; // the viewer's body, for good; `was` holds something
    float was[16] = {};                 // its place at the step before the last
    scene_cloth::Steps steps = {};      // of its settling, for the frames to come
};
static std::mutex clothLock;
static std::map<BYTE *, Cloth> clothes; // by body

static bool alive(const Cloth &c, const BYTE *body) {
    return readable(c.chain, kChainSize) && *(void **)c.chain == c.table && *(BYTE **)(c.chain + kParent) == body;
}
static void let_go(BYTE *body) {
    Cloth c{};
    {
        std::lock_guard<std::mutex> hold(clothLock);
        auto it = clothes.find(body);
        if (it == clothes.end())
            return;
        c = it->second;
        clothes.erase(it);
    }
    if (!alive(c, body))
        return;
    *(volatile uint32_t *)(c.chain + kUnit) &= ~kKept;
    ((BodyFn *)c.table)[kKill](c.chain);
}

// The body's chain file in an archive, or nothing.
static std::vector<uint8_t> chain_in(const std::wstring &path) {
    File f(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false), path);
    std::vector<ArcEntry> entries;
    std::vector<uint8_t> packed, out;
    uint64_t size;
    if (!f.ok() || !read_table(f, entries, size))
        return {};
    const auto paths = outfit::chain_paths(entries);
    const auto own = paths.find(outfit::kChainType);
    for (const ArcEntry &e : entries)
        if (own != paths.end() && e.type == own->first && e.path == own->second && f.read(e.offset, e.packed, packed) && zlib_inflate(packed.data(), packed.size(), e.size, out))
            return out;
    return {};
}
// Whether the mod worn on a costume brings cloth of its own. One with the game's (another colour) keeps to the scene's
// motions, which move that cloth.
static bool brings_cloth(const std::string &archive) {
    std::wstring variant;
    const std::vector<uint8_t> brought = chain_in(source_of(archive, mod_redirects(), variant));
    return !variant.empty() && !brought.empty() && brought != chain_in(source_of(archive, {}, variant));
}
// The chain file of the body's model when that is worn in an outfit or in a mod with its own cloth, or empty.
static std::string outfit_chain(const BYTE *body) {
    const BYTE *model = *(BYTE **)(body + kModel);
    const char *path = readable(model + 8, 40) ? (const char *)model + 8 : "";
    int folder = 0, number = 0, end = 0;
    if (strnlen(path, 40) != 33 || sscanf(path, "data\\chara\\pl\\pl%2d00\\model\\pl%4d%n", &folder, &number, &end) != 2 || end != 33 || folder < 0 || folder >= kCharacters)
        return {};
    const auto mods = mod_selection();
    for (int i = 0; i < kCharacterInfo[folder].costumeCount; i++) {
        const CostumeInfo &costume = kCharacterInfo[folder].costumes[i];
        int donor;
        uint8_t donorCostume;
        if (costume.models[0] == number && (outfit_choice(folder, costume.id, donor, donorCostume) ||
                                            (mods.count(folder << 8 | costume.id) && brings_cloth(body_archive(folder, costume.id)))))
            return scene_cloth::chain_path(folder, number);
    }
    return {};
}
static void hang(BYTE *body) {
    const std::string path = outfit_chain(body);
    if (path.empty())
        return;
    BYTE *chain = nullptr;
    if (void *file = loaded_resource(exe.chainDti, path.c_str())) {
        chain = ((AttachFn)exe.attachChain)(body, file); // counts its own reference
        ((void(THISCALL *)(void *))exe.release)(file);
    }
    if (chain) // what the cloth lies on, if the costume brings it; the chain keeps the reference, as 0xa4f665 has it
        if (void *hull = *(void **)(chain + kHull) ? nullptr : loaded_resource(exe.chainCollisionDti, path.c_str()))
            *(void **)(chain + kHull) = hull, *(BYTE **)(chain + kHullBody) = body;
    std::vector<Vec> pull;
    for (uint32_t i = 0; chain && i < *(uint32_t *)(chain + kGroupCount); i++) {
        const float *g = (float *)((*(BYTE ***)(chain + kGroups))[i] + kFall);
        pull.push_back({g[0], g[1], g[2]});
    }
    std::lock_guard<std::mutex> hold(clothLock);
    static std::set<std::string> told;
    if (told.insert((chain ? "+" : "-") + path).second)
        log_line(((chain ? "Cutscene body with its cloth: " : "Cutscene body whose cloth stays stiff, no chain for it: ") + path).c_str());
    if (chain)
        clothes[body] = {chain, *(void **)chain, {}, pull};
}

static const BYTE *joint(const BYTE *body, uint8_t id) {
    const BYTE *rows = *(BYTE **)(body + kRows), *joints = *(BYTE **)(body + kJoints);
    return !rows || !joints || rows[id] == 0xff ? nullptr : joints + rows[id] * kJoint;
}
static Vec from(const BYTE *at, const Vec &o) {
    const float *p = (const float *)(at + kPlace);
    return {p[0] - o.x, p[1] - o.y, p[2] - o.z};
}
// Seen from the body itself where the viewer turns that: its cloth goes along.
static bool stance(const BYTE *body, bool figure, Stance &out) {
    const uint8_t kHips = 15, kOthers[] = {17, 21, 3}; // the knees, the chest: the same in every player's body
    const BYTE *hips = joint(body, kHips);
    if (!hips)
        return false;
    out.hips = from(hips, {});
    const float *x = (const float *)(hips + kTurn), *z = x + 8;
    out.seen[0] = {x[0] * 40, x[1] * 40, x[2] * 40}, out.seen[1] = {z[0] * 40, z[1] * 40, z[2] * 40};
    for (int i = 0; i < 3; i++) {
        const BYTE *other = joint(body, kOthers[i]);
        if (!other)
            return false;
        out.seen[2 + i] = from(other, out.hips);
    }
    if (figure) {
        const float *own = (const float *)(body + kBodyPlace);
        out.hips = scene_cloth::within(own, {out.hips.x - own[12], out.hips.y - own[13], out.hips.z - own[14]});
        for (Vec &v : out.seen)
            v = scene_cloth::within(own, v);
    }
    return true;
}
static BYTE *chain_of(BYTE *body) {
    std::lock_guard<std::mutex> hold(clothLock);
    auto it = clothes.find(body);
    if (it != clothes.end() && !alive(it->second, body))
        clothes.erase(it), it = clothes.end();
    return it == clothes.end() ? nullptr : it->second.chain;
}
static bool jumped(BYTE *body) {
    std::lock_guard<std::mutex> hold(clothLock);
    auto it = clothes.find(body);
    Stance now;
    return it != clothes.end() && stance(body, it->second.figure, now) && it->second.watch.jumped(now, GetTickCount());
}
bool figure_cloth() { return ini_get("Panel", "FigureCloth") != "0"; }
void set_figure_cloth(bool on) {
    const std::string off = "0";
    ini_put("Panel", "FigureCloth", on ? nullptr : &off);
}
// In the figure viewer, before the body's pose: gravity goes by the body, and the cloth's points go along with it but for
// what they are to feel of its turn (nothing with the cloth held still).
static void carry(BYTE *body) {
    std::lock_guard<std::mutex> hold(clothLock);
    auto it = clothes.find(body);
    if (it == clothes.end() || !(it->second.figure |= figure_open() >= 0))
        return;
    Cloth &c = it->second;
    *(uint32_t *)(c.chain + kFlags) |= kAnyStep;
    for (size_t i = 0; i < c.pull.size(); i++)
        *(Vec *)((*(BYTE ***)(c.chain + kGroups))[i] + kFall) = scene_cloth::along((float *)(body + kBodyPlace), c.pull[i]);
    if (c.chain[kCarry]) // no step since: time stands still
        return;
    float *solvedAt = (float *)(c.chain + kSolvedAt), now[16];
    memcpy(now, solvedAt, sizeof now);
    if (c.known) {
        const float by = scene_cloth::turned(c.was, now);
        if (figure_cloth())
            scene_cloth::turn(solvedAt, scene_cloth::felt(by));
        scene_cloth::undoable(solvedAt);
        c.chain[kCarry] = 1;
        static bool told = false;
        if (!told && std::fabs(by) > 0.001f)
            told = true, log_line(figure_cloth() ? "Figures: the cloth sways as a figure turns" : "Figures: the cloth is held still as a figure turns");
    }
    memcpy(c.was, now, sizeof now), c.known = true;
}
// Newly hung: nothing it is to feel lies behind it.
static void rest(BYTE *body) {
    std::lock_guard<std::mutex> hold(clothLock);
    auto it = clothes.find(body);
    if (it != clothes.end())
        memcpy(it->second.was, it->second.chain + kSolvedAt, sizeof it->second.was), it->second.known = true;
}
// Whether another chain moves the same bones: a link like ours on the first joint that has one (0x12193d0). The chain
// itself stands there too, where it has one group only.
static bool doubled(const BYTE *chain) {
    BYTE *const *groups = *(BYTE **const *)(chain + kGroups);
    for (uint32_t i = 0; i < *(const uint32_t *)(chain + kGroupCount); i++) {
        const BYTE *link = *(BYTE **)(groups[i] + kLink);
        if (!link || !*(void **)(link + kLinked))
            continue;
        for (unsigned way : {kBefore, kAfter})
            for (const BYTE *other = *(BYTE **)(link + way); other; other = *(BYTE **)(other + way))
                if (*(void **)other == *(void **)link)
                    return true;
        return false;
    }
    return false;
}
// The steps of its settling the cloth takes in this frame: 0 leaves the solver to its own clock. `jump`: they begin anew.
static uint32_t steps_now(BYTE *body, bool jump) {
    std::lock_guard<std::mutex> hold(clothLock);
    auto it = clothes.find(body);
    if (it == clothes.end())
        return 0;
    Cloth &c = it->second;
    const scene_cloth::Settling &how = scene_cloth::kSettlings[cloth_at_cuts()];
    const bool now = jump ? !c.watch.playing || c.figure : GetTickCount() - c.watch.tick > scene_cloth::kStop;
    if (jump)
        c.steps.left = now ? scene_cloth::kSettle : how.all;
    return c.steps.next(jump ? how.first : how.each, now);
}
// The cloth from its stiff pose towards where it hangs, in the pose the body has now.
static void settle(BYTE *body, BYTE *chain) {
    const uint8_t kLimbs[] = {6, 11, 16, 20}; // upper arms, thighs: turned by the limbs' IK once a frame, not in their motion's values
    BYTE *limbs[4] = {}, was[4] = {};
    for (int i = 0; i < 4; i++)
        if ((limbs[i] = (BYTE *)joint(body, kLimbs[i])))
            was[i] = limbs[i][kJointState], limbs[i][kJointState] |= kPlaced;
    const BodyFn places = (BodyFn)exe.placeJoints;
    const SwitchFn on = (*(SwitchFn **)chain)[kSwitch];
    on(chain, 0);
    places(body); // the cloth's bones as the motion has them, stiff
    on(chain, 1); // its points start there, at rest
    const uint32_t steps = *(uint32_t *)(chain + kSteps) = steps_now(body, true);
    chain[kSolved] = chain[kRestart] = chain[kCarry] = 0;
    LARGE_INTEGER second, from_, to;
    QueryPerformanceFrequency(&second), QueryPerformanceCounter(&from_);
    places(body);
    QueryPerformanceCounter(&to);
    static std::atomic<float> slowest{0}; // told when it takes longer than any before by a half: a few lines at most
    const float ms = 1000.0f * (to.QuadPart - from_.QuadPart) / second.QuadPart;
    if (ms > slowest * 1.5f) {
        char line[96];
        snprintf(line, sizeof line, "Cloth at a cut: %u steps in the frame, %.1f ms", steps, ms);
        slowest = ms, log_line(line);
    }
    for (int i = 0; i < 4; i++)
        if (limbs[i])
            limbs[i][kJointState] = was[i];
}

// A body's joints for this frame (its motion, the feet on the ground, then every joint's place, the chains' among them).
static void THISCALL pose(BYTE *body) {
    BYTE *chain = chain_of(body);
    if (chain && doubled(chain)) {
        let_go(body), chain = nullptr;
        static std::once_flag told;
        std::call_once(told, [] { log_line("A scene moves a body's cloth itself: its chain is left to it"); });
    }
    if (chain) {
        chain[kSolved] = 0, carry(body); // solved: as its own move does (0x13b8c9e), which an event stops
        if (const uint32_t steps = steps_now(body, false))
            *(uint32_t *)(chain + kSteps) = steps;
    }
    originalPose(body);
    if (chain && jumped(body))
        settle(body, chain), rest(body);
}
static void *THISCALL set_model(BYTE *body, void *model) {
    if (*(void **)(body + kModel) == model)
        return originalSetModel(body, model);
    let_go(body); // before its joints go
    void *out = originalSetModel(body, model);
    if (model)
        hang(body);
    return out;
}
static void THISCALL kill(BYTE *body) {
    let_go(body);
    originalKill(body);
}

bool install_scene_cloth() {
    for (Group g : {Group::Chains, Group::SceneCloth})
        if (!exe.ok(g))
            return log_line(("The cloth of an outfit stays stiff in cutscenes, not found: " + exe.missing[(int)g]).c_str()), false;
    // the one that attaches last: without the others no body has a chain here
    if (MH_CreateHook((void *)exe.bodyKill, (void *)kill, (void **)&originalKill) != MH_OK || MH_EnableHook((void *)exe.bodyKill) != MH_OK ||
        MH_CreateHook((void *)exe.bodyPose, (void *)pose, (void **)&originalPose) != MH_OK || MH_EnableHook((void *)exe.bodyPose) != MH_OK ||
        MH_CreateHook((void *)exe.bodySetModel, (void *)set_model, (void **)&originalSetModel) != MH_OK || MH_EnableHook((void *)exe.bodySetModel) != MH_OK)
        return log_line("Cutscene cloth hook failed; the cloth of an outfit stays stiff in cutscenes"), false;
    return true;
}

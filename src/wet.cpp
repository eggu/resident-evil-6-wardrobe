// Wet clothes. In a few stages (Leon 2-2) the game wets a player who stands in water: each frame it writes into the
// body's joints how wet they are (0x5eadc0), and the stage's shaders draw what hangs on them with the wet numbers of its
// material (wet.h). Most mods' materials have none, and the clothes turned black there. Here the joints that function
// forgets get their share; and in the one all models go through once a frame (0xfe8b10: bodies in play, in cutscenes and
// in the figure viewer), a material without wet numbers gets those that suit what it is, and the Wetness slider moves the
// dry numbers of all that a character wears toward the wet ones, for every stage and scene. With [Wet] Automatic=0 costume mods stay as they are in water. Where the game dresses a
// character in its wet clothes from the start (comes_in_wet), others are as wet as those.
// The game writes a material's numbers at the same place itself (0x5e5880, its fades). What they were stays in the
// material file, which the game keeps in memory beside the materials made of it (0x11bd000): nothing is remembered here.
#include "wardrobe.h"
#include "resolve.h"
#include "wet.h"
#include <atomic>
#include "MinHook.h"

typedef void(THISCALL *ModelFn)(BYTE *);
static ModelFn originalWet, originalMove;
static const int kMostCostumes = sizeof(CharacterInfo::costumes) / sizeof(CostumeInfo), kStaysDry = 0x100;
static std::atomic<int> amounts[kCharacters][kMostCostumes]; // percent, by the costume's place in kCharacterInfo; and kStaysDry: water does nothing to it
static std::atomic<int> wornNow[kCharacters], bodySeen[kCharacters]; // that of the costume worn in the campaign (-1: not known), and of the body last moved
static std::atomic<bool> ready{false}, automatic{true}, stale{true};

// uModel, rModel, rMaterial, the material file (MRL, its offsets made pointers), nDraw::Material; the signatures of Group::Wet hold them.
static const unsigned kModel = 0x10c, kMaterialCount = 0x110, kMaterialFile = 0x114, kMaterials = 0x118, kJointCount = 0x390, kJoints = 0x394, kZones = 0x2e34;
static const unsigned kKill = 0x3c, kHands = 0x1320, kHandSize = 0xec0; // uActorPlayer: a virtual function of its own, its two hands (uModel, no units)
static const unsigned kPath = 8, kOwnMaterialFile = 0x200, kNames = 0x208, kFile = 0x68;
static const unsigned kFileCount = 8, kFileMaps = 0xc, kFileMapTable = 0x14, kFileTable = 0x18, kFileRow = 0x3c, kMapRow = 0x4c;
static const unsigned kName = 4, kSize = 8, kFileRowCount = 0x18, kBlock = 0x34, kMap = 4, kMapObject = 0xd4;
static const unsigned kRowCount = 0x18, kRows = 0x38;
// A material's rows: what it gives to which slot of the shaders.
struct Row {
    uint32_t info, value, hash;
    unsigned kind() const { return info & 15; }
    unsigned slot() const { return info >> 20; }
};
static const unsigned kFunctionRow = 0, kNumbersRow = 1, kMapKind = 3;
static const unsigned kGlobals = 0x14c, kSpecular = 0x57f, kColorMap = 0x347, kDetailMap = 0x34b, kBloodMap = 0x3d5;
static const uint32_t kSpecular2Map = 0xe82bd; // FSpecular2Map, the one with a wet shine

static uint32_t number(const void *at) { return *(const uint32_t *)at; }
static BYTE *pointer(const void *at) { return *(BYTE *const *)at; }
static const Row *row_of(const Row *rows, unsigned count, unsigned kind, unsigned slot) {
    for (const Row *r = rows; r < rows + count; r++)
        if (r->kind() == kind && r->slot() == slot)
            return r;
    return nullptr;
}
static float *numbers(const Row *row) { return row ? (float *)(row->value & ~15u) : nullptr; }
// The path of the map in a slot, or empty where the material names none.
static std::string map_name(const BYTE *file, const Row *row) {
    const BYTE *map = pointer(file + kFileMapTable);
    for (uint32_t i = 0; row && row->value && i < number(file + kFileMaps); i++, map += kMapRow)
        if (const BYTE *texture = pointer(map + kMap); texture && number(texture + kMapObject) == row->value)
            return (const char *)texture + kPath;
    return {};
}
static wet::Maps maps_of(const BYTE *file, const Row *rows, unsigned count) {
    const auto map = [&](unsigned slot) { return map_name(file, row_of(rows, count, kMapKind, slot)); };
    const Row *specular = row_of(rows, count, kFunctionRow, kSpecular);
    return {map(kColorMap), map(kDetailMap), !map(kBloodMap).empty(), specular && specular->hash >> 12 == kSpecular2Map};
}
// Wet numbers for a material that has none; this and the next apart, for their strings: soak runs for every material a character has on.
__attribute__((noinline)) static void fill(float *was, const BYTE *file, const Row *rows, unsigned count) {
    wet::put(was, true, wet::soaked(wet::look(was, false), wet::look(was, true), maps_of(file, rows, count)));
}
__attribute__((noinline)) static wet::From skin_from(wet::Start start, const BYTE *file, const BYTE *made, const Row *rows, unsigned count) {
    return wet::skin_from(start, maps_of(file, rows, count), number(made + kName));
}
// One of the model's materials: its wet numbers there, its dry ones as wet as the slider has them, or the stage. `amount`: of amounts.
static void soak(const BYTE *file, const BYTE *made, const BYTE *material, int amount, wet::Start start) {
    const Row *rows = (const Row *)pointer(made + kBlock), *own = (const Row *)pointer(material + kRows);
    const unsigned count = number(made + kFileRowCount) & 0xfff, owned = number(material + kRowCount) & 0x1ff;
    if (!rows || !own || count != owned) // not made of this one: the game's stand-in for what it could not make
        return;
    const Row *said = row_of(rows, count, kNumbersRow, kGlobals), *mine = said ? own + (said - rows) : nullptr; // in the same place, or anywhere
    if (mine && (mine->kind() != kNumbersRow || mine->slot() != kGlobals))
        mine = row_of(own, owned, kNumbersRow, kGlobals);
    float *was = numbers(said), *now = numbers(mine);
    if (!now || (const BYTE *)(was + wet::kNumbers) > (const BYTE *)rows + number(made + kSize))
        return;
    if (wet::unsaid(wet::look(was, false), wet::look(was, true)))
        fill(was, file, rows, count);
    const wet::Look dry = wet::look(was, false), soaked = wet::look(was, true), has = wet::look(now, false), hasWet = wet::look(now, true);
    const int percent = amount & 0xff;
    const bool staysDry = amount & kStaysDry;
    if (!percent && start == wet::kDry && has == dry && hasWet == (staysDry ? dry : soaked)) // as the file has it: most of the time
        return;
    const wet::From from = start == wet::kDry ? wet::kFromDry : start == wet::kAll ? wet::kFromDamp
                         : soaked.color[0] < dry.color[0] ? wet::kFromDry : skin_from(start, file, made, rows, count); // cloth, darker wet: no need for names
    const wet::Look want = wet::turned(has, dry, soaked, percent, from), &inWater = staysDry ? want : soaked;
    if (!(hasWet == inWater))
        wet::put(now, true, inWater);
    if (!(has == want))
        wet::put(now, false, want);
}
// Whether the game made this file for clothes that come in wet.
static bool made_damp(const BYTE *file, int character) {
    const BYTE *made = pointer(file + kFileTable);
    for (uint32_t i = 0; i < number(file + kFileCount); i++, made += kFileRow) {
        const Row *rows = (const Row *)pointer(made + kBlock);
        const unsigned count = number(made + kFileRowCount) & 0xfff;
        const float *was = rows ? numbers(row_of(rows, count, kNumbersRow, kGlobals)) : nullptr;
        if (was && (const BYTE *)(was + wet::kNumbers) <= (const BYTE *)rows + number(made + kSize) && wet::damp_skin(wet::look(was, false)) &&
            wet::first_costume(map_name(file, row_of(rows, count, kMapKind, kColorMap)), character))
            return true;
    }
    return false;
}
static void soak_all(const BYTE *model, int character, int amount, wet::Start start) {
    const BYTE *rmodel = pointer(model + kModel), *rmaterial = pointer(model + kMaterialFile);
    if (!rmaterial && rmodel)
        rmaterial = pointer(rmodel + kOwnMaterialFile);
    const BYTE *file = rmaterial ? pointer(rmaterial + kFile) : nullptr;
    const uint32_t *names = rmodel ? (const uint32_t *)pointer(rmodel + kNames) : nullptr;
    BYTE *const *materials = (BYTE *const *)pointer(model + kMaterials);
    if (!file || !names || !materials)
        return;
    if ((start == wet::kAll && made_damp(file, character)) || (start == wet::kFaceAndSoftSkin && wet::dry_hands((const char *)rmodel + kPath)))
        start = wet::kDry;
    for (uint32_t i = 0; i < number(model + kMaterialCount); i++) {
        const BYTE *made = pointer(file + kFileTable), *end = made + number(file + kFileCount) * kFileRow;
        while (made < end && number(made + kName) != names[i])
            made += kFileRow;
        if (made < end && materials[i])
            soak(file, made, materials[i], amount, start);
    }
}
static int character_of(const BYTE *model) {
    const BYTE *rmodel = pointer(model + kModel);
    return rmodel ? wet::character_of((const char *)rmodel + kPath) : -1;
}
static void THISCALL wet_joints(BYTE *model) {
    originalWet(model);
    if (automatic && number(model + kZones) && pointer(model + kJoints) && character_of(model) >= 0)
        wet::hand_down(pointer(model + kJoints), number(model + kJointCount));
}
// The place in kCharacterInfo of a costume by the tens of its body's number, or -1; made before the hooks.
static int8_t placeOf[kCharacters][10];
static int place_of(int character, uint8_t costume) {
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++)
        if (kCharacterInfo[character].costumes[i].id == costume)
            return i;
    return -1;
}
// How wet a character's model is to be: as the costume it is of, or for one that several share as the costume worn.
static int amount_of(const char *path, int character) {
    bool body;
    const int tens = wet::costume_tens(path, body);
    int place = tens < 0 ? -1 : placeOf[character][tens];
    if (place >= 0 && body)
        bodySeen[character] = place;
    if (place < 0)
        place = wornNow[character];
    return amounts[character][place < 0 ? bodySeen[character].load() : place];
}
static void THISCALL after_move(BYTE *model) { // every model there is, on several threads
    originalMove(model);
    const int c = character_of(model);
    if (c < 0)
        return;
    const char *path = (const char *)pointer(model + kModel) + kPath;
    const int amount = amount_of(path, c);
    const wet::Start start = !automatic || wet::event_face(path) ? wet::kDry : comes_in_wet(c);
    soak_all(model, c, amount, start);
    if (exe.bodyKill && number(pointer(model) + kKill) == exe.bodyKill)
        for (unsigned hand = 0; hand < 2; hand++)
            soak_all(model + kHands + hand * kHandSize, c, amount, start);
}

// ---- The choice: [Wet] "Helena=40" for all she wears, "Helena @ <mod>=40" for a mod that brings its own (modinfo.ini Wetness=) ----
static const char *const kSection = "Wet", *const kAutomatic = "Automatic";
struct Choice {
    std::string key;
    int brought = -1;
    bool mod = false;
    int percent() const {
        const int set = percent_value(ini_get(kSection, key));
        return set >= 0 ? set : std::max(brought, 0);
    }
};
static Choice choices[kCharacters][kMostCostumes]; // render thread
static void show_choices(int character) {
    for (int i = 0; i < kCharacterInfo[character].costumeCount; i++) {
        const Choice &c = choices[character][i];
        amounts[character][i] = c.percent() | (c.mod && !automatic ? kStaysDry : 0);
    }
}
static void read_choices() {
    const std::vector<Variant> variants = mod_variants();
    for (int c = 0; c < kCharacters; c++) {
        for (int i = 0; i < kCharacterInfo[c].costumeCount; i++) {
            std::string mod = shown_mod(c, kCharacterInfo[c].costumes[i].id);
            Choice choice{kCharacterInfo[c].key};
            for (const Variant &v : variants)
                if (!mod.empty() && v.name == mod)
                    choice.mod = true, choice.brought = v.wet;
            std::replace(mod.begin(), mod.end(), '=', '-'); // the INI's keys end at the first '='
            if (choice.brought >= 0)
                choice.key += " @ " + mod;
            choices[c][i] = choice;
        }
        show_choices(c);
    }
}
void wet_changed() { stale = true; }
void wet_frame() {
    static unsigned frame;
    if (!ready || ++frame % 15)
        return;
    for (int c = 0; c < kCharacters; c++)
        wornNow[c] = place_of(c, worn_in_campaign(c));
    if (stale.exchange(false))
        read_choices();
}
bool wet_ready() { return ready; }
int wetness(int character, uint8_t costume, int *brought) {
    const Choice &c = choices[character][std::max(place_of(character, costume), 0)];
    if (brought)
        *brought = c.brought;
    return c.percent();
}
void set_wetness(int character, uint8_t costume, int percent) {
    const Choice &c = choices[character][std::max(place_of(character, costume), 0)];
    const std::string value = std::to_string(std::clamp(percent, 0, 100));
    ini_put(kSection, c.key, percent == std::max(c.brought, 0) ? nullptr : &value);
    show_choices(character);
}
bool wet_automatic() { return automatic; }
void set_wet_automatic(bool on) {
    const std::string off = "0";
    ini_put(kSection, kAutomatic, on ? nullptr : &off);
    automatic = on;
    for (int c = 0; c < kCharacters; c++)
        show_choices(c);
}
bool install_wet() {
    if (!exe.ok(Group::Wet))
        return log_line(("Clothes without wet numbers turn black in water, no Wetness slider, not found: " + exe.missing[(int)Group::Wet]).c_str()), false;
    automatic = ini_get(kSection, kAutomatic) != "0";
    std::fill(&placeOf[0][0], &placeOf[0][0] + sizeof placeOf, (int8_t)-1);
    for (int c = 0; c < kCharacters; c++) {
        wornNow[c] = -1;
        for (int i = kCharacterInfo[c].costumeCount; i-- > 0;) // the first of those without a number of their own
            placeOf[c][kCharacterInfo[c].costumes[i].models[0] / 10 % 10] = (int8_t)i;
    }
    if (MH_CreateHook((void *)exe.wetJoints, (void *)wet_joints, (void **)&originalWet) != MH_OK || MH_EnableHook((void *)exe.wetJoints) != MH_OK ||
        MH_CreateHook((void *)exe.afterMove, (void *)after_move, (void **)&originalMove) != MH_OK || MH_EnableHook((void *)exe.afterMove) != MH_OK)
        return log_line("Wet clothes hook failed; no Wetness slider"), false;
    return ready = true;
}

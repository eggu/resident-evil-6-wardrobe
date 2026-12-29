// Outfit swaps: one female costume worn with another's body (the receiver's head, motions and sounds stay; the
// donor's hands come along, outfit.cpp).
// All female bodies share one skeleton, so the donor's body model moves with the receiver's motions. The receiver's
// body archive is rebuilt: the donor's body MOD, MRL (and _n variants), chain (CTC) and CCL under the receiver's body
// path, plus every texture the donor's materials name. When the receiver's lower neck belongs to its body (Sherry,
// Helena) and the donor's to its head (Ada), the receiver's neck skin is grafted in and the donor's collar eased around
// it (outfit_model.h). Pure code (tests/test_outfit.cpp); tools/re6_outfit_swap.py builds the same archives offline and
// tools/re6_swap_check.py checked the pairs below (rays around the neck in four head poses, skin through clothing).
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <functional>
#include "arc.h"
#include "costumes.h"
#include "outfit_model.h"

// Pairs that passed tools/re6_swap_check.py (2026-11-29) and the height the receiver's neck is grafted from (none: no
// graft), less three seen to fail in offline renders: Sherry Monitor's open shirt on Helena EX1/EX2 and Ada Carla
// (the grafted neck and Monitor's own chest skin overlap). Helena's bodies carry her neck up to y 154 and fail as donors.
// Sherry Monitor on Helena EX1/EX2 still fails in renders (a long seamed neck). Helena Asia is the one Helena body that
// passes as a donor (Ada's). Helena Usa/Asia under Ada EX1/EX2 (offline renders, 2026-12-18): no graft, their heads' neck and chest plate (the
// cutscene face's too) tucked inside Ada's body and collar (plan_tuck_head).
struct OutfitPair {
    uint8_t character, costume, donorCharacter, donorCostume;
    float cut;        // < 0: no graft
    bool tuck = true; // false: the receiver's head left as it is. Tucked under Ada A's skin, Sherry's neck went into the
                      // skin Ada A keeps inside her neck: a gap at the throat (tools/re6_swap_check.py, with and without)
    float chest = 0;  // > 0: the donor's own neck base, part of her head, comes along up to this height. Helena's head
                      // reaches down to y 137.8 and her body's skin ends there; Ada's heads stop at 140.9 (a hole between)
};
static const OutfitPair kOutfitPairs[] = {
    {1, 0x00, 5, 0x10, -1.0f}, {1, 0x00, 5, 0x11, -1.0f}, {1, 0x00, 6, 0x10, -1.0f}, {1, 0x00, 6, 0x11, -1.0f},
    {1, 0x01, 5, 0x10, -1.0f}, {1, 0x01, 5, 0x11, -1.0f}, {1, 0x01, 6, 0x02, -1.0f}, {1, 0x01, 6, 0x10, -1.0f}, {1, 0x01, 6, 0x11, -1.0f}, {1, 0x10, 5, 0x10, 140.5f}, {1, 0x10, 5, 0x11, 140.5f}, {1, 0x10, 6, 0x00, 140.5f},
    {1, 0x10, 6, 0x02, 136.0f}, {1, 0x10, 6, 0x10, 139.5f}, {1, 0x10, 6, 0x11, 139.5f}, {1, 0x11, 5, 0x10, 140.5f},
    {1, 0x11, 5, 0x11, 140.5f}, {1, 0x11, 6, 0x00, 140.5f}, {1, 0x11, 6, 0x02, 136.0f}, {1, 0x11, 6, 0x10, 139.5f},
    {1, 0x11, 6, 0x11, 139.5f}, {5, 0x00, 6, 0x00, -1.0f, false}, {5, 0x00, 6, 0x02, -1.0f}, {5, 0x01, 6, 0x00, -1.0f, false},
    {5, 0x01, 6, 0x02, -1.0f}, {5, 0x02, 6, 0x00, -1.0f, false}, {5, 0x02, 6, 0x02, -1.0f}, {5, 0x03, 6, 0x00, -1.0f, false},
    {5, 0x03, 6, 0x02, -1.0f}, {5, 0x10, 6, 0x00, 136.0f, false}, {5, 0x10, 6, 0x02, 136.0f}, {5, 0x10, 6, 0x10, 136.0f},
    {5, 0x10, 6, 0x11, 136.0f}, {5, 0x11, 6, 0x00, 136.0f, false}, {5, 0x11, 6, 0x02, 136.0f}, {5, 0x11, 6, 0x10, 136.0f},
    {5, 0x11, 6, 0x11, 136.0f}, {6, 0x00, 5, 0x10, -1.0f}, {6, 0x00, 5, 0x11, -1.0f}, {6, 0x02, 5, 0x10, -1.0f},
    {6, 0x02, 5, 0x11, -1.0f}, {6, 0x10, 5, 0x10, -1.0f}, {6, 0x10, 5, 0x11, -1.0f}, {6, 0x11, 5, 0x10, -1.0f},
    {6, 0x11, 5, 0x11, -1.0f},
    // with the head tucked (2026-12-18: re6_swap_check.py --host, then neck renders)
    {1, 0x00, 5, 0x01, -1.0f}, {1, 0x01, 5, 0x01, -1.0f}, {1, 0x10, 5, 0x02, 136.0f}, {1, 0x11, 5, 0x02, 136.0f},
    {6, 0x00, 1, 0x01, -1.0f, true, 142.5f}, {6, 0x02, 1, 0x01, -1.0f, true, 142.5f}, {6, 0x10, 1, 0x01, -1.0f, true, 142.5f}, {6, 0x11, 1, 0x01, -1.0f, true, 142.5f},
    {6, 0x00, 5, 0x01, -1.0f}, {6, 0x02, 5, 0x01, -1.0f}, {6, 0x10, 5, 0x01, -1.0f}, {6, 0x11, 5, 0x01, -1.0f},
    {6, 0x00, 5, 0x02, -1.0f}, {6, 0x02, 5, 0x02, -1.0f}, {6, 0x10, 5, 0x02, -1.0f}, {6, 0x11, 5, 0x02, -1.0f},
    // 2026-12-19: the full re6_swap_check.py --host run with the see-through check
    {1, 0x00, 5, 0x02, -1.0f}, {1, 0x00, 6, 0x00, -1.0f}, {1, 0x00, 6, 0x02, -1.0f}, {1, 0x01, 5, 0x02, -1.0f}, {1, 0x01, 6, 0x00, -1.0f},
};
// Costumes a pair or a mod's Wears= may use (tests/test_outfit.cpp checks the table). Excluded: EX3 (Omake02: mesh kind 0xffff, format
// 0xd877801b), Helena Debola (her body holds a monster's head), Ada B (no clothes materials, no chain file).
inline bool outfit_candidate(int character, uint8_t costume) {
    switch (character) {
    case 0: case 2: // the men, in mods that name them: the costumes the game loads cloth chains for
    case 1: return costume == 0x00 || costume == 0x01 || costume == 0x10 || costume == 0x11;
    case 3: return costume == 0x00 || costume == 0x01;
    case 4: return costume == 0x00 || costume == 0x02 || costume == 0x03 || costume == 0x10 || costume == 0x11;
    case 5: return costume <= 0x03 || costume == 0x10 || costume == 0x11;
    case 6: return costume == 0x00 || costume == 0x02 || costume == 0x10 || costume == 0x11;
    default: return false;
    }
}
inline const OutfitPair *outfit_pair(int character, uint8_t costume, int donorCharacter, uint8_t donorCostume) {
    for (const OutfitPair &p : kOutfitPairs)
        if (p.character == character && p.costume == costume && p.donorCharacter == donorCharacter && p.donorCostume == donorCostume)
            return &p;
    return nullptr;
}
// Whether a costume may wear another one of the same character: any of them, checked or not (the user's choice: Helena's
// Usa/Asia and Extra 1/2 show a gap at the neck in each other's clothes). The agent has no head archive to compose with.
inline bool outfit_own(int character, uint8_t costume, int donorCharacter, uint8_t donorCostume) {
    return character == donorCharacter && character != 7 && costume != donorCostume && find_costume(character, costume) && find_costume(character, donorCostume);
}
// Whether any costume of the character passes: her costumes share their presets, so what one wears the others may too.
template <typename Fits> inline bool outfit_any_costume(int character, Fits fits) {
    for (int i = 0; character >= 0 && character < kCharacters && i < kCharacterInfo[character].costumeCount; i++)
        if (fits(kCharacterInfo[character].costumes[i].id))
            return true;
    return false;
}
// Whether the receiver's head is tucked under the donor's skin (a pair not in the table, a mod's body: yes).
inline bool outfit_tuck(int character, uint8_t costume, int donorCharacter, uint8_t donorCostume) {
    const OutfitPair *p = outfit_pair(character, costume, donorCharacter, donorCostume);
    return !p || p->tuck;
}
// The neck graft height for a checked pair (< 0: no graft).
inline float outfit_cut(int character, uint8_t costume, int donorCharacter, uint8_t donorCostume) {
    const OutfitPair *p = outfit_pair(character, costume, donorCharacter, donorCostume);
    return p ? p->cut : -1.0f;
}
// How far up the donor's neck base comes along for a checked pair (0: not at all).
inline float outfit_chest(int character, uint8_t costume, int donorCharacter, uint8_t donorCostume) {
    const OutfitPair *p = outfit_pair(character, costume, donorCharacter, donorCostume);
    return p ? p->chest : 0.0f;
}
inline std::string body_archive(int character, uint8_t costume) {
    const CostumeInfo *c = find_costume(character, costume);
    char cc[4];
    snprintf(cc, sizeof cc, "%02d", character);
    return c ? lower("upl" + std::string(cc) + kCharacterInfo[character].name + c->suffix + ".arc") : std::string();
}
inline std::string head_archive(int character, uint8_t costume) {
    std::string b = body_archive(character, costume);
    return b.empty() ? b : b.substr(0, 5) + "head" + b.substr(5);
}
// "upl01handlefthelenaomake01.arc"
inline std::string hand_archive(int character, uint8_t costume, bool left) {
    std::string b = body_archive(character, costume);
    return b.empty() ? b : b.substr(0, 5) + (left ? "handleft" : "handright") + b.substr(5);
}
// INI value of a choice ("Ada.Omake00"), and back; false for anything else.
inline std::string outfit_format(int character, uint8_t costume) {
    const CostumeInfo *c = find_costume(character, costume);
    return c ? std::string(kCharacterInfo[character].key) + "." + c->suffix : std::string();
}
// A costume mod's body as the donor: "Sherry.Europe@<mod variant>" (the same character's other costumes only).
inline std::string outfit_value(int character, uint8_t costume, const std::string &mod) { return outfit_format(character, costume) + (mod.empty() ? "" : "@" + mod); }
inline std::string outfit_mod_of(const std::string &s) {
    size_t at = s.find('@');
    return at == std::string::npos ? std::string() : s.substr(at + 1);
}
inline bool outfit_parse(std::string s, int &character, uint8_t &costume);
// Whether a mod's Wears= line ("Helena.Usa, Helena.Omake00:136") names this costume, and the height the wearer's neck is
// grafted from there (-1: no graft). Only a mod that says so dresses other characters: their necks differ, so its maker
// checks each one (tools/re6_swap_check.py).
inline bool outfit_wears(const std::string &wears, int character, uint8_t costume, float &cut) {
    for (size_t at = 0; at < wears.size();) {
        size_t end = std::min(wears.find(',', at), wears.size());
        std::string item = wears.substr(at, end - at);
        at = end + 1;
        item.erase(0, item.find_first_not_of(" \t")), item.erase(item.find_last_not_of(" \t") + 1);
        size_t colon = item.find(':');
        int c;
        uint8_t id;
        if (!outfit_parse(item.substr(0, colon), c, id) || c != character || id != costume || !outfit_candidate(c, id))
            continue;
        float y = -1;
        char rest;
        if (colon != std::string::npos && (sscanf(item.c_str() + colon + 1, "%f%c", &y, &rest) != 1 || !(y >= 130 && y <= 150)))
            return false; // not a height on the neck: the row is wrong
        return cut = y, true;
    }
    return false;
}
inline bool outfit_parse(std::string s, int &character, uint8_t &costume) {
    s = s.substr(0, s.find('@'));
    size_t dot = s.find('.');
    if (dot == std::string::npos)
        return false;
    for (int c = 0; c < kCharacters; c++)
        if (lower(kCharacterInfo[c].key) == lower(s.substr(0, dot))) {
            uint8_t id = parse_choice(c, s.substr(dot + 1));
            if (id != kGameDefault)
                return character = c, costume = id, true;
        }
    return false;
}

namespace outfit {

static const uint32_t kMrlType = 0x2749c8a8, kChainType = 0x535d969f, kCclType = 0x0026e7ff;
inline bool body_type(uint32_t t) { return t == kModelType || t == kMrlType || t == kChainType || t == kCclType; }
inline std::string low(std::string s) {
    for (char &c : s)
        c = (char)tolower((unsigned char)c);
    return s;
}
// "" for the body path itself, "_n" for a texture variant of it, "-" for anything else. Some costume mods name their
// sets' files plx520_n for the body pl0520 (Sherry Magic girl, Police Leather Suit; the bytes are the game's pl0520_n).
inline std::string variant_of(const std::string &path, const std::string &body) {
    std::string p = low(path), b = low(body);
    size_t name = p.rfind('\\') + 1; // npos + 1: 0
    if (p.compare(name, 3, "plx") == 0)
        p[name + 2] = '0';
    if (p == b)
        return "";
    if (p.size() > b.size() + 1 && p.compare(0, b.size(), b) == 0 && p[b.size()] == '_' &&
        std::all_of(p.begin() + (long)b.size() + 1, p.end(), [](char c) { return isdigit((unsigned char)c); }))
        return p.substr(b.size());
    return "-";
}
// The archive's own player model: the largest one, as a mod may carry another (Hound Wolf Sheva's body archive holds a
// head model, pl0173, before its body, pl0170).
inline std::string body_path(const std::vector<ArcEntry> &entries) {
    const ArcEntry *best = nullptr;
    for (const ArcEntry &e : entries)
        if (e.type == kModelType && e.path.find("\\model\\pl") != std::string::npos && (!best || e.size > best->size))
            best = &e;
    return best ? best->path : "";
}

// One entry of a composed archive: copied from a source archive (index into the source tables), or new data.
struct PlanEntry {
    int source; // source table, -1: new data
    size_t index;
    ArcEntry entry; // path and type as written; sizeField kept from the source
    std::vector<uint8_t> data; // new data (unpacked), source -1 only
    std::string file = {};     // or it is packed already: this whole file, `length` bytes (linked.cpp keep_blob); entry.size as unpacked
    size_t length = 0;
};
typedef std::function<bool(int source, size_t index, std::vector<uint8_t> &out)> Unpack;
// `base`'s archive with `over`'s files in place of its own of the same path and type, then the files only `over` has:
// nothing the game asks `base` for goes missing (a mod's head archive can lack textures another costume's has).
// Sources: 0 base, 1 over.
inline std::vector<PlanEntry> merge_archives(const std::vector<ArcEntry> &base, const std::vector<ArcEntry> &over) {
    std::vector<PlanEntry> plan;
    std::set<std::pair<std::string, uint32_t>> held;
    auto key = [](const ArcEntry &e) { return std::make_pair(lower(e.path), e.type); };
    std::map<std::pair<std::string, uint32_t>, size_t> theirs;
    for (size_t i = 0; i < over.size(); i++)
        theirs.emplace(key(over[i]), i);
    for (size_t i = 0; i < base.size(); i++) {
        auto t = theirs.find(key(base[i]));
        plan.push_back(t == theirs.end() ? PlanEntry{0, i, base[i], {}} : PlanEntry{1, t->second, over[t->second], {}});
        held.insert(key(base[i]));
    }
    for (size_t i = 0; i < over.size(); i++)
        if (held.insert(key(over[i])).second)
            plan.push_back(PlanEntry{1, i, over[i], {}});
    return plan;
}
// The archives a pair is composed from: indices into the caller's tables.
struct Sources {
    std::vector<const std::vector<ArcEntry> *> tables;
    int receiver = 0, donor = 1, head = 2;
    std::vector<std::pair<std::string, int>> receiverSets; // texture set archive name -> table (holding plNNNN_n)
    std::vector<int> donorSets;
    std::vector<int> headSets; // uPlTexNNN0_n of the receiver's head model, for a head whose own MRL is a stub
    bool fromMod = false;      // the donor's body is a costume mod made for another character (plan_graft)
    int donorHead = -1;        // the donor's head archive and its sets, for a pair with a chest height (plan_graft)
    std::vector<int> donorHeadSets;
    bool tuckHair = false;     // the outfit's collar or scarf takes the wearer's hair in (modinfo.ini Tuckhair=yes)
    int acHead = -1;           // the receiver's accessory head archive (Helena Usa/Asia: the cutscene face), if any
    // the receiver's hand models (plNNN1/2) -> the donor hand's MRL (table, entry): the hands' states in the
    // receiver's sets (pl0101_0) become it, as the hand archive's own model is the donor's
    std::vector<std::pair<std::string, std::pair<int, size_t>>> hands;
    const std::vector<ArcEntry> &operator[](int i) const { return *tables[(size_t)i]; }
};
typedef std::map<std::string, std::vector<PlanEntry>> Plan; // archive name -> its entries

// type -> path of the body's chain (CTC) and CCL: named after the model, except some (Sherry Snow's is pl0500, Ada and
// Sherry EX2's are their EX1 model's).
inline std::map<uint32_t, std::string> chain_paths(const std::vector<ArcEntry> &entries) {
    std::map<uint32_t, std::string> out;
    for (const ArcEntry &e : entries)
        if ((e.type == kChainType || e.type == kCclType) && e.path.find("\\model\\pl") != std::string::npos)
            out[e.type] = e.path;
    return out;
}
inline bool is_body_file(const ArcEntry &e, const std::string &body, const std::map<uint32_t, std::string> &chains) {
    if (!body_type(e.type))
        return false;
    auto c = chains.find(e.type);
    return variant_of(e.path, body) != "-" || (c != chains.end() && c->second == e.path);
}
// Does a body archive's model have material variants in texture sets (plNNNN_n in uPlTexNNNN_n)? The set archive
// names to look for, n = 0..3.
inline std::vector<std::string> set_archive_names(const std::vector<ArcEntry> &body) {
    std::string path = body_path(body);
    std::string number = low(path.substr(path.rfind('\\') + 3));
    std::vector<std::string> out;
    for (int n = 0; n < 4; n++)
        out.push_back("upltex" + number + "_" + std::to_string(n) + ".arc");
    return out;
}
// The texture sets a head's materials may be in (Sherry's heads pl0503: uPlTex0500_n).
inline std::vector<std::string> head_set_names(const std::vector<ArcEntry> &head) {
    std::string path = body_path(head);
    std::string number = low(path.substr(path.rfind('\\') + 3));
    std::vector<std::string> out;
    for (int n = 0; n < 4; n++)
        out.push_back("upltex" + number.substr(0, 3) + "0_" + std::to_string(n) + ".arc");
    return out;
}
inline bool holds_variant(const std::vector<ArcEntry> &set, const std::string &body) {
    for (const ArcEntry &e : set)
        if (e.type == kMrlType) {
            std::string v = variant_of(e.path, body);
            if (v != "-" && !v.empty())
                return true;
        }
    return false;
}

// The receiver's cloth collision file (CCL: a 16-byte header, then 64-byte capsules: two bone ids at +4, the radius at
// +0x2c) for a donor's model: a capsule on a bone that model lacks goes to the root bone with no size.
inline std::vector<uint8_t> fit_ccl(std::vector<uint8_t> d, const std::set<int> &bones) {
    const size_t header = 16, row = 64;
    for (size_t at = header; at + row <= d.size(); at += row)
        if (!bones.count(rd<uint16_t>(d, at + 4)) || !bones.count(rd<uint16_t>(d, at + 6)))
            memset(&d[at + 4], 0, 4), memset(&d[at + 0x2c], 0, 4);
    return d;
}
// The receiver's body archive with the donor's body, and its texture sets with the donor's material variants
// (tools/re6_outfit_swap.py swap()). The donor's variants and textures come from its body archive, then its sets.
static const uint32_t kSoftType = 0x2282360d; // cloth physics (soft\chara\pl\...)
inline bool plan_swap(const Sources &src, const Unpack &unpack, Plan &out, std::string &why) {
    const std::vector<ArcEntry> &recv = src[src.receiver], &donor = src[src.donor];
    std::string rbody = body_path(recv), dbody = body_path(donor);
    if (rbody.empty() || dbody.empty())
        return why = "no body model", false;
    std::map<uint32_t, std::string> rchains = chain_paths(recv), dchains = chain_paths(donor);
    if (!rchains.count(kCclType) && rchains.count(kChainType)) // a donor's own goes where the game has them: beside the chain
        rchains[kCclType] = rchains[kChainType];
    typedef std::pair<uint32_t, std::string> Key;
    std::vector<std::pair<Key, std::pair<int, size_t>>> donorBody; // first-seen order, last value (a Python dict)
    auto put = [&](const Key &k, int source, size_t index, bool replace) {
        for (auto &kv : donorBody)
            if (kv.first == k) {
                if (replace)
                    kv.second = {source, index};
                return;
            }
        donorBody.push_back({k, {source, index}});
    };
    for (size_t i = 0; i < donor.size(); i++)
        if (is_body_file(donor[i], dbody, dchains)) {
            std::string v = variant_of(donor[i].path, dbody);
            put({donor[i].type, v == "-" ? "" : v}, src.donor, i, true);
        }
    for (int s : src.donorSets)
        for (size_t i = 0; i < src[s].size(); i++) {
            std::string v = variant_of(src[s][i].path, dbody);
            if (src[s][i].type == kMrlType && v != "-" && !v.empty())
                put({kMrlType, v}, s, i, false);
        }
    auto find = [&](uint32_t type, const std::string &v) -> const std::pair<int, size_t> * {
        for (const auto &kv : donorBody)
            if (kv.first.first == type && kv.first.second == v)
                return &kv.second;
        return nullptr;
    };
    const auto *dmod = find(kModelType, ""), *dmrl = find(kMrlType, "");
    std::vector<uint8_t> buf;
    Model model;
    if (!dmod || !dmrl || !unpack(dmod->first, dmod->second, buf) || !model.parse(buf))
        return why = "the donor's body model cannot be read", false;
    std::set<uint32_t> used;
    for (uint32_t i = 0; i < model.materials; i++)
        used.insert(model.material_hash(i));
    // how many materials of the donor's model an MRL names, -1 unreadable. A mod can name fewer than its model uses
    // (Ada Tachy Suit: 9 of 10); the game draws it anyway, so the best MRL is taken, not only a full one.
    auto covered = [&](const std::pair<int, size_t> *d) {
        Mrl m;
        if (!d || !unpack(d->first, d->second, buf) || !m.parse(buf))
            return -1;
        return (int)std::count_if(used.begin(), used.end(), [&](uint32_t h) { return m.find(h) >= 0; });
    };
    int base = covered(dmrl);
    if (base <= 0) { // a stub (texture sets): the first set variant naming the most materials is the base
        std::vector<std::pair<std::string, std::pair<int, size_t>>> variants;
        for (const auto &kv : donorBody)
            if (kv.first.first == kMrlType && !kv.first.second.empty())
                variants.push_back({kv.first.second, kv.second});
        std::stable_sort(variants.begin(), variants.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (const auto &v : variants) {
            int n = covered(&v.second);
            if (n > base) {
                base = n;
                for (auto &kv : donorBody)
                    if (kv.first.first == kMrlType && kv.first.second.empty())
                        kv.second = v.second;
            }
        }
    }
    auto variant = [&](const std::string &v) { // the donor's own variant when it names as many materials, else its base
        const auto *d = find(kMrlType, v);
        return d && covered(d) >= base ? *d : *dmrl;
    };
    std::set<std::string> textures; // every texture of the donor's body MRLs, lower case, sorted
    for (const auto &kv : donorBody)
        if (kv.first.first == kMrlType) {
            Mrl m;
            if (!unpack(kv.second.first, kv.second.second, buf) || !m.parse(buf))
                return why = "a donor material file cannot be read", false;
            for (uint32_t t = 0; t < m.texs; t++)
                textures.insert(low(m.texture(t)));
        }
    if (!src.receiverSets.empty()) // the hands' states put into the sets name textures only the hand archives hold: the
        for (const auto &h : src.hands) { // body archive brings them too (one not found stops the game)
            Mrl m;
            if (unpack(h.second.first, h.second.second, buf) && m.parse(buf))
                for (uint32_t t = 0; t < m.texs; t++)
                    textures.insert(low(m.texture(t)));
        }
    std::map<std::string, std::pair<int, size_t>> donorTex; // body archive (last of equal names), then sets (first)
    for (size_t i = 0; i < donor.size(); i++)
        if (donor[i].type == kTexType)
            donorTex[low(donor[i].path)] = {src.donor, i};
    for (int s : src.donorSets)
        for (size_t i = 0; i < src[s].size(); i++)
            if (src[s][i].type == kTexType && !donorTex.count(low(src[s][i].path)))
                donorTex[low(src[s][i].path)] = {s, i};
    for (const auto &h : src.hands)
        for (size_t i = 0; i < src[h.second.first].size(); i++)
            if (src[h.second.first][i].type == kTexType)
                donorTex.insert({low(src[h.second.first][i].path), {h.second.first, i}});
    std::set<std::pair<uint32_t, std::string>> have;
    for (const ArcEntry &e : recv)
        have.insert({e.type, low(e.path)});
    auto copy = [&](const std::pair<int, size_t> &from, const std::string &path) {
        ArcEntry a = src[from.first][from.second];
        a.path = path;
        return PlanEntry{from.first, from.second, a, {}};
    };
    std::vector<PlanEntry> &body = out[std::string()]; // the body archive: key "" (named by the caller)
    bool inserted = false;
    for (size_t i = 0; i < recv.size(); i++) {
        const ArcEntry &e = recv[i];
        if (!is_body_file(e, rbody, rchains)) {
            body.push_back({src.receiver, i, e, {}});
            continue;
        }
        if (!inserted) { // textures, then the donor's base body files, where the receiver's body began
            inserted = true;
            for (const std::string &t : textures)
                if (!have.count({kTexType, t}) && donorTex.count(t))
                    body.push_back(copy(donorTex[t], src[donorTex[t].first][donorTex[t].second].path));
            for (const auto &kv : donorBody)
                if (kv.first.second.empty()) {
                    auto c = rchains.find(kv.first.first);
                    bool chain = kv.first.first != kMrlType && kv.first.first != kModelType && c != rchains.end();
                    body.push_back(copy(kv.second, chain ? c->second : rbody));
                }
        }
        std::string v = variant_of(e.path, rbody);
        if (v != "-" && !v.empty() && e.type == kMrlType)
            body.push_back(copy(variant(v), e.path));
        // The game asks for a costume's CCL by name (its list in the exe: Helena Asia, Sherry Asia, Ada Carla, EX1, EX2);
        // most donors have none, and a file no archive holds stops it. The receiver's stays then.
        if (e.type == kCclType && !find(kCclType, "")) {
            if (!unpack(src.receiver, i, buf))
                return why = "the receiver's cloth collision file cannot be read", false;
            body.push_back({-1, i, e, fit_ccl(buf, std::set<int>(model.boneIds.begin(), model.boneIds.end()))});
        }
    }
    // The donor's model may use another cloth physics file than the receiver's (Requiem Sherry Snow: pl_common under
    // soft/chara/pl/plcommon); missing from the composed archive the game looked for it as a loose file and stopped.
    // ponytail: only the physics type; other loose-named donor files would need the same if a mod brings one
    for (size_t i = 0; i < donor.size(); i++)
        if (donor[i].type == kSoftType && !have.count({kSoftType, low(donor[i].path)}))
            body.push_back({src.donor, i, donor[i], {}});
    for (const auto &set : src.receiverSets) {
        std::vector<PlanEntry> &es = out[set.first];
        const std::vector<ArcEntry> &table = src[set.second];
        for (size_t i = 0; i < table.size(); i++) {
            std::string v = variant_of(table[i].path, rbody);
            const std::pair<int, size_t> *hand = nullptr;
            for (const auto &h : src.hands)
                if (table[i].type == kMrlType && variant_of(table[i].path, h.first) != "-" && !variant_of(table[i].path, h.first).empty())
                    hand = &h.second;
            if (table[i].type == kMrlType && v != "-" && !v.empty())
                es.push_back(copy(variant(v), table[i].path));
            else if (hand)
                es.push_back(copy(*hand, table[i].path));
            else
                es.push_back({set.second, i, table[i], {}});
        }
    }
    return true;
}

// The plan's body model with the breast bones where the receiver's body has them (outfit_model.h align_bones), and the
// donor's chain fitted to them (fit_chains).
static const std::set<uint8_t> kAlignedBones = {120, 121, 122, 123};
inline bool plan_align_bones(Plan &plan, const Sources &src, const Unpack &unpack, std::string &why) {
    std::string body = body_path(src[src.receiver]);
    std::vector<uint8_t> recv;
    for (size_t k = 0; k < src[src.receiver].size(); k++)
        if (src[src.receiver][k].type == kModelType && src[src.receiver][k].path == body && !unpack(src.receiver, k, recv))
            return why = "the receiver's body model cannot be read", false;
    for (PlanEntry &p : plan[""])
        if (p.entry.type == kModelType && p.entry.path == body) {
            std::vector<uint8_t> data = p.data;
            if (p.source >= 0 && !unpack(p.source, p.index, data))
                return why = "the body model cannot be read", false;
            Bones was, now;
            if (recv.empty() || !read_bones(data, was) || !align_bones(data, recv, kAlignedBones) || !read_bones(data, now))
                return why = "the bones cannot be aligned", false;
            p = PlanEntry{-1, 0, p.entry, data};
            const std::map<uint32_t, std::string> chains = chain_paths(src[src.receiver]);
            const auto own = chains.find(kChainType);
            for (PlanEntry &c : plan[""])
                if (c.entry.type == kChainType && (c.entry.path == body || (own != chains.end() && c.entry.path == own->second))) {
                    std::vector<uint8_t> chain = c.data;
                    if (c.source >= 0 && !unpack(c.source, c.index, chain))
                        return why = "the chain file cannot be read", false;
                    fit_chains(chain, was, now, kAlignedBones);
                    c = PlanEntry{-1, 0, c.entry, chain};
                }
            return true;
        }
    return why = "no body model", false;
}
// The plan with the receiver's neck grafted into its body model and every body MRL (body archive and texture sets),
// and the collar eased (tools/re6_outfit_swap.py graft_neck()).
// The receiver's head model and its MRL (a stub's: the first variant in its texture sets).
inline long head_model(const Sources &src, const Unpack &unpack, Model &model, Mrl &mrl) {
    const std::vector<ArcEntry> &head = src[src.head];
    std::string path = body_path(head);
    std::vector<uint8_t> buf;
    long mod = -1, own = -1;
    for (size_t i = 0; i < head.size(); i++)
        if (head[i].path == path && head[i].type == kModelType)
            mod = (long)i;
        else if (head[i].path == path && head[i].type == kMrlType)
            own = (long)i;
    if (mod < 0 || !unpack(src.head, (size_t)mod, buf) || !model.parse(buf))
        return -1;
    if (own >= 0 && unpack(src.head, (size_t)own, buf) && mrl.parse(buf))
        return mod;
    for (int t : src.headSets)
        for (size_t i = 0; i < src[t].size(); i++) {
            std::string v = variant_of(src[t][i].path, path);
            if (src[t][i].type == kMrlType && v != "-" && !v.empty() && unpack(t, i, buf) && mrl.parse(buf))
                return mod;
        }
    return -1;
}
// The receiver's head archive (`name`) with its skin tucked under the composed body's (plan[""]), as plan[name]; with
// an accessory head archive (`acName`), its cutscene face (data\event\face\plCC00\cs_plCC00: skin only, down to the
// chest) tucked the same, as plan[acName]. Above the donor's skin both stay: a body without a neck (Ada's) gets it.
// `wholeBody` (no graft): under the body's clothing too, so Helena's chest plate stays inside Ada's high collar; with a
// graft the collar was eased around the neck and the grafted neck is skin the head must not go under.
static const double kTallestBody = 200; // model units: every character stands under 180
// The surface a head (or an event face) tucks under: the body's skin by color map name, or with `wholeBody` (or no
// material file: a stub, the materials in texture sets) every mesh of it; `clothOnly`: all but the skin.
inline std::vector<Vec3> tuck_cover(const Model &body, const Mrl *mrl, bool wholeBody, bool clothOnly = false) {
    std::set<uint32_t> skin; // as graft(): the donor's skin by color map name
    for (uint32_t i = 0; mrl && i < body.materials; i++) {
        int m = mrl->find(body.material_hash(i));
        std::string map = m >= 0 ? mrl->main_map((uint32_t)m) : "";
        for (const char *w : {"skin", "_arm", "_hand", "_body_bm"}) // _body_bm: Sherry Monitor's one map of her whole body
            if (map.find(w) != std::string::npos)
                skin.insert(i);
    }
    // A mesh reaching far above any head is no surface to tuck under (Helena Business Miniskirt's pl_VTF runs up to y 458,
    // Ada Carla's skin to 409: data for the game's vertex textures); as cover it pulled the whole face in.
    std::set<uint32_t> tall, under;
    for (const auto &kv : body.vertices())
        if (body.position(kv.first).y > kTallestBody)
            tall.insert(kv.second);
    for (uint32_t i = 0; i < body.materials; i++)
        if (!tall.count(i) && (clothOnly ? !skin.count(i) : wholeBody || !mrl || skin.count(i)))
            under.insert(i);
    return body.surface(&under, 0.5, 120);
}
static const double kUnderNeck = 0.3; // how far inside the receiver's neck the donor's neck base goes, and a grafted neck inside a mod's clothes
static const double kNoGraft = 1e9;
// A head's (or an event face's) skin fitted to the body it is worn on, below the height `below` (a graft's cut). Without
// a graft a head that ends at the neck goes over the body's neck opening, only its hem under the skin: pulled in under
// the skin it left the opening gaping round it (Ada on Sherry's body). Returns the vertices moved, -1 as tuck_under.
// A man's (`neck`): his bare chest and the necklace on it go wholly under the clothes.
inline int seat_head(std::vector<uint8_t> &model, const std::set<uint32_t> &mats, const Model &body, const Mrl *mrl, double below, const Neck &neck = {}) {
    if (neck.jaw != kJawY)
        return tuck_under(model, mats, tuck_cover(body, mrl, true), 1.0, below, neck);
    Model m;
    if (!m.parse(model))
        return -1;
    double low = 1e9;
    for (const auto &kv : m.vertices(&mats))
        low = std::min(low, m.position(kv.first).y);
    const std::vector<Vec3> skin = mrl && below >= kNoGraft && low >= kHemY ? tuck_cover(body, mrl, false) : std::vector<Vec3>();
    if (skin.empty())
        return tuck_under(model, mats, tuck_cover(body, mrl, below >= kNoGraft), 1.0, below);
    const int n = tuck_under(model, mats, tuck_cover(body, mrl, true, true), kUnderNeck, 1e9, {}, kTuckFade), hem = n < 0 ? -1 : close_hem(model, mats, skin);
    return hem < 0 ? -1 : n + hem;
}
// A head's skin by main color map: hair materials name the face map too. earLight: the face's rim light copy.
inline std::set<uint32_t> head_skin(const Model &head, const Mrl &headMrl) {
    std::set<uint32_t> face;
    for (uint32_t i = 0; i < head.materials; i++) {
        int m = headMrl.find(head.material_hash(i));
        std::string map = m >= 0 ? headMrl.main_map((uint32_t)m) : "";
        if (map.find("face") != std::string::npos || map.find("skin") != std::string::npos || map.find("earlight") != std::string::npos)
            face.insert(i);
    }
    return face;
}
// A head's hair by main color map, for tuck_hair.
inline std::set<uint32_t> head_hair(const Model &head, const Mrl &headMrl) {
    std::set<uint32_t> hair;
    for (uint32_t i = 0; i < head.materials; i++) {
        const int m = headMrl.find(head.material_hash(i));
        if (m >= 0 && headMrl.main_map((uint32_t)m).find("hair") != std::string::npos)
            hair.insert(i);
    }
    return hair;
}
inline bool plan_tuck_head(Plan &plan, const Sources &src, const Unpack &unpack, const std::string &name, std::string &why, int *moved = nullptr,
                           const std::string &acName = "", double cut = -1, bool tuck = true, const Neck &neck = {}) {
    Model head, body;
    Mrl headMrl;
    long mod = head_model(src, unpack, head, headMrl);
    if (mod < 0)
        return why = "the receiver's head cannot be read", false;
    std::string rbody = body_path(src[src.receiver]);
    std::vector<uint8_t> buf;
    Mrl skinMrl;
    bool haveBody = false, haveMrl = false;
    for (const PlanEntry &p : plan[""]) {
        if (p.entry.path != rbody || (p.entry.type != kModelType && p.entry.type != kMrlType))
            continue;
        if (p.source < 0)
            buf = p.data;
        else if (!unpack(p.source, p.index, buf))
            return why = "the body cannot be read", false;
        if (p.entry.type == kModelType)
            haveBody = body.parse(buf);
        else
            haveMrl = skinMrl.parse(buf);
    }
    if (!haveBody || !haveMrl)
        return why = "the body cannot be read", false;
    // with the donor's neck base (a chest height) the head stays as it is: the base goes under it (plan_graft)
    const double below = src.donorHead >= 0 ? 0 : cut >= 0 ? cut : kNoGraft; // the receiver's own neck is above a graft's cut: the head fits it
    std::vector<uint8_t> model = head.d;
    std::set<uint32_t> mats = head_skin(head, headMrl);
    for (uint32_t i = 0; neck.jaw != kJawY && i < head.materials; i++)
        mats.insert(i);
    int n = tuck ? seat_head(model, mats, body, &skinMrl, below, neck) : 0;
    if (n < 0)
        return why = "the head left its model box", false;
    const std::vector<Vec3> collar = src.tuckHair ? tuck_cover(body, &skinMrl, true, true) : std::vector<Vec3>();
    if (src.tuckHair) {
        const int h = tuck_hair(model, head_hair(head, headMrl), collar);
        if (h < 0)
            return why = "the hair left its model box", false;
        n += h;
    }
    std::vector<PlanEntry> &out = plan[name];
    out.clear();
    for (size_t i = 0; i < src[src.head].size(); i++)
        out.push_back(i == (size_t)mod ? PlanEntry{-1, 0, src[src.head][i], model} : PlanEntry{src.head, i, src[src.head][i], {}});
    if (src.acHead >= 0 && !acName.empty()) {
        std::vector<PlanEntry> &ac = plan[acName];
        ac.clear();
        for (size_t i = 0; i < src[src.acHead].size(); i++) {
            const ArcEntry &e = src[src.acHead][i];
            std::string low = lower(e.path), file = low.substr(low.find_last_of('\\') + 1);
            Model cs;
            const bool face = low.find("\\event\\face\\") != std::string::npos && file.size() == 9 && !file.compare(7, 2, "00"); // cs_plCC00, not its eyes or hair
            const bool other = neck.jaw != kJawY && low.find("\\model\\pl") != std::string::npos; // a man's in an extra costume: a second whole head, chest and all
            const bool hair = src.tuckHair && low.find("\\event\\face\\") != std::string::npos && file.size() == 9 && !file.compare(7, 2, "02"); // cs_plCC02
            if (e.type != kModelType || !(face || other || hair) || !unpack(src.acHead, i, buf) || !cs.parse(buf)) {
                ac.push_back(PlanEntry{src.acHead, i, e, {}});
                continue;
            }
            std::set<uint32_t> all;
            for (uint32_t k = 0; k < cs.materials; k++)
                all.insert(k);
            int f = hair ? tuck_hair(buf, all, collar) : seat_head(buf, all, body, &skinMrl, below, neck);
            if (f < 0)
                return why = "the cutscene face left its model box", false;
            n += f;
            ac.push_back(PlanEntry{-1, 0, e, buf});
        }
    }
    if (moved)
        *moved = n;
    return true;
}
// `chest` > 0: the neck base of the donor's own head (src.donorHead) up to that height instead, with its textures; it
// fits the donor's collar as it is and goes under the receiver's neck, whose lower edge is even (the neck tucked under the
// base instead made a jagged seam).
inline bool plan_graft(Plan &plan, const Sources &src, const Unpack &unpack, double cut, std::string &why, size_t *triangles = nullptr,
                       double *pushed = nullptr, double chest = 0) {
    const std::vector<ArcEntry> &recv = src[src.receiver], &head = src[src.head];
    std::string rbody = body_path(recv), hbody = body_path(head);
    auto index_of = [](const std::vector<ArcEntry> &v, uint32_t type, const std::string &path) -> long {
        for (size_t i = 0; i < v.size(); i++)
            if (v[i].type == type && v[i].path == path)
                return (long)i;
        return -1;
    };
    long rmod = index_of(recv, kModelType, rbody), rmrl = index_of(recv, kMrlType, rbody);
    long hmod = index_of(head, kModelType, hbody), hmrl = index_of(head, kMrlType, hbody);
    std::vector<uint8_t> buf;
    Model recvModel, headModel, donorModel;
    Mrl recvMrl, headMrl;
    // a stub MRL (texture sets): the first set variant names the materials (receiver: its sets; head: uPlTexNNN0_n)
    auto variant_mrl = [&](const std::vector<int> &tables, const std::string &path, Mrl &out) {
        for (int t : tables)
            for (size_t i = 0; i < src[t].size(); i++) {
                std::string v = variant_of(src[t][i].path, path);
                if (src[t][i].type == kMrlType && v != "-" && !v.empty() && unpack(t, i, buf) && out.parse(buf))
                    return true;
            }
        return false;
    };
    std::vector<int> recvSets;
    for (const auto &s : src.receiverSets)
        recvSets.push_back(s.second);
    if (chest > 0) {
        Sources own = src;
        own.head = src.donorHead, own.headSets = src.donorHeadSets;
        if (own.head < 0 || head_model(own, unpack, recvModel, recvMrl) < 0 || head_model(src, unpack, headModel, headMrl) < 0)
            return why = "a head cannot be read", false;
    } else if (rmod < 0 || rmrl < 0 || hmod < 0 || !unpack(src.receiver, (size_t)rmod, buf) || !recvModel.parse(buf) ||
        !((unpack(src.receiver, (size_t)rmrl, buf) && recvMrl.parse(buf)) || variant_mrl(recvSets, rbody, recvMrl)) ||
        !unpack(src.head, (size_t)hmod, buf) || !headModel.parse(buf) ||
        !((hmrl >= 0 && unpack(src.head, (size_t)hmrl, buf) && headMrl.parse(buf)) || variant_mrl(src.headSets, hbody, headMrl)))
        return why = "the receiver's body or head cannot be read", false;
    PlanEntry *modEntry = nullptr;
    std::map<std::string, Mrl> mrls; // "archive|path"
    std::map<std::string, PlanEntry *> mrlEntries;
    for (auto &archive : plan)
        for (PlanEntry &p : archive.second) {
            if (archive.first.empty() && p.entry.type == kModelType && p.entry.path == rbody)
                modEntry = &p;
            else if (p.entry.type == kMrlType && variant_of(p.entry.path, rbody) != "-") {
                Mrl m;
                if (p.source < 0 || !unpack(p.source, p.index, buf) || !m.parse(buf))
                    return why = "a material file cannot be read", false;
                std::string key = archive.first + "|" + p.entry.path;
                mrls[key] = m;
                mrlEntries[key] = &p;
            }
        }
    if (!modEntry || modEntry->source < 0 || !unpack(modEntry->source, modEntry->index, buf) || !donorModel.parse(buf))
        return why = "the swapped body model cannot be read", false;
    Graft g;
    auto skin = mrls.find("|" + rbody); // the body archive's base MRL names the donor's skin
    if (skin == mrls.end() || !graft(donorModel, mrls, skin->second, recvModel, recvMrl, cut, g, chest > 0 ? 12.0 : 8.5, chest))
        return why = chest > 0 ? "the donor's neck base cannot be grafted" : "the receiver's neck cannot be grafted", false;
    Model grafted;
    if (!grafted.parse(g.model))
        return why = "the grafted model does not parse", false;
    if (chest > 0) {
        std::set<uint32_t> skinOf = head_skin(headModel, headMrl);
        std::vector<Vec3> neck = headModel.surface(&skinOf, 0.5, 120);
        double edge = 1e9; // the neck's lower edge: the base below it stays as it is (moved, it showed in folds)
        for (const Vec3 &p : neck)
            edge = std::min(edge, p.y);
        neck.erase(std::remove_if(neck.begin(), neck.end(), [&](const Vec3 &p) { return p.y < std::ceil(edge); }), neck.end());
        if (tuck_under(g.model, g.grafted, neck, kUnderNeck) < 0)
            return why = "the neck base left the model box", false;
    }
    // A mod's necklaces and straps are small pieces that the collar push tore apart: the neck goes under them instead.
    if (src.fromMod && chest <= 0) {
        std::set<uint32_t> cloth;
        for (uint32_t i = 0; i < grafted.materials; i++)
            if (!g.keep.count(i))
                cloth.insert(i);
        if (tuck_under(g.model, g.grafted, grafted.surface(&cloth, 0.3, 130), kUnderNeck) < 0)
            return why = "the neck left the model box", false;
    }
    double moved = chest > 0 || src.fromMod ? 0 : clear_collar(g.model, neck_points(headModel, headMrl, grafted, g.grafted), g.keep);
    if (moved < 0)
        return why = "the collar left the model box", false;
    *modEntry = PlanEntry{-1, 0, modEntry->entry, g.model};
    for (auto &kv : g.mrls)
        *mrlEntries[kv.first] = PlanEntry{-1, 0, mrlEntries[kv.first]->entry, kv.second};
    if (chest > 0) { // its textures are in no archive the receiver loads: one missing stops the game
        std::vector<PlanEntry> &body = plan[""];
        std::set<std::string> have;
        for (const PlanEntry &p : body)
            if (p.entry.type == kTexType)
                have.insert(low(p.entry.path));
        std::vector<int> from(src.donorHeadSets);
        from.insert(from.begin(), src.donorHead);
        std::vector<PlanEntry> add;
        for (int t : from)
            for (size_t i = 0; i < src[t].size(); i++)
                if (src[t][i].type == kTexType && g.textures.count(low(src[t][i].path)) && have.insert(low(src[t][i].path)).second)
                    add.push_back({t, i, src[t][i], {}});
        auto at = std::find_if(body.begin(), body.end(), [&](const PlanEntry &p) { return variant_of(p.entry.path, rbody) != "-"; });
        body.insert(at, add.begin(), add.end()); // before the files naming them, as plan_swap
    }
    if (triangles)
        *triangles = g.triangles;
    if (pushed)
        *pushed = moved;
    return true;
}

// A donor's texture under a name of the receiver's ("..\model\x" -> "..\m01a0\x", the same length): the game shares a
// loaded texture by path, so the donor costume worn on its own would show the receiver's paint. Tag "": unchanged.
inline std::string texture_alias(const std::string &path, const std::string &tag) {
    size_t at = low(path).find("\\model\\");
    return tag.size() != 5 || at == std::string::npos ? path : path.substr(0, at + 1) + tag + path.substr(at + 6);
}
// "m" and four hex digits: a receiver's tag (texture_alias).
inline std::string texture_tag(int character, int costume) {
    char tag[8];
    snprintf(tag, sizeof tag, "m%02x%02x", character & 0xff, costume & 0xff);
    return tag;
}
// The donor's path of an aliased texture (part and stocking data name those); others unchanged.
inline std::string texture_origin(const std::string &path) {
    for (size_t at = path.find('\\'); at != std::string::npos && at + 7 < path.size(); at = path.find('\\', at + 1))
        if ((path[at + 1] == 'm' || path[at + 1] == 'M') && path[at + 6] == '\\' &&
            std::all_of(path.begin() + (long)at + 2, path.begin() + (long)at + 6, [](char c) { return isxdigit((unsigned char)c) != 0; }))
            return path.substr(0, at + 1) + "model" + path.substr(at + 6);
    return path;
}
// Every texture copied from the donor's archives (body, sets, hands) renamed with `tag`, and the MRL rows naming them,
// in the plan's archives but those in `keep` (the receiver's heads).
inline bool plan_alias_textures(Plan &plan, const Sources &src, const Unpack &unpack, const std::string &tag, const std::set<std::string> &keep,
                                std::string &why) {
    if (tag.empty())
        return true;
    std::set<int> donors(src.donorSets.begin(), src.donorSets.end());
    donors.insert(src.donor);
    if (src.donorHead >= 0)
        donors.insert(src.donorHead), donors.insert(src.donorHeadSets.begin(), src.donorHeadSets.end());
    for (const auto &h : src.hands)
        donors.insert(h.second.first);
    std::set<std::string> renamed;
    for (auto &a : plan)
        if (!keep.count(a.first))
            for (PlanEntry &e : a.second)
                if (e.entry.type == kTexType && donors.count(e.source)) {
                    std::string to = texture_alias(e.entry.path, tag);
                    if (to != e.entry.path)
                        renamed.insert(low(e.entry.path)), e.entry.path = to;
                }
    std::vector<uint8_t> buf;
    for (auto &a : plan)
        if (!keep.count(a.first))
            for (PlanEntry &e : a.second) {
                if (e.entry.type != kMrlType)
                    continue;
                if (e.source >= 0 && !unpack(e.source, e.index, buf))
                    return why = "a material file cannot be read", false;
                Mrl m;
                if (!m.parse(e.source >= 0 ? buf : e.data)) // a stub
                    continue;
                bool changed = false;
                for (uint32_t t = 0; t < m.texs; t++)
                    if (renamed.count(low(m.texture(t)))) {
                        std::string to = texture_alias(m.texture(t), tag);
                        memcpy(&m.d[m.texAt + t * 76 + 12], to.data(), to.size());
                        changed = true;
                    }
                if (changed)
                    e.source = -1, e.data = std::move(m.d);
            }
    return true;
}

// Every texture the receiver's sets name, brought into each of them from the body archive, first as the game keeps them.
// The game loads a set without its costume's body: the row of another costume borrows it for the head (Sherry Monitor
// and Snow: Europe's 0500, kTextureSetRows), and a texture no loaded archive holds stops it ("Failed open file").
// Last, on the final names (plan_alias_textures).
inline bool plan_complete_sets(Plan &plan, const Sources &src, const Unpack &unpack, std::string &why) {
    std::map<std::string, PlanEntry> held;
    for (const PlanEntry &e : plan[std::string()])
        if (e.entry.type == kTexType)
            held.insert({low(e.entry.path), e});
    std::vector<uint8_t> buf;
    for (const auto &set : src.receiverSets) {
        std::vector<PlanEntry> &entries = plan[set.first];
        std::set<std::string> have;
        for (const PlanEntry &e : entries)
            if (e.entry.type == kTexType)
                have.insert(low(e.entry.path));
        std::vector<PlanEntry> missing;
        for (const PlanEntry &e : entries) {
            if (e.entry.type != kMrlType)
                continue;
            if (e.source >= 0 && !unpack(e.source, e.index, buf))
                return why = "a material file cannot be read", false;
            Mrl m;
            if (!m.parse(e.source >= 0 ? buf : e.data)) // a stub
                continue;
            for (uint32_t t = 0; t < m.texs; t++) {
                auto from = held.find(low(m.texture(t)));
                if (from != held.end() && have.insert(from->first).second)
                    missing.push_back(from->second);
            }
        }
        entries.insert(entries.begin(), missing.begin(), missing.end());
    }
    return true;
}

// Writes the composed archive: copied entries keep their packed bytes, new data is stored (zlib, uncompressed).
// `read(source, offset, n, out)` reads the source archives' bytes, `link` takes what is a file already.
template <typename Read, typename Write>
inline bool write_plan(const std::vector<PlanEntry> &plan, const Sources &sources, Read read, Write write, const LinkFile &link = nullptr) {
    std::vector<ArcEntry> entries;
    std::vector<std::vector<uint8_t>> stored(plan.size());
    for (size_t i = 0; i < plan.size(); i++) {
        ArcEntry e = plan[i].entry;
        if (!plan[i].file.empty()) {
            e.packed = plan[i].length, e.sizeField = (e.sizeField & 0xe0000000u) | (uint32_t)e.size;
        } else if (plan[i].source < 0) {
            stored[i] = zlib_stored(plan[i].data.data(), plan[i].data.size());
            e.packed = stored[i].size(), e.size = plan[i].data.size();
            e.sizeField = (e.sizeField & 0xe0000000u) | (uint32_t)plan[i].data.size();
        } else {
            const ArcEntry &s = sources[plan[i].source][plan[i].index];
            e.packed = s.packed, e.size = s.size, e.sizeField = s.sizeField;
        }
        entries.push_back(e);
    }
    std::vector<uint8_t> head = arc_header(entries);
    if (head.empty() || !write(head.data(), head.size()))
        return false;
    std::vector<uint8_t> buf;
    for (size_t i = 0; i < plan.size(); i++) {
        if (plan[i].source < 0) {
            if (!(plan[i].file.empty() ? write(stored[i].data(), stored[i].size()) : link(plan[i].file, plan[i].length)))
                return false;
            continue;
        }
        const ArcEntry &s = sources[plan[i].source][plan[i].index];
        if (!read(plan[i].source, s.offset, s.packed, buf) || !write(buf.data(), buf.size()))
            return false;
    }
    return true;
}

} // namespace outfit

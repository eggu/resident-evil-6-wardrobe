// Cloth of several chains side by side, held together across and lying on the legs. The game's chains (uCnsTinyChain) know
// their own links only: five columns of one front cloth slid apart, crossed and hung behind a leg. A chain file says here
// which of its chains are columns of one cloth, by the mark below in a field the game reads for other flags only: wherever
// the solver comes to a pair of its chains (flag 2 on both; its own answer is to push apart what touches, 0x12053c0),
// neighbouring columns are put back at the distance they were made at, as often as the file has the pass done (head byte 57);
// those two apart are kept from folding onto each other, further ones left alone. ponytail: one such cloth a chain file, or columns of two would tie by their numbers.
// What such cloth lies on (rChainCol, beside the chain file) the game gives a player's body only where its costume's list
// in the exe names one (0xa4f470: Helena Asia, Sherry Asia, Ada Carla, EX1, EX2): the others get theirs with the chain here.
#include "wardrobe.h"
#include "resolve.h"
#include "scene_cloth.h"
#include <algorithm>
#include "MinHook.h"

using scene_cloth::Vec;
typedef void(THISCALL *PairFn)(BYTE *, BYTE *);
typedef void(THISCALL *BodyFn)(BYTE *);
typedef BYTE *(THISCALL *AttachFn)(BYTE *, void *);
static PairFn originalPair;
static AttachFn originalAttach;

// uCnsTinyChain, its groups and their nodes, the body's joints; the signatures of Group::TiedCloth hold them.
static const unsigned kParent = 0x64, kGroupCount = 0x78, kGroups = 0xb4, kHull = 0xbc, kHullBody = 0xc0, kSize = 0x2ec;
static const unsigned kNodeCount = 0xc, kMark = 0x24, kColumn = 0x28, kChain = 0x5c, kNodes = 0x60, kJointId = 4, kAt = 0xa0;
static const unsigned kJoints = 0x394, kRows = 0x398, kJoint = 0xa0, kLocal = 0x80, kPath = 8;

static uint32_t number(const BYTE *at) { return *(const uint32_t *)at; }
static bool marked(const BYTE *group) { return number(group + kMark) == scene_cloth::kSideBySide; }
// Where a node's joint is from the one before it, or null.
static const Vec *local(const BYTE *body, const BYTE *node) {
    const BYTE row = (*(BYTE **)(body + kRows))[node[kJointId]];
    return row == 0xff ? nullptr : (const Vec *)(*(BYTE **)(body + kJoints) + row * kJoint + kLocal);
}
static void THISCALL pair(BYTE *a, BYTE *b) {
    if (!marked(a) || !marked(b))
        return originalPair(a, b);
    const uint32_t m = number(a + kColumn), n = number(b + kColumn), over = m > n ? m - n : n - m;
    if (over != 1 && over != 2)
        return;
    const BYTE *chain = *(BYTE **)(a + kChain), *body = *(BYTE **)(chain + kParent);
    BYTE *const *p = *(BYTE ***)(a + kNodes), *const *q = *(BYTE ***)(b + kNodes);
    const uint32_t rows = std::min(number(a + kNodeCount), number(b + kNodeCount));
    Vec made{}; // from one column to the other, row by row: both hang from the same bone
    for (uint32_t i = 0; i < rows; i++) {
        const Vec *u = local(body, p[i]), *v = local(body, q[i]);
        if (!u || !v)
            return;
        made = {made.x + v->x - u->x, made.y + v->y - u->y, made.z + v->z - u->z};
        if (i) // the first row stands on the bone
            (over == 1 ? scene_cloth::tie : scene_cloth::keep_open)(*(Vec *)(p[i] + kAt), *(Vec *)(q[i] + kAt), apart(made, {}) * *(const float *)(chain + kSize));
    }
}
static BYTE *THISCALL attach(BYTE *body, void *file) {
    BYTE *chain = originalAttach(body, file);
    if (!chain || *(void **)(chain + kHull))
        return chain;
    BYTE *const *groups = *(BYTE ***)(chain + kGroups);
    if (std::none_of(groups, groups + number(chain + kGroupCount), marked))
        return chain;
    void *hull = loaded_resource(exe.chainCollisionDti, (const char *)file + kPath);
    if (hull) { // the chain keeps the reference, as 0xa4f665 has it, and is worked out after the legs from here on
        *(void **)(chain + kHull) = hull, *(BYTE **)(chain + kHullBody) = body;
        ((BodyFn)exe.chainWaits)(chain);
    }
    static bool told[2];
    if (!told[hull != nullptr])
        told[hull != nullptr] = true, log_line(((hull ? "Cloth that lies on the legs: " : "Cloth that would lie on the legs, no collision file for it: ") + std::string((const char *)file + kPath)).c_str());
    return chain;
}

bool install_tied_cloth() {
    for (Group g : {Group::Chains, Group::SceneCloth, Group::TiedCloth})
        if (!exe.ok(g))
            return log_line(("Cloth of several chains hangs loose, not found: " + exe.missing[(int)g]).c_str()), false;
    if (MH_CreateHook((void *)exe.chainPair, (void *)pair, (void **)&originalPair) != MH_OK || MH_EnableHook((void *)exe.chainPair) != MH_OK ||
        MH_CreateHook((void *)exe.attachChain, (void *)attach, (void **)&originalAttach) != MH_OK || MH_EnableHook((void *)exe.attachChain) != MH_OK)
        return log_line("Tied cloth hook failed; cloth of several chains hangs loose"), false;
    return true;
}

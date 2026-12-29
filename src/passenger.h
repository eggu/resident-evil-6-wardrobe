// Deborah on Helena's back in another outfit. She is part of the body model of Helena's costume for that stage (pl0120): meshes
// with materials of her own (em4510), bones only she has (230-235 moved by the motions, 240-247 by her chains) and
// those chains in the body's chain file. The composed body, the outfit alone, gets all of them back.
// Pure: tests/test_outfit.cpp.
#pragma once
#include "outfit.h"

namespace passenger {
using namespace outfit;

static const char *const kMaps = "\\em4510\\"; // her textures' folder
inline bool hers(uint8_t bone) { return (bone >= 230 && bone <= 235) || (bone >= 240 && bone <= 247); }
inline bool carried_in(const std::string &body) { return body.size() > 6 && low(body).compare(body.size() - 6, 6, "pl0120") == 0; }

static const size_t kBoneRow = 24, kMatrix = 64, kBoneData = 152, kBoneMap = 256, kMostBones = 254;
// Ids an outfit's bone may take: the players' motions move those below by the faces' and clothes' lists, and 250-255 in nearly every
// one (the hands' places, the whole body): a front cloth with such ids flew out level (2-6, 2026-12-29).
static const uint8_t kFreeFrom = 181, kFreeTo = 249;
static const size_t kChainHead = 60, kChainRow = 80, kChainNode = 96, kCclHead = 16, kCclRow = 64;

// Where a vertex names its bones: outfit::bones_at's, and two formats only her slip has.
struct BoneSlots {
    int at = 0, count = 0, step = 1;
    bool half = false; // a number as a half float
};
inline BoneSlots slots_of(uint32_t format) {
    if (format == 0xdb7da014)
        return {12, 2, 2, false};
    if (format == 0xc31f201c)
        return {20, 2, 2, true};
    const auto b = bones_at(format);
    return {b.first, b.second, 1, false};
}
inline uint16_t half_of(uint32_t n) { // a whole number below 2048
    int e = 0;
    while (n >> (e + 1))
        e++;
    return n ? (uint16_t)((e + 15) << 10 | ((n << 10 >> e) & 0x3ff)) : 0;
}

// New ids for the outfit's bones that have hers; false: none left.
inline bool new_ids(const std::vector<uint8_t> &theirs, std::map<uint8_t, uint8_t> &to) {
    std::set<uint8_t> taken(theirs.begin(), theirs.end());
    int next = kFreeTo;
    for (uint8_t id : theirs) {
        if (!hers(id))
            continue;
        while (next >= kFreeFrom && (taken.count((uint8_t)next) || hers((uint8_t)next)))
            next--;
        if (next < kFreeFrom)
            return false;
        to[id] = (uint8_t)next--;
    }
    return true;
}
// The model with its bones renamed and hers appended, placed as in `from`. Her bind matrices hold `from`'s unpacking of the
// positions (size and corner) and get `model`'s; they are turned, so the whole matrix is taken over.
inline bool add_bones(std::vector<uint8_t> &model, const std::vector<uint8_t> &from, const std::map<uint8_t, uint8_t> &renamed) {
    Bones a, b;
    if (!read_bones(model, a) || !read_bones(from, b))
        return false;
    std::vector<size_t> add;
    std::map<uint8_t, uint8_t> row; // from's row -> model's
    for (size_t i = 0; i < b.n; i++) {
        if (hers(b.id[i])) {
            row[(uint8_t)i] = (uint8_t)(a.n + add.size()), add.push_back(i);
            continue;
        }
        for (size_t j = 0; j < a.n; j++)
            if (a.id[j] == b.id[i])
                row[(uint8_t)i] = (uint8_t)j;
    }
    const size_t n = a.n + add.size(), end = a.at + kBoneData * a.n + kBoneMap;
    if (add.empty() || n > kMostBones || end != rd<uint32_t>(model, 0x28) || end > model.size() || b.at + kBoneData * b.n + kBoneMap > from.size())
        return false;
    std::vector<uint8_t> rows(model.begin() + (long)a.at, model.begin() + (long)(a.at + kBoneRow * a.n)), local, bind, ids(kBoneMap, 0xff);
    local.assign(model.begin() + (long)(a.at + kBoneRow * a.n), model.begin() + (long)(a.at + (kBoneRow + kMatrix) * a.n));
    bind.assign(model.begin() + (long)(a.at + (kBoneRow + kMatrix) * a.n), model.begin() + (long)(a.at + kBoneData * a.n));
    for (size_t i = 0; i < a.n; i++)
        if (auto to = renamed.find(a.id[i]); to != renamed.end())
            rows[i * kBoneRow] = to->second;
    const float was = rd<float>(from, b.at + (kBoneRow + kMatrix) * b.n), now = rd<float>(bind, 0); // the first bone is not turned: its size alone
    if (!(was > 0) || !(now > 0))
        return false;
    for (size_t i : add) {
        std::vector<uint8_t> r(from.begin() + (long)(b.at + i * kBoneRow), from.begin() + (long)(b.at + (i + 1) * kBoneRow));
        const uint8_t parent = r[1];
        if (!row.count(parent)) // before its children in the file
            return false;
        r[1] = row[parent];
        r[2] = 0xff;
        std::vector<uint8_t> l(from.begin() + (long)(b.at + kBoneRow * b.n + i * kMatrix), from.begin() + (long)(b.at + kBoneRow * b.n + (i + 1) * kMatrix));
        std::vector<uint8_t> m(from.begin() + (long)(b.at + (kBoneRow + kMatrix) * b.n + i * kMatrix), from.begin() + (long)(b.at + (kBoneRow + kMatrix) * b.n + (i + 1) * kMatrix));
        if (!hers(b.id[parent])) { // hung on Helena: from where the outfit's model has that bone
            const Vec3 p = b.world[parent], q = a.world[row[parent]];
            const double d[3] = {p.x - q.x, p.y - q.y, p.z - q.z};
            for (size_t k = 0; k < 3; k++)
                wr<float>(r, 12 + k * 4, (float)(rd<float>(r, 12 + k * 4) + d[k])), wr<float>(l, 48 + k * 4, (float)(rd<float>(l, 48 + k * 4) + d[k]));
        }
        float t[3];
        for (size_t c = 0; c < 3; c++) {
            t[c] = rd<float>(m, 48 + c * 4);
            for (size_t k = 0; k < 3; k++)
                t[c] += (rd<float>(model, 0x50 + k * 4) - rd<float>(from, 0x50 + k * 4)) / was * rd<float>(m, k * 16 + c * 4);
        }
        for (size_t k = 0; k < 3; k++) {
            for (size_t c = 0; c < 3; c++)
                wr<float>(m, k * 16 + c * 4, rd<float>(m, k * 16 + c * 4) * now / was);
            wr<float>(m, 48 + k * 4, t[k]);
        }
        rows.insert(rows.end(), r.begin(), r.end()), local.insert(local.end(), l.begin(), l.end()), bind.insert(bind.end(), m.begin(), m.end());
    }
    for (size_t i = 0; i < n; i++)
        ids[rows[i * kBoneRow]] = (uint8_t)i;
    std::vector<uint8_t> out(model.begin(), model.begin() + (long)a.at);
    for (const auto *part : {&rows, &local, &bind, &ids})
        out.insert(out.end(), part->begin(), part->end());
    out.insert(out.end(), model.begin() + (long)end, model.end());
    wr<uint16_t>(out, 6, (uint16_t)n);
    for (size_t at : {0x28, 0x2c, 0x30, 0x34, 0x38, 0x3c})
        wr<uint32_t>(out, at, rd<uint32_t>(out, at) + (uint32_t)(kBoneData * add.size()));
    model = std::move(out);
    return true;
}
// The materials of `m` that are hers, by their textures.
inline std::set<uint32_t> materials_of(const Model &m, const Mrl &mrl) {
    std::set<uint32_t> out;
    for (uint32_t i = 0; i < m.materials; i++)
        if (int k = mrl.find(m.material_hash(i)); k >= 0)
            for (const std::string &t : mrl.material_textures((uint32_t)k))
                if (low(t).find(kMaps) != std::string::npos)
                    out.insert(i);
    return out;
}
inline uint32_t new_name(uint32_t hash) {
    char name[40];
    snprintf(name, sizeof name, "wardrobe_deborah_%08x", hash);
    return crc32(name);
}
// Her meshes of `from` for `to`, which has her bones: positions in its steps, bones by id.
inline bool meshes_of(const Model &from, const Model &to, const std::set<uint32_t> &mats, std::vector<NewMesh> &out, std::vector<uint32_t> &hashes) {
    std::map<uint8_t, uint8_t> row;
    for (size_t i = 0; i < from.boneIds.size(); i++)
        for (size_t j = 0; j < to.boneIds.size(); j++)
            if (from.boneIds[i] == to.boneIds[j])
                row[(uint8_t)i] = (uint8_t)j;
    std::map<uint32_t, uint32_t> index;
    for (uint32_t m : mats)
        index[m] = to.materials + (uint32_t)hashes.size(), hashes.push_back(new_name(from.material_hash(m)));
    for (uint32_t i = 0; i < from.meshes; i++) {
        const size_t o = from.row(i);
        const uint32_t word = rd<uint32_t>(from.d, o + 4), stride = from.d[o + 10], off = rd<uint32_t>(from.d, o + 16), first = rd<uint32_t>(from.d, o + 24), n = rd<uint32_t>(from.d, o + 28);
        if (!index.count((word >> 12) & 0xfff) || !n)
            continue;
        const BoneSlots slots = slots_of(rd<uint32_t>(from.d, o + 20));
        if (!slots.count || (uint32_t)(slots.at + (slots.count - 1) * slots.step + (slots.half ? 2 : 1)) > stride)
            return false;
        NewMesh mesh;
        mesh.row.assign(from.d.begin() + (long)o, from.d.begin() + (long)(o + kRow));
        wr<uint32_t>(mesh.row, 4, (word & 0xff000fffu) | index[(word >> 12) & 0xfff] << 12);
        std::set<uint32_t> weighted;
        for (std::vector<uint8_t> &box : (mesh.boxes = from.boxes_of(i))) {
            const uint32_t b = rd<uint32_t>(box, 0);
            if (b > 0xff || !row.count((uint8_t)b))
                return false; // a bone the outfit's model has not
            weighted.insert(b);
            wr<uint32_t>(box, 0, row[(uint8_t)b]);
        }
        std::sort(mesh.boxes.begin(), mesh.boxes.end(), [](const auto &x, const auto &y) { return rd<uint32_t>(x, 0) < rd<uint32_t>(y, 0); });
        std::map<uint16_t, uint16_t> place;
        for (uint32_t k = 0; k < n; k++)
            place[rd<uint16_t>(from.d, from.ib + (first + k) * 2)] = 0;
        uint16_t next = 0;
        for (auto &p : place) {
            p.second = next++;
            const size_t at = from.vb + off + (size_t)p.first * stride;
            std::vector<uint8_t> v(from.d.begin() + (long)at, from.d.begin() + (long)(at + stride));
            const Vec3 w = from.position(at);
            const double xyz[3] = {w.x, w.y, w.z};
            for (size_t a = 0; a < 3; a++) {
                const double q = std::nearbyint((xyz[a] - to.lo[a]) / to.scale);
                if (!(q >= -0x8000 && q <= 0x7fff))
                    return false;
                wr<int16_t>(v, a * 2, (int16_t)q);
            }
            for (int s = 0; s < slots.count; s++) {
                const size_t b = (size_t)(slots.at + s * slots.step);
                const uint32_t old = slots.half ? (uint32_t)std::lround(half(rd<uint16_t>(v, b))) : v[b];
                const auto hit = old > 0xff ? row.end() : row.find((uint8_t)old);
                if (hit == row.end() && weighted.count(old))
                    return false;
                const uint8_t now = hit == row.end() ? 0 : hit->second; // an empty slot: any bone
                if (slots.half)
                    wr<uint16_t>(v, b, half_of(now));
                else
                    v[b] = now;
            }
            mesh.verts.insert(mesh.verts.end(), v.begin(), v.end());
        }
        for (uint32_t k = 0; k < n; k++)
            mesh.indices.push_back(place[rd<uint16_t>(from.d, from.ib + (first + k) * 2)]);
        out.push_back(std::move(mesh));
    }
    return !out.empty();
}

// A chain file's chains: their rows and nodes; false when it does not read.
struct Chains {
    std::vector<uint8_t> head;
    std::vector<std::pair<std::vector<uint8_t>, std::vector<uint8_t>>> all;
    bool parse(const std::vector<uint8_t> &d) {
        if (d.size() < kChainHead || memcmp(d.data(), "CTC\0", 4))
            return false;
        const uint64_t count = rd<uint32_t>(d, 16);
        uint64_t at = kChainHead + count * kChainRow;
        if (at > d.size() || at + (uint64_t)rd<uint32_t>(d, 20) * kChainNode != d.size())
            return false;
        head.assign(d.begin(), d.begin() + (long)kChainHead);
        for (uint64_t i = 0; i < count; i++) {
            const size_t r = (size_t)(kChainHead + i * kChainRow);
            const uint64_t size = (uint64_t)rd<uint32_t>(d, r) * kChainNode;
            if (!size || at + size > d.size())
                return false;
            all.push_back({{d.begin() + (long)r, d.begin() + (long)(r + kChainRow)}, {d.begin() + (long)at, d.begin() + (long)(at + size)}});
            at += size;
        }
        return at == d.size();
    }
    std::vector<uint8_t> bytes() const {
        std::vector<uint8_t> out = head;
        size_t nodes = 0;
        for (const auto &c : all)
            out.insert(out.end(), c.first.begin(), c.first.end()), nodes += c.second.size() / kChainNode;
        for (const auto &c : all)
            out.insert(out.end(), c.second.begin(), c.second.end());
        wr<uint32_t>(out, 16, (uint32_t)all.size()), wr<uint32_t>(out, 20, (uint32_t)nodes);
        return out;
    }
};
// The outfit's chains (`chain`, empty: none), their bones renamed, then hers of `from`.
inline bool add_chains(std::vector<uint8_t> &chain, const std::vector<uint8_t> &from, const std::map<uint8_t, uint8_t> &renamed) {
    Chains out, theirs;
    if (!theirs.parse(from) || (!chain.empty() && !out.parse(chain)))
        return false;
    if (chain.empty())
        out.head = theirs.head;
    for (auto &c : out.all)
        for (size_t n = 0; n < c.second.size(); n += kChainNode) {
            if (auto to = renamed.find(c.second[n]); to != renamed.end()) // a byte: the next one is a flag (hers has it on 245)
                c.second[n] = to->second;
        }
    for (const auto &c : theirs.all)
        if (hers(c.second[0]))
            out.all.push_back(c);
    chain = out.bytes();
    return true;
}
inline void rename_hull(std::vector<uint8_t> &ccl, const std::map<uint8_t, uint8_t> &renamed) {
    for (size_t at = kCclHead; at + kCclRow <= ccl.size(); at += kCclRow)
        for (size_t k : {at + 4, at + 6}) {
            const uint16_t id = rd<uint16_t>(ccl, k);
            if (auto to = id > 0xff ? renamed.end() : renamed.find((uint8_t)id); to != renamed.end())
                wr<uint16_t>(ccl, k, to->second);
        }
}

// The outfit's body files with Deborah in them, out of the stage costume's own (`from...`).
struct Body {
    std::vector<uint8_t> model, mrl, chain, ccl; // chain, ccl: empty when it has none
};
inline bool carry(Body &body, const std::vector<uint8_t> &fromModel, const std::vector<uint8_t> &fromMrl, const std::vector<uint8_t> &fromChain, std::string &why) {
    Model from, to;
    Mrl theirs, mrl;
    if (!from.parse(fromModel) || !theirs.parse(fromMrl) || !to.parse(body.model) || !mrl.parse(body.mrl))
        return why = "Deborah: a body cannot be read", false;
    const std::set<uint32_t> mats = materials_of(from, theirs);
    std::map<uint8_t, uint8_t> renamed;
    Body out = body;
    if (mats.empty() || !new_ids(to.boneIds, renamed) || !add_bones(out.model, fromModel, renamed) || !to.parse(out.model))
        return why = "Deborah: no room for her bones", false;
    std::vector<NewMesh> meshes;
    std::vector<uint32_t> hashes;
    if (!meshes_of(from, to, mats, meshes, hashes))
        return why = "Deborah: her meshes do not fit the body", false;
    out.model = build(to, hashes, meshes);
    for (size_t k = 0; k < 3; k++) // what is out of the screen is told by the ball at 0x40 and the box: both hold her too
        wr<float>(out.model, 0x60 + k * 4, std::max(rd<float>(out.model, 0x60 + k * 4), rd<float>(fromModel, 0x60 + k * 4)));
    double apart = 0;
    for (size_t k = 0; k < 3; k++)
        apart += std::pow((double)rd<float>(fromModel, 0x40 + k * 4) - rd<float>(out.model, 0x40 + k * 4), 2);
    wr<float>(out.model, 0x4c, std::max(rd<float>(out.model, 0x4c), (float)(std::sqrt(apart) + rd<float>(fromModel, 0x4c))));
    for (uint32_t m : mats) {
        Mrl next;
        if (!next.parse(add_material(mrl, theirs, (uint32_t)theirs.find(from.material_hash(m)), new_name(from.material_hash(m)))))
            return why = "Deborah: her materials cannot be added", false;
        mrl = next;
    }
    out.mrl = mrl.d;
    if (!add_chains(out.chain, fromChain, renamed))
        return why = "Deborah: her chains cannot be added", false;
    rename_hull(out.ccl, renamed);
    if (!to.parse(out.model))
        return why = "Deborah: the body with her does not read", false;
    body = std::move(out);
    return true;
}
// The same in a composed plan, last of what changes its body. Her textures are the receiver's own and stay in the archive.
inline bool plan_carry(Plan &plan, const Sources &src, const Unpack &unpack, std::string &why) {
    const std::vector<ArcEntry> &recv = src[src.receiver];
    const std::string path = body_path(recv);
    std::map<uint32_t, std::vector<uint8_t>> own; // the stage costume's files by type
    const std::map<uint32_t, std::string> chains = chain_paths(recv);
    const auto chain = chains.find(kChainType);
    auto is = [&](const ArcEntry &e, uint32_t type) { return e.type == type && (e.path == path || (type != kModelType && type != kMrlType && chain != chains.end() && e.path == chain->second)); };
    for (size_t i = 0; i < recv.size(); i++)
        for (uint32_t type : {kModelType, kMrlType, kChainType})
            if (is(recv[i], type) && !unpack(src.receiver, i, own[type]))
                return why = "Deborah: her costume cannot be read", false;
    std::map<uint32_t, PlanEntry *> at;
    std::map<uint32_t, std::vector<uint8_t>> files;
    for (PlanEntry &p : plan[""])
        for (uint32_t type : {kModelType, kMrlType, kChainType, kCclType})
            if (is(p.entry, type)) {
                files[type] = p.data;
                if (p.source >= 0 && !unpack(p.source, p.index, files[type]))
                    return why = "the body cannot be read", false;
                at[type] = &p;
            }
    if (!at.count(kModelType) || !at.count(kMrlType) || chain == chains.end())
        return why = "Deborah: no body to put her on", false;
    Body body{files[kModelType], files[kMrlType], files[kChainType], files[kCclType]};
    if (!carry(body, own[kModelType], own[kMrlType], own[kChainType], why))
        return false;
    const std::pair<uint32_t, const std::vector<uint8_t> *> made[] = {{kModelType, &body.model}, {kMrlType, &body.mrl}, {kChainType, &body.chain}, {kCclType, &body.ccl}};
    for (const auto &m : made)
        if (at.count(m.first))
            *at[m.first] = PlanEntry{-1, 0, at[m.first]->entry, *m.second};
    if (!at.count(kChainType)) { // clothes without a chain of their own
        const auto e = std::find_if(recv.begin(), recv.end(), [&](const ArcEntry &x) { return is(x, kChainType); });
        plan[""].push_back(PlanEntry{-1, 0, *e, body.chain});
    }
    return true;
}
} // namespace passenger

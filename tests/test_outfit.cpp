// Host tests of src/outfit.h and outfit_model.h on a made-up model and material file. The real archives are checked by
// tools/outfit_host.cpp against tools/re6_outfit_swap.py (every checked pair, byte for byte after unpacking).
#include <cassert>
#include <cstdio>
#include "../src/figure.h"

using namespace outfit;

template <typename T> static void put(std::vector<uint8_t> &d, size_t at, T v) {
    if (d.size() < at + sizeof v)
        d.resize(at + sizeof v);
    memcpy(d.data() + at, &v, sizeof v);
}
// A model with bones 0, 2, 3 (box min 0, one unit per 1000 steps), one material and one drawn skin mesh of two
// triangles: a neck strip at y 140..150 within 3 units of the axis (x 0, z -1), weighted to bone 2 then 3.
static std::vector<uint8_t> model() {
    std::vector<uint8_t> d(0x80, 0);
    memcpy(d.data(), "MOD\0", 4);
    put<uint16_t>(d, 4, 0xd3), put<uint16_t>(d, 6, 3), put<uint16_t>(d, 8, 1), put<uint16_t>(d, 10, 1);
    const uint8_t ids[3] = {0, 2, 3};
    uint32_t bones = 0x80, groups = bones + 3 * (24 + 128) + 256;
    for (int i = 0; i < 3; i++)
        put<uint8_t>(d, bones + i * 24, ids[i]);
    put<float>(d, bones + 88 * 3, 32.767f); // inverse bind diagonal: 0.001 units per step
    d.resize(groups + 32, 0);                // one group, id 0
    uint32_t mats = groups + 32, rows = mats + 4;
    put<uint32_t>(d, mats, 0x11111111);
    std::vector<uint8_t> vb;
    const double xyz[4][3] = {{-2, 140, -1}, {2, 140, -1}, {-2, 150, -1}, {2, 150, -1}};
    for (auto &p : xyz) {
        std::vector<uint8_t> v(28, 0);
        for (int a = 0; a < 3; a++)
            put<uint16_t>(v, a * 2, (uint16_t)std::lround((p[a] + (a == 1 ? -130 : 10)) / 0.001));
        put<uint16_t>(v, 6, 32767);       // weight 0 = 1
        put<uint8_t>(v, 16, p[1] < 145 ? 1 : 2); // bone index 1 (id 2) or 2 (id 3)
        vb.insert(vb.end(), v.begin(), v.end());
    }
    for (int a = 0; a < 3; a++)
        put<float>(d, 0x50 + a * 4, a == 1 ? 130.0f : -10.0f);
    std::vector<uint8_t> row(kRow, 0);
    put<uint16_t>(row, 0, kDrawn), put<uint16_t>(row, 2, 4), put<uint32_t>(row, 4, 0x01000000);
    row[10] = 28, put<uint32_t>(row, 20, 0x14d40020), put<uint32_t>(row, 28, 6), row[37] = 2, put<uint16_t>(row, 38, 1);
    put<uint16_t>(row, 42, 3);
    d.resize(rows);
    d.insert(d.end(), row.begin(), row.end());
    uint32_t boxCount = 2;
    d.insert(d.end(), (uint8_t *)&boxCount, (uint8_t *)&boxCount + 4);
    for (uint32_t b : {1u, 2u}) {
        std::vector<uint8_t> box(kBox, 0);
        put<uint32_t>(box, 0, b);
        d.insert(d.end(), box.begin(), box.end());
    }
    uint32_t vbAt = (uint32_t)d.size();
    d.insert(d.end(), vb.begin(), vb.end());
    uint32_t ibAt = (uint32_t)d.size();
    for (uint16_t i : {0, 1, 2, 2, 1, 3})
        d.insert(d.end(), (uint8_t *)&i, (uint8_t *)&i + 2);
    put<uint32_t>(d, 0xc, 4), put<uint32_t>(d, 0x10, 6), put<uint32_t>(d, 0x14, 2), put<uint32_t>(d, 0x18, (uint32_t)vb.size());
    put<uint32_t>(d, 0x24, bones), put<uint32_t>(d, 0x28, groups), put<uint32_t>(d, 0x2c, mats), put<uint32_t>(d, 0x30, rows);
    put<uint32_t>(d, 0x34, vbAt), put<uint32_t>(d, 0x38, ibAt), put<uint32_t>(d, 0x3c, (uint32_t)d.size());
    d.resize(d.size() + 4, 0);
    return d;
}
// An MRL with one material (name hash `name`) naming texture `tex` and the shared blood map.
static std::vector<uint8_t> mrl(uint32_t name, const char *tex) {
    std::vector<uint8_t> d(0x20, 0);
    memcpy(d.data(), "MRL\0", 4);
    put<uint32_t>(d, 8, 1), put<uint32_t>(d, 0xc, 2), put<uint32_t>(d, 0x14, 0x20), put<uint32_t>(d, 0x18, 0x20 + 2 * 76);
    for (const char *t : {tex, "data\\chara\\textures\\pl_Blood_BM"}) {
        std::vector<uint8_t> r(76, 0);
        memcpy(r.data() + 12, t, strlen(t));
        d.insert(d.end(), r.begin(), r.end());
    }
    std::vector<uint8_t> row(60, 0);
    put<uint32_t>(row, 4, name), put<uint32_t>(row, 8, 36), put<uint32_t>(row, 0x34, 0x20 + 2 * 76 + 60);
    d.insert(d.end(), row.begin(), row.end());
    for (uint32_t value : {1u, 2u, 0u}) { // texture rows 1, 2, then the end of the parameters
        std::vector<uint8_t> p(12, 0);
        put<uint32_t>(p, 0, value ? 0xcdc3u : 0u), put<uint32_t>(p, 4, value);
        d.insert(d.end(), p.begin(), p.end());
    }
    return d;
}

int main() {
    // tucking leaves the chin, the ears and the skull; the throat and the nape beside the jaw may move
    assert(above_neck({0, 147, 7}) && above_neck({5, 146, 2}) && above_neck({7, 156, -3}));
    assert(!above_neck({0, 145, 2}) && !above_neck({0, 148, -7}));
    { // an outfit's textures renamed for the receiver, the same length, and back
        std::string path = "data\\chara\\pl\\pl0600\\model\\pl0690_15_dress_BM", tag = outfit::texture_tag(1, 0x10);
        std::string alias = outfit::texture_alias(path, tag);
        assert(tag == "m0110" && alias == "data\\chara\\pl\\pl0600\\m0110\\pl0690_15_dress_BM" && alias.size() == path.size());
        assert(outfit::texture_origin(alias) == path && outfit::texture_origin(path) == path);
        assert(outfit::texture_alias(path, "") == path && outfit::texture_alias("data\\chara\\textures\\pl_VTF", tag) == "data\\chara\\textures\\pl_VTF");
        assert(outfit::texture_origin("effect\\mod\\000c\\md000c_AM") == "effect\\mod\\000c\\md000c_AM");
    }
    { // a body shape moves vertices alone, behind the box too: a loaded model takes it by its vertices (live.cpp)
        std::vector<uint8_t> plain = model(), shaped, other;
        Model p, s;
        assert(p.parse(plain));
        put<float>(plain, 0x54, 80.0f), put<float>(plain, 0x58, -14.0f); // the strip's lower end at the buttocks' height
        for (int v = 0; v < 4; v++)
            put<int16_t>(plain, p.vb + v * 28 + 4, 0); // on the box's back face
        shaped = plain;
        assert(figure::shape(shaped, figure::Figure()) && shaped == plain);
        assert(figure::shape(shaped, figure::Figure{100, 100, 130}) && shaped != plain && s.parse(shaped));
        assert(rd<int16_t>(shaped, p.vb + 4) < 0 && s.position(p.vb).z < -14.5);
        assert(outfit::vertices_only(plain, shaped) && outfit::vertices_only(plain, plain));
        other = shaped, other[p.ib] ^= 1; // a triangle, the box, another size: another model
        assert(!outfit::vertices_only(plain, other));
        other = shaped, put<float>(other, 0x50, -11.0f);
        assert(!outfit::vertices_only(plain, other));
        other = shaped, other.push_back(0);
        assert(!outfit::vertices_only(plain, other));
    }
    Model m;
    assert(m.parse(model()));
    assert(build(m, {}, {}) == m.d); // nothing appended: the same bytes
    assert(m.boneIds.size() == 3 && std::abs(m.scale - 0.001) < 1e-9);
    { // a vertex a little behind the box (a mod's): signed steps, not 65526 of them ahead
        Model b = m;
        b.d[b.vb + 4] = 0xf6, b.d[b.vb + 5] = 0xff;
        assert(std::abs(b.position(b.vb).z - (b.lo[2] - 10 * b.scale)) < 1e-9);
    }
    Vec3 p = m.position(m.vb);
    assert(std::abs(p.x + 2) < 1e-6 && std::abs(p.y - 140) < 1e-6 && std::abs(p.z + 1) < 1e-6);

    { // a neck narrower than the body's neck opening: its hem goes out past the edge and under the skin, its top stays
        std::vector<uint8_t> neck = m.d;
        std::vector<Vec3> skin;
        for (double r = 3; r < 9; r += 0.2)
            for (double a = 0; a < 6.3; a += 0.05)
                skin.push_back({kAxisX + r * std::sin(a), 141 - (r - 3) / 2, kAxisZ + r * std::cos(a)});
        assert(close_hem(neck, {0}, skin) == 2 && close_hem(neck, {1}, skin) == 0);
        Model after;
        assert(after.parse(neck));
        const Vec3 hem = after.position(after.vb), top = after.position(after.vb + 2 * 28);
        assert(axis_r(hem) > 3.5 && hem.x < 0 && hem.y < 141 - (axis_r(hem) - 3) / 2 - 0.2 && top.y == m.position(m.vb + 2 * 28).y);
    }

    // graft the whole strip (cut 139) into a copy: one mesh, two boxes, a new material in model and MRL
    Mrl recvMrl, donorMrl;
    assert(recvMrl.parse(mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM")));
    assert(donorMrl.parse(mrl(0x68b3d093, "data\\chara\\pl\\pl0600\\model\\pl0690_16_arm_BM")));
    Model donor = m;
    put<uint32_t>(donor.d, donor.matsAt, 0x68b3d093);
    assert(donor.parse(donor.d));
    Graft g;
    // the donor's own skin where the neck is: the neck still grafted (no hole), tucked under it
    assert(graft(donor, {{"body", donorMrl}}, donorMrl, m, recvMrl, 139.0, g) && g.triangles == 2);
    for (const auto &kv : donor.vertices()) // the donor's skin moved 5 back: the neck is open
        put<uint16_t>(donor.d, kv.first + 4, (uint16_t)(rd<uint16_t>(donor.d, kv.first + 4) - 5000));
    assert(donor.parse(donor.d));
    g = Graft();
    assert(graft(donor, {{"body", donorMrl}}, donorMrl, m, recvMrl, 139.0, g)); // its arm map: the donor's skin, kept
    assert(g.triangles == 2 && g.grafted == std::set<uint32_t>{1} && g.keep == (std::set<uint32_t>{0, 1}));
    Model out;
    assert(out.parse(g.model) && out.meshes == 2 && out.materials == 2 && out.boxCount == 4 && out.nidx == 12);
    assert(rd<uint16_t>(out.d, out.row(1) + 38) == 2 && (rd<uint32_t>(out.d, out.row(1) + 4) >> 12 & 0xfff) == 1);
    Mrl merged;
    assert(merged.parse(g.mrls["body"]) && merged.mats == 2 && merged.texs == 3);
    assert(merged.main_map(1) == "pl0590_00skin_bm" && merged.main_map(0) == "pl0690_16_arm_bm");
    assert(merged.find(out.material_hash(1)) == 1);
    // a cut above the strip grafts nothing
    Graft none;
    assert(!graft(donor, {{"body", donorMrl}}, donorMrl, m, recvMrl, 151.0, none));
    // the donor head's neck base: "face" skin below a height, taken as it is, with the textures it names
    Mrl faceMrl;
    assert(faceMrl.parse(mrl(0x11111111, "data\\chara\\pl\\pl0100\\model\\pl0190_00face_BM")));
    Graft base;
    assert(graft(donor, {{"body", donorMrl}}, donorMrl, m, faceMrl, 0, base, 12.0, 151.0) && base.triangles == 2);
    assert(base.textures.count("data\\chara\\pl\\pl0100\\model\\pl0190_00face_bm"));
    assert(!graft(donor, {{"body", donorMrl}}, donorMrl, m, faceMrl, 0, none, 12.0, 139.0)); // nothing that low
    assert(!graft(donor, {{"body", donorMrl}}, donorMrl, m, recvMrl, 0, none, 12.0, 151.0)); // no face skin
    // an event face cut at the neck: triangles with a corner below the height drawn empty, the layout kept
    std::vector<uint8_t> face = m.d;
    assert(trim_below(face, 100) == 0 && face == m.d);
    assert(trim_below(face, 151) == 2 && face.size() == m.d.size());
    Model cut;
    assert(cut.parse(face) && rd<uint16_t>(face, cut.ib) == rd<uint16_t>(face, cut.ib + 2) && rd<uint16_t>(face, cut.ib) == rd<uint16_t>(face, cut.ib + 4));

    // the collar: a cloth vertex 2.5 units from the axis beside a neck of radius 3 moves out to 3.8 (margin 0.8)
    std::vector<uint8_t> cloth = m.d;
    std::vector<Vec3> neck = {{3, 144.5, -1}}; // a push needs clothing in the neck point's own bin
    put<uint32_t>(cloth, m.matsAt, 0x22222222);
    size_t at = m.vb + 28; // vertex 1: x 2, y 140
    put<uint16_t>(cloth, at, (uint16_t)std::lround((2.5 + 10) / 0.001));
    put<uint16_t>(cloth, at + 2, (uint16_t)std::lround((144.5 - 130) / 0.001));
    double moved = clear_collar(cloth, neck, {});
    Model eased;
    assert(eased.parse(cloth) && moved > 1.2 && moved < 1.4 && std::abs(axis_r(eased.position(at)) - 3.8) < 0.01);

    // names and the pair table
    assert(variant_of("data\\a\\pl0590", "data\\A\\pl0590").empty() && variant_of("data\\a\\pl0590_1", "data\\a\\pl0590") == "_1");
    assert(variant_of("data\\a\\pl0590_x", "data\\a\\pl0590") == "-");
    assert(variant_of("data\\a\\plx590_1", "data\\a\\pl0590") == "_1" && variant_of("data\\a\\plx591_1", "data\\a\\pl0590") == "-");
    int c;
    uint8_t costume;
    assert(outfit_parse("Ada.Omake00", c, costume) && c == 6 && costume == 0x10 && outfit_format(6, 0x10) == "Ada.Omake00");
    assert(!outfit_parse("Ada.Nothing", c, costume) && !outfit_parse("Ada", c, costume));
    assert(outfit_parse("Sherry.Europe@Resident Evil Requiem - Sherry Birkin", c, costume) && c == 5 && costume == 0x00 &&
           outfit_mod_of("Sherry.Europe@Resident Evil Requiem - Sherry Birkin") == "Resident Evil Requiem - Sherry Birkin" &&
           outfit_mod_of("Ada.Omake00").empty());
    assert(body_archive(5, 0x10) == "upl05sherryomake00.arc" && head_archive(5, 0x10) == "upl05headsherryomake00.arc");
    for (const OutfitPair &p : kOutfitPairs)
        assert(outfit_candidate(p.character, p.costume) && outfit_candidate(p.donorCharacter, p.donorCostume) &&
               p.character != p.donorCharacter && outfit_cut(p.character, p.costume, p.donorCharacter, p.donorCostume) == p.cut);
    { // a hidden part's mesh: its indices all its first vertex (nothing drawn), the row left as it is
        std::vector<uint8_t> d = model(), skin = mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM");
        std::vector<uint8_t> row(d.begin() + rd<uint32_t>(d, 0x30), d.begin() + rd<uint32_t>(d, 0x30) + kRow);
        assert(hide_meshes(d, skin, {"pl0590_20_shirts_bm"}) == 0);
        assert(hide_meshes(d, skin, {"pl0590_00skin_bm"}) == 1);
        uint32_t ib = rd<uint32_t>(d, 0x38);
        for (int k = 0; k < 6; k++)
            assert(rd<uint16_t>(d, ib + k * 2) == 0);
        assert(std::equal(row.begin(), row.end(), d.begin() + rd<uint32_t>(d, 0x30)));
        assert(hide_meshes(d, {1, 2, 3}, {"pl0590_00skin_bm"}) == -1);
    }
    { // a mod's body archive with an extra head model first: the body is the largest player model
        std::vector<ArcEntry> e(3);
        e[0].path = "data\\chara\\pl\\pl0100\\model\\pl0173", e[0].type = kModelType, e[0].size = 623900;
        e[1].path = "effect\\mod\\000c\\md000c_02", e[1].type = kModelType, e[1].size = 9000000;
        e[2].path = "data\\chara\\pl\\pl0100\\model\\pl0170", e[2].type = kModelType, e[2].size = 2554060;
        assert(body_path(e) == e[2].path);
        assert(body_path({}) == "");
    }
    { // the receiver's collision capsules on a donor's model: one on a bone it lacks loses its size, the rest stay
        std::vector<uint8_t> d(16 + 2 * 64, 0);
        put<uint16_t>(d, 16 + 4, 2), put<uint16_t>(d, 16 + 6, 3), put<float>(d, 16 + 0x2c, 5.0f);
        put<uint16_t>(d, 80 + 4, 120), put<uint16_t>(d, 80 + 6, 122), put<float>(d, 80 + 0x2c, 5.2f);
        std::vector<uint8_t> f = fit_ccl(d, {0, 2, 3});
        assert(std::equal(f.begin(), f.begin() + 80, d.begin()) && rd<uint32_t>(f, 80 + 4) == 0 && rd<float>(f, 80 + 0x2c) == 0);
        assert(f.size() == d.size() && fit_ccl(d, {0, 2, 3, 120, 122}) == d);
    }
    { // a texture set loaded without the body (a costume borrowing it): it holds every texture its materials name
        const std::string cloth = "data\\chara\\pl\\pl0500\\m0500\\pl0520_30Holster_NM", blood = "data\\chara\\textures\\pl_Blood_BM";
        auto entry = [](uint32_t type, const std::string &path, std::vector<uint8_t> data = {}) {
            ArcEntry e;
            e.type = type, e.path = path;
            return PlanEntry{-1, 0, e, data};
        };
        Sources src;
        src.receiverSets.push_back({"upltex0500_0.arc", 1});
        Plan plan;
        plan[""] = {entry(kTexType, cloth), entry(kTexType, blood), entry(kTexType, "data\\unused_BM")};
        plan["upltex0500_0.arc"] = {entry(kTexType, blood), entry(kMrlType, "data\\chara\\pl\\pl0500\\model\\pl0500_0", mrl(0x11111111, cloth.c_str()))};
        std::string why;
        Unpack none = [](int, size_t, std::vector<uint8_t> &) { return false; };
        assert(plan_complete_sets(plan, src, none, why));
        const auto &set = plan["upltex0500_0.arc"];
        assert(set.size() == 3 && set[0].entry.path == cloth && set[1].entry.path == blood && plan[""].size() == 3);
        assert(plan_complete_sets(plan, src, none, why) && plan["upltex0500_0.arc"].size() == 3); // nothing twice
    }
    { // a mod's Wears= line
        float cut = 0;
        const std::string w = "Helena.Usa, Helena.Omake00:136 ,Ada.A:9, Ada.B, Leon.Usa";
        assert(outfit_wears(w, 1, 0x00, cut) && cut == -1 && outfit_wears(w, 1, 0x10, cut) && cut == 136);
        assert(!outfit_wears(w, 1, 0x01, cut) && !outfit_wears(w, 6, 0x00, cut)); // not named; no height on the neck
        assert(!outfit_wears(w, 6, 0x01, cut) && !outfit_wears(w, 0, 0x00, cut) && !outfit_wears("", 1, 0x00, cut)); // no candidates
    }
    { // a mod's head archive over another costume's: its files first, nothing of the other's lost
        auto file = [](const char *path, uint32_t type) { ArcEntry e; e.path = path, e.type = type; return e; };
        const std::vector<ArcEntry> base{file("a\\Face", 1), file("a\\face", 2), file("a\\skin", 2)}, over{file("a\\face", 1), file("a\\hat", 2), file("a\\hat", 2)};
        const auto plan = outfit::merge_archives(base, over);
        assert(plan.size() == 4 && plan[0].source == 1 && plan[0].index == 0 && plan[1].source == 0 && plan[1].index == 1);
        assert(plan[2].source == 0 && plan[2].index == 2 && plan[3].source == 1 && plan[3].index == 1);
    }
    puts("outfit ok");
}

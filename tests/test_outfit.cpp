// Host tests of src/outfit.h and outfit_model.h on a made-up model and material file. The real archives are checked by
// tools/outfit_host.cpp against tools/re6_outfit_swap.py (every checked pair, byte for byte after unpacking).
#include <cassert>
#include <cstdio>
#include "../src/figure.h"
#include "../src/passenger.h"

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
// The same with a shadow beside it, a mesh no distance draws, of vertices of its own: a triangle on three of the strip's points and one
// that leaves them.
static std::vector<uint8_t> shaded_model() {
    std::vector<uint8_t> d = model();
    const uint32_t rows = rd<uint32_t>(d, 0x30), vb = rd<uint32_t>(d, 0x34), ib = rd<uint32_t>(d, 0x38);
    std::vector<uint8_t> row(d.begin() + rows, d.begin() + rows + kRow), points(d.begin() + vb, d.begin() + vb + 3 * 28), away(points.end() - 28, points.end());
    put<uint16_t>(away, 0, 100), points.insert(points.end(), away.begin(), away.end());
    put<uint16_t>(row, 0, kHidden), put<uint32_t>(row, 4, 0xff001000), put<uint32_t>(row, 16, 4 * 28), put<uint32_t>(row, 24, 6), row[37] = 0;
    std::vector<uint8_t> index;
    for (uint16_t i : {0, 1, 2, 0, 1, 3})
        put<uint16_t>(index, index.size(), i);
    d.insert(d.begin() + ib + 12, index.begin(), index.end());
    d.insert(d.begin() + ib, points.begin(), points.end());
    d.insert(d.begin() + rows + kRow, row.begin(), row.end());
    put<uint16_t>(d, 8, 2), put<uint32_t>(d, 0xc, 8), put<uint32_t>(d, 0x10, 12), put<uint32_t>(d, 0x14, 4), put<uint32_t>(d, 0x18, 8 * 28);
    put<uint32_t>(d, 0x34, vb + kRow), put<uint32_t>(d, 0x38, ib + kRow + 4 * 28), put<uint32_t>(d, 0x3c, ib + kRow + 4 * 28 + 24);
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

// A chain file of a breast's two joints, its cone forward and 0.8 wide.
static std::vector<uint8_t> breast_chain() {
    std::vector<uint8_t> d(60 + 80 + 2 * 96, 0);
    put<uint32_t>(d, 16, 1), put<uint32_t>(d, 60, 2);
    for (size_t j = 0; j < 2; j++) {
        const size_t at = 140 + j * 96;
        put<uint16_t>(d, at, (uint16_t)(120 + j)), put<float>(d, at + 80, 0.8f);
        put<float>(d, at + 24, 1), put<float>(d, at + 36, 1), put<float>(d, at + 48, -1);
    }
    return d;
}

int main() {
    { // a breast's chain on another woman's joints: the cone leans along them, and is narrower the farther they are from the surface
        const std::set<uint8_t> ids = {120, 121};
        Bones was, now;
        was.n = 2, was.id = {120, 121}, was.parent = {255, 0}, was.world = {{0, 0, 0}, {0, 0, 8}};
        now = was;
        std::vector<uint8_t> d = breast_chain();
        fit_chains(d, was, now, ids);
        assert(d == breast_chain()); // joints that stayed
        now.world = {{0, 0, -8}, {0, 0, 4}};
        fit_chains(d, was, now, ids);
        assert(std::fabs(rd<float>(d, 140 + 80) - 0.4f) < 1e-5 && std::fabs(rd<float>(d, 140 + 24) - 1) < 1e-5 && rd<float>(d, 236 + 80) == 0.8f);
        d = breast_chain(), now.world = {{0, 0, 0}, {0, -6, 6}}; // hanging: the axis follows, the angle stays
        fit_chains(d, was, now, ids);
        assert(std::fabs(rd<float>(d, 140 + 20) + std::sqrt(0.5f)) < 1e-5 && std::fabs(rd<float>(d, 140 + 24) - std::sqrt(0.5f)) < 1e-5 && std::fabs(rd<float>(d, 140 + 80) - 0.8f) < 1e-5);
        for (size_t cut : {size_t(10), size_t(100), d.size() - 1}) { // damaged: left alone
            std::vector<uint8_t> part(breast_chain());
            part.resize(cut);
            const std::vector<uint8_t> old = part;
            fit_chains(part, was, now, ids);
            assert(part == old);
        }
    }
    // tucking leaves the chin, the ears and the skull; the throat and the nape beside the jaw may move
    assert(above_neck({0, 147, 7}) && above_neck({5, 146, 2}) && above_neck({7, 156, -3}));
    assert(!above_neck({0, 145, 2}) && !above_neck({0, 148, -7}));
    assert(!above_neck({0, 153, 7}, outfit::kMansNeck) && !above_neck({0, 158, -7}, outfit::kMansNeck) && above_neck({0, 157, 7}, outfit::kMansNeck)); // the men's lie higher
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

    { // a neck under a collar goes inside it, runs out again over the collar's edge, and is itself further up
        std::vector<Vec3> collar;
        for (double a = 0; a < 6.3; a += 0.05)
            for (double r : {1.6, 2.4})
                collar.push_back({kAxisX + r * std::sin(a), 0, kAxisZ + r * std::cos(a)});
        const double wide = axis_r(p);
        double before = 0;
        for (double top : {139.5, 138.5, 137.5, 136.5, 135.5, 134.5}) { // the neck's lower end in it, then further and further over it
            std::vector<uint8_t> neck = m.d;
            for (Vec3 &c : collar)
                c.y = top;
            const int moved = tuck_under(neck, {0}, collar, 0.3, 1e9, {}, kTuckFade);
            Model after;
            assert(after.parse(neck) && moved == (top > 135 ? 2 : 0));
            const double r = axis_r(after.position(after.vb));
            assert(r >= before - 1e-3 && r <= wide + 1e-3 && (top < 139 || std::abs(r - 1.3) < 0.01) && (top > 136 || std::abs(r - wide) < 2e-3));
            assert(axis_r(after.position(after.vb + 2 * 28)) == axis_r(m.position(m.vb + 2 * 28))); // its top
            before = r;
        }
    }
    { // hair in a collar goes inside it and no longer swings; what is over the collar's reach stays, a rose on the head pulls nothing
        std::vector<Vec3> collar;
        for (double y = 135; y < 139.6; y += 0.3)
            for (double a = 0; a < 6.3; a += 0.05)
                collar.push_back({kAxisX + 4 * std::sin(a), y, kAxisZ + 4 * std::cos(a)}), collar.push_back({kAxisX + 0.1 * std::sin(a), y + 20, kAxisZ + 0.1 * std::cos(a)});
        std::vector<uint8_t> hair = m.d, none = m.d;
        const uint8_t swings = 2, hangs = 1;
        for (auto *d : {&hair, &none}) { // each bone on the one before, the last one a chain's
            for (uint8_t i = 0; i < 3; i++)
                (*d)[m.bonesAt + i * 24 + 1] = (uint8_t)(i - 1);
            (*d)[m.bonesAt + swings * 24] = 130;
        }
        for (const auto &v : m.vertices())
            hair[v.first + 16] = none[v.first + 16] = swings;
        assert(tuck_hair(none, {0}, {}) == 0 && none[m.vb + 16] == swings);
        const int moved = tuck_hair(hair, {0}, collar);
        Model after;
        assert(moved > 0 && after.parse(hair));
        assert(hair[m.vb + 16] == hangs && axis_r(after.position(after.vb)) < axis_r(m.position(m.vb)) - 0.1);
        assert(bones_at(0x14d40020) == std::make_pair(16, 4) && bones_at(0x12345678).second == 0);
    }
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

    { // what lies out over the clothes at a man's throat goes under them; as high up a woman's jaw stays
        std::vector<Vec3> clothes;
        for (double y = 135; y < 160; y += 0.3)
            for (double a = 0; a < 6.3; a += 0.05)
                clothes.push_back({kAxisX + 1.2 * std::sin(a), y, kAxisZ + 1.2 * std::cos(a)});
        Model lifted = m;
        put<float>(lifted.d, 0x58, -4.0f); // two points at y 140, two at 150, before the neck
        std::vector<uint8_t> man = lifted.d, woman = lifted.d;
        assert(tuck_under(man, {0}, clothes, 0.3, kNoGraft, kMansNeck) == 4 && tuck_under(woman, {0}, clothes, 0.3, kNoGraft) == 2);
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
    // a character's own costumes: any of them, the agent's not
    assert(outfit_own(6, 0x00, 6, 0x02) && outfit_own(1, 0x00, 1, 0x10) && outfit_own(6, 0x01, 6, 0x12) && !outfit_own(6, 0x00, 6, 0x00));
    assert(!outfit_own(6, 0x00, 5, 0x00) && !outfit_own(7, 0x00, 7, 0x02) && !outfit_own(6, 0x00, 6, 0x07));
    assert(outfit_any_costume(6, [](uint8_t id) { return id == 0x02; }) && !outfit_any_costume(6, [](uint8_t id) { return id == 0x07; }));
    { // a hidden part's mesh: its indices all its first vertex (nothing drawn), the row left as it is
        std::vector<uint8_t> d = model(), skin = mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM");
        std::vector<uint8_t> row(d.begin() + rd<uint32_t>(d, 0x30), d.begin() + rd<uint32_t>(d, 0x30) + kRow);
        assert(hide_meshes(d, skin, {{"pl0590_20_shirts_bm", {}}}) == 0);
        assert(hide_meshes(d, skin, {{"pl0590_00skin_bm", {}}}) == 1);
        uint32_t ib = rd<uint32_t>(d, 0x38);
        for (int k = 0; k < 6; k++)
            assert(rd<uint16_t>(d, ib + k * 2) == 0);
        assert(std::equal(row.begin(), row.end(), d.begin() + rd<uint32_t>(d, 0x30)));
        assert(hide_meshes(d, {1, 2, 3}, {{"pl0590_00skin_bm", {}}}) == -1);
    }
    { // and its shadow: of a mesh no distance draws, the triangles on the hidden points alone
        std::vector<uint8_t> d = shaded_model(), skin = mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM");
        const uint32_t at = rd<uint32_t>(d, 0x38) + 12;
        const std::vector<uint8_t> whole = d;
        assert(hide_meshes(d, skin, {{"pl0590_20_shirts_bm", {}}}) == 0 && d == whole);
        assert(hide_meshes(d, skin, {{"pl0590_00skin_bm", {}}}) == 1);
        const uint16_t want[6] = {0, 0, 0, 0, 1, 3};
        for (int k = 0; k < 6; k++)
            assert(rd<uint16_t>(d, at + k * 2) == want[k]);
    }
    { // of a map hidden in part: the triangles whose middle is there; of a mesh of it with no coordinates, those on their points
        std::vector<uint8_t> d = shaded_model(), skin = mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM");
        const uint32_t rows = rd<uint32_t>(d, 0x30) + kRow, ib = rd<uint32_t>(d, 0x38);
        put<uint16_t>(d, rows, 0x1020), put<uint32_t>(d, rows + 4, 0x01000000), put<uint32_t>(d, rows + 20, 0xb0983013);
        put<uint16_t>(d, rd<uint32_t>(d, 0x34) + 3 * 28 + 20, 0x3c00); // u 1 at the last point: the second triangle's middle is at 1/3
        auto left = [&](bool first) {
            std::vector<uint8_t> to = d;
            assert(hide_meshes(to, skin, {{"pl0590_00skin_bm", {"#1", [=](double u, double) { return (u < 0.1) == first; }}}}) == 1);
            std::vector<uint16_t> out;
            for (int k = 0; k < 12; k++)
                out.push_back(rd<uint16_t>(to, ib + k * 2));
            return out;
        };
        assert(left(true) == (std::vector<uint16_t>{0, 0, 0, 2, 1, 3, 0, 0, 0, 0, 1, 3}));
        assert(left(false) == (std::vector<uint16_t>{0, 1, 2, 2, 2, 2, 0, 1, 2, 0, 1, 3}));
        assert(hide_meshes(d, skin, {{"pl0590_00skin_bm", {"#1", [](double, double) { return false; }}}}) == 0);
    }
    { // a moved part's mesh: resized and tilted back round its middle, then up and ahead; its normals turn with it
        std::vector<uint8_t> d = model(), skin = mrl(0x11111111, "data\\chara\\pl\\pl0500\\model\\pl0590_00skin_BM");
        uint32_t vb = rd<uint32_t>(d, 0x34);
        for (int k = 0; k < 4; k++)
            for (int a = 0; a < 3; a++)
                put<uint8_t>(d, vb + k * 28 + 8 + a, a == 1 ? 254 : 127), put<uint8_t>(d, vb + k * 28 + 12 + a, a == 0 ? 254 : 127); // up; to her left
        const std::vector<uint8_t> before = d;
        Placement by;
        by.pivot[1] = 140, by.pivot[2] = -1, by.up = 2, by.ahead = 0.5, by.tilt = std::acos(-1) / 2, by.size = 1.1;
        assert(place_meshes(d, skin, {{"pl0590_20_shirts_bm", by}}) == 0 && d == before);
        assert(place_meshes(d, skin, {{"pl0590_00skin_bm", by}}) == 1);
        Model m;
        assert(m.parse(d));
        Vec3 low = m.position(vb + 28), high = m.position(vb + 3 * 28);
        assert(std::fabs(low.x - 2.2) < 0.002 && std::fabs(low.y - 142) < 0.002 && std::fabs(low.z + 0.5) < 0.002);
        assert(std::fabs(high.x - 2.2) < 0.002 && std::fabs(high.y - 142) < 0.002 && std::fabs(high.z + 11.5) < 0.002); // what was above it is now behind, past the box's low corner
        assert(d[vb + 8] == 127 && d[vb + 9] == 127 && d[vb + 10] == 0 && d[vb + 12] == 254 && d[vb + 13] == 127);
        assert(std::equal(before.begin(), before.begin() + vb, d.begin()) && std::equal(before.begin() + rd<uint32_t>(d, 0x38), before.end(), d.begin() + rd<uint32_t>(d, 0x38)));
        assert(rd<uint32_t>(d, vb + 16) == rd<uint32_t>(before, vb + 16) && rd<uint16_t>(d, vb + 6) == 32767);
        d = before, by.up = 1000; // out of what the positions can say: left whole, where it was, and no reason for another to stay
        assert(place_meshes(d, skin, {{"pl0590_00skin_bm", by}}) == 0 && d == before && place_meshes(d, {1, 2, 3}, {{"pl0590_00skin_bm", by}}) == -1);
        put<uint32_t>(d, 0x2c, (uint32_t)d.size() - 2); // a damaged model: its materials' names past its end
        assert(!m.parse(d) && place_meshes(d, skin, {{"pl0590_00skin_bm", by}}) == -1);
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
        const std::string w = "Helena.Usa, Helena.Omake00:136 ,Ada.A:9, Ada.B, Leon.Usa, Leon.Omake02";
        assert(outfit_wears(w, 1, 0x00, cut) && cut == -1 && outfit_wears(w, 1, 0x10, cut) && cut == 136);
        assert(!outfit_wears(w, 1, 0x01, cut) && !outfit_wears(w, 6, 0x00, cut)); // not named; no height on the neck
        assert(!outfit_wears(w, 6, 0x01, cut) && !outfit_wears(w, 0, 0x12, cut) && !outfit_wears("", 1, 0x00, cut)); // no candidates
        assert(outfit_wears(w, 0, 0x00, cut) && cut == -1); // a man's costume with cloth chains
        assert(outfit_candidate(2, 0x01) && outfit_candidate(3, 0x01) && !outfit_candidate(3, 0x10) && outfit_candidate(4, 0x11) && !outfit_candidate(4, 0x01) && !outfit_candidate(7, 0x00));
    }
    { // a mod's head archive over another costume's: its files first, nothing of the other's lost
        auto file = [](const char *path, uint32_t type) { ArcEntry e; e.path = path, e.type = type; return e; };
        const std::vector<ArcEntry> base{file("a\\Face", 1), file("a\\face", 2), file("a\\skin", 2)}, over{file("a\\face", 1), file("a\\hat", 2), file("a\\hat", 2)};
        const auto plan = outfit::merge_archives(base, over);
        assert(plan.size() == 4 && plan[0].source == 1 && plan[0].index == 0 && plan[1].source == 0 && plan[1].index == 1);
        assert(plan[2].source == 0 && plan[2].index == 2 && plan[3].source == 1 && plan[3].index == 1);
    }
    { // Deborah in another outfit's body: her bone (240, on bone 2) and mesh, where they were on that bone; the outfit's own 240 renamed
        const size_t bones = 0x80, binds = bones + 88 * 3;
        auto body = [&](uint8_t third, float shift) { // the third bone at `shift` right of the second, its bind turned a quarter about y
            std::vector<uint8_t> d = model();
            put<uint8_t>(d, bones + 1, 255), put<uint8_t>(d, bones + 25, 0), put<uint8_t>(d, bones + 48, third), put<uint8_t>(d, bones + 49, 1);
            put<float>(d, bones + 48 + 12, shift);
            const float turned[2][3][3] = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {{0, 0, -1}, {0, 1, 0}, {1, 0, 0}}};
            for (size_t b = 0; b < 3; b++)
                for (size_t c = 0; c < 3; c++) {
                    const auto &r = turned[b == 2];
                    for (size_t k = 0; k < 3; k++)
                        put<float>(d, binds + b * 64 + k * 16 + c * 4, 32.767f * r[k][c]);
                    const float at[3] = {-10 - (b == 2 ? shift : 0), 130, -10}; // the box's corner less the bone's place
                    put<float>(d, binds + b * 64 + 48 + c * 4, at[0] * r[0][c] + at[1] * r[1][c] + at[2] * r[2][c]);
                }
            return d;
        };
        std::vector<uint8_t> from = body(240, 3), outfit = body(240, 1);
        for (size_t k = 0; k < 3; k++) // the outfit's box is elsewhere and coarser
            put<float>(outfit, 0x50 + k * 4, k == 1 ? 100.0f : -40.0f), put<float>(outfit, binds + k * 20, 131.068f);
        auto chains = [](std::vector<uint16_t> ids) {
            std::vector<uint8_t> d(60 + ids.size() * (80 + 96), 0);
            memcpy(d.data(), "CTC\0", 4);
            put<uint32_t>(d, 16, (uint32_t)ids.size()), put<uint32_t>(d, 20, (uint32_t)ids.size());
            for (size_t i = 0; i < ids.size(); i++)
                put<uint32_t>(d, 60 + i * 80, 1), put<uint16_t>(d, 60 + ids.size() * 80 + i * 96, ids[i]);
            return d;
        };
        const char *hers = "data\\chara\\em\\em4510\\model\\em4510_01body_A_BM";
        passenger::Body made{outfit, mrl(0x11111111, "data\\own_BM"), chains({0x1f0}), std::vector<uint8_t>(16 + 64, 0)};
        put<uint16_t>(made.ccl, 16 + 4, 240);
        std::string why;
        assert(passenger::carry(made, from, mrl(0x11111111, hers), chains({120, 240}), why));
        Model a, b;
        Mrl m;
        assert(a.parse(from) && b.parse(made.model) && m.parse(made.mrl) && b.meshes == 2 && b.materials == 2 && m.mats == 2);
        assert(b.boneIds.size() == 4 && b.boneIds[2] == 249 && b.boneIds[3] == 240 && made.model[bones + 3 * 24 + 1] == 1);
        assert(m.find(b.material_hash(1)) == 1 && m.material_textures(1)[0] == hers && b.material_hash(1) != 0x11111111);
        auto on_bone = [](const Model &x, uint32_t mesh, uint32_t v, size_t bone, double (&out)[3]) { // a corner as the bone holds it
            const size_t at = x.vb + rd<uint32_t>(x.d, x.row(mesh) + 16) + v * 28, w = 0x80 + 88 * x.boneIds.size() + bone * 64;
            for (size_t c = 0; c < 3; c++) {
                out[c] = rd<float>(x.d, w + 48 + c * 4);
                for (size_t k = 0; k < 3; k++)
                    out[c] += rd<int16_t>(x.d, at + k * 2) / 32767.0 * rd<float>(x.d, w + k * 16 + c * 4);
            }
            return x.d[at + 16];
        };
        for (uint32_t v = 0; v < 4; v++) {
            double p[3], q[3];
            const size_t was = v < 2 ? 1 : 2, now = v < 2 ? 1 : 3;
            assert(on_bone(a, 0, v, was, p) == was && on_bone(b, 1, v, now, q) == now);
            if (now == 3)
                for (size_t k = 0; k < 3; k++)
                    assert(std::fabs(p[k] - q[k]) < 0.01);
        }
        passenger::Chains c;
        assert(c.parse(made.chain) && c.all.size() == 2 && rd<uint16_t>(c.all[0].second, 0) == 0x1f9 && rd<uint16_t>(c.all[1].second, 0) == 240);
        assert(rd<uint16_t>(made.ccl, 16 + 4) == 249 && passenger::half_of(1) == 0x3c00 && passenger::half_of(37) == 0x50a0 && passenger::half_of(0) == 0);
        passenger::Body none{outfit, mrl(0x11111111, "data\\own_BM"), {}, {}}; // clothes without a chain get hers alone; a costume without her, nothing
        assert(passenger::carry(none, from, mrl(0x11111111, hers), chains({120, 240}), why) && none.chain.size() == 60 + 176);
        assert(!passenger::carry(none, outfit, mrl(0x11111111, "data\\own_BM"), chains({120}), why));
    }
    puts("outfit ok");
}

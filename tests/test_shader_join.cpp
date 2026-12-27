// Host test of src/shader_join.h: three rows of a stage's package (S0203: two lights and a light mask) by their lists: skin, swinging cloth with a ball
// and a weave, and still cloth with them. Joined from the first two, the third comes out as the package has it; and the other way round.
#include "../src/shader_join.h"
#include "../src/shader_key.h"
#include <cassert>
#include <cstdio>

static bool same(const RowLists &a, const RowLists &b) {
    return a.vertex == b.vertex && a.pixel == b.pixel && a.resources == b.resources && a.vertexCounts == b.vertexCounts && a.pixelCounts == b.pixelCounts;
}
// The words of still cloth with a ball and a weave as it is drawn into the light buffer, and the keys the packages have for it and for its variants.
static void test_words() {
    const std::vector<uint32_t> words{0x14d40000, 0x00000000, 0x79ffd000, 0x21d7b000, 0xe06ea000, 0x8ab01000, 0x45ef7000, 0x9ba69000, 0x9eb75000, 0xb2a90000, 0x94ec7000,
                                      0x22660003, 0x75a53003, 0x835c4000, 0x5dc9f000, 0x7cfee000, 0xe340b000, 0xcd06f000, 0xff5be000, 0x57c1c000, 0xae5e8000, 0x6c6c1000};
    const struct {
        ClothKind kind;
        uint32_t key;
    } variants[] = {{{0, 3}, 0x0d72dc09}, {{0, 0}, 0x29d25c18}, {{0, 2}, 0x64a000a2}, {{1, 0}, 0xc3c3f63a}, {{1, 3}, 0xc7474a4f}, {{2, 1}, 0xdb21de0e}, {{2, 3}, 0x6dae1328}};
    for (const auto &v : variants) {
        const std::vector<uint32_t> made = cloth_words(words, v.kind);
        ClothKind kind{9, 9};
        assert(shader_key(made.data(), made.size(), 0x811c9dc5) == v.key);
        assert(cloth_kind(made, kind) && kind.swing == v.kind.swing && kind.maps == v.kind.maps);
        assert(cloth_words(made, {0, 3}) == words);
    }
    const struct {
        uint32_t format, skinning, key;
    } meshes[] = {{0xa8fab000, kSkinnings[1], 0x88ef7ab3}, {0xc31f2000, kSkinnings[2], 0x1ba49cad}, {0x14d40000, kSkinnings[0], 0x0d72dc09}};
    for (const auto &m : meshes) { // the same cloth on meshes of one, two and four bones
        std::vector<uint32_t> made = skinned(words, m.skinning);
        made[0] = m.format;
        assert(shader_key(made.data(), made.size(), 0x811c9dc5) == m.key);
    }
    assert(skinned({0xe06ea000}, 1) == std::vector<uint32_t>{0xe06ea000} && skinned({1, 2}, 3) == (std::vector<uint32_t>{1, 2}));
    ClothKind kind;
    std::vector<uint32_t> other = words;
    other[7] = 0x12345000; // another pixel shader
    assert(!cloth_kind(other, kind));
    other = words;
    other[13] = 0xf242a000; // skin's color
    assert(!cloth_kind(other, kind));
    other = words;
    other.insert(other.begin() + 5, 0x52b11000); // half of a swing
    assert(!cloth_kind(other, kind));
}
int main() {
    test_words();
        const RowLists skin{{0x1404000, 0x1080000, 0x1070202, 0x2050204, 0x4010006, 0x109030a},
                {0x4410003, 0x4810002, 0x5013001, 0x5404000, 0x5c16004, 0x114010c, 0x121000e, 0x122040e, 0x10e0010, 0x1120004, 0x10f0102, 0x1110406,
        0x1190f12, 0x1170912, 0x1160112, 0x1150012, 0x1180e12, 0x11c0314, 0x11b0014, 0x1100116, 0x11d0018, 0x11e0118, 0x11f0218, 0x1200418, 0x113001a,
        0x701020c, 0x11a1012, 0x308001c, 0x30b001e},
                {0x1f1, 0x14e, 0x1ea, 0x14d, 0x156, 0x331, 0x1f5, 0x1ee, 0x154, 0x14c, 0x30e, 0x155, 0x29e, 0x20f, 0x1f8, 0x1f9, 0x208, 0x3d5, 0x347,
        0x20b, 0x34a, 0x350, 0x21b, 0x35a}, 0x10004106, 0x1851d};
        const RowLists swinging{{0x1c06001, 0x2408000, 0x2c0a002, 0x1080000, 0x10d0002, 0x10a0004, 0x10b0104, 0x1070206, 0x2050208, 0x401000a,
        0x1090312, 0x10c030e},
                {0x5c16005, 0x6016004, 0x6416003, 0x6c1a002, 0x741c001, 0x7808000, 0x801f006, 0x1170118, 0x125001a, 0x126041a, 0x111001c, 0x1150008,
        0x1120106, 0x114040a, 0x11d0f1e, 0x11a021e, 0x11b091e, 0x119011e, 0x118001e, 0x11c0e1e, 0x1200320, 0x11f0020, 0x1130122, 0x1210024, 0x1220124,
        0x1230224, 0x1240424, 0x1160026, 0x7010218, 0x11e101e, 0x308070a, 0x30b0028, 0x30e002a},
                {0x1f1, 0x230, 0x22f, 0x14e, 0x1ea, 0x14d, 0x160, 0x366, 0x156, 0x331, 0x15a, 0x367, 0x1f5, 0x1ee, 0x154, 0x14c, 0x30e, 0x155, 0x29e,
        0x20f, 0x1f8, 0x1f9, 0x208, 0x3d5, 0x348, 0x347, 0x20d, 0x34b, 0x20b, 0x34a, 0x350, 0x21b, 0x35a}, 0x2000730c, 0x1a721};
        const RowLists still{{0x1404000, 0x1080000, 0x1070202, 0x2050204, 0x4010006, 0x109030a},
                {0x4410005, 0x4810004, 0x4c10003, 0x5414002, 0x5c16001, 0x6004000, 0x6819006, 0x117010c, 0x125000e, 0x126040e, 0x1110010, 0x1150004,
        0x1120102, 0x1140406, 0x11d0f12, 0x11a0212, 0x11b0912, 0x1190112, 0x1180012, 0x11c0e12, 0x1200314, 0x11f0014, 0x1130116, 0x1210018, 0x1220118,
        0x1230218, 0x1240418, 0x116001a, 0x701020c, 0x11e1012, 0x3080706, 0x30b001c, 0x30e001e},
                {0x1f1, 0x14e, 0x1ea, 0x14d, 0x156, 0x331, 0x1f5, 0x1ee, 0x154, 0x14c, 0x30e, 0x155, 0x29e, 0x20f, 0x1f8, 0x1f9, 0x208, 0x3d5, 0x348,
        0x347, 0x20d, 0x34b, 0x20b, 0x34a, 0x350, 0x21b, 0x35a}, 0x10004106, 0x1a721};
    RowLists out;
    assert(join_lists(skin, swinging, out) && same(out, still));
    assert(join_lists(swinging, still, out) && same(out, swinging)); // the swing's own resources go back where they stood
    RowLists broken = swinging;
    broken.resources.resize(20); // an entry past the list
    assert(!join_lists(skin, broken, out));
    puts("test_shader_join: ok");
}

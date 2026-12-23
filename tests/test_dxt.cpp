// Host checks of src/dxt.h: the RE5 refit (indices and mode kept), mask edges re-encoded per texel, opacity, tints,
// the mask file format and a whole texture painted layer by layer.
#include <cassert>
#include <cstdio>
#include "../src/dxt.h"

static void texel(const uint8_t *block, bool dxt1, int t, float out[3]) {
    Palette p = palette_of(block, dxt1);
    memcpy(out, p.color[(p.bits >> (t * 2)) & 3], sizeof(float) * 3);
}
static bool reddish(const float v[3]) { return v[0] > v[1] + 40 && v[0] > v[2] + 40; }
static bool grayish(const float v[3]) { return v[0] < v[1] + 12 && v[1] < v[0] + 12 && v[2] < v[0] + 12 && v[0] < v[2] + 12; }
static const float kGray[3] = {128, 128, 128}, kDark[3] = {40, 40, 40};
static const uint8_t kRed[3] = {220, 20, 20};

// A TEX 0x9a file of w x h, one level per mip, every block flat gray (an edge block then holds two colors: exact).
static std::vector<uint8_t> gray_tex(int w, int h, int mips, uint8_t format) {
    std::vector<uint8_t> t(16 + mips * 4, 0);
    memcpy(t.data(), "TEX\0", 4);
    uint32_t v[3] = {0x2000009a, (uint32_t)mips | (uint32_t)w << 6 | (uint32_t)h << 19, 1u | (uint32_t)format << 8 | 1u << 16};
    memcpy(t.data() + 4, v, sizeof v);
    size_t stride = format == kTexDxt1 ? 8 : 16;
    for (int i = 0; i < mips; i++) {
        uint32_t at = (uint32_t)t.size();
        memcpy(t.data() + 16 + i * 4, &at, 4);
        for (size_t n = tex_level_size(format, w >> i, h >> i) / stride; n--;) {
            uint8_t blk[16];
            memset(blk, 0x5a, 16);
            finish_block(blk + (stride == 16 ? 8 : 0), format == kTexDxt1, false, kGray, kGray, 0);
            t.insert(t.end(), blk, blk + stride);
        }
    }
    return t;
}

int main() {
    // recolor from the part's mean: a pale part's mean texel takes the color itself (the fixed curve whitened it)
    {
        const uint8_t pale[3] = {181, 163, 165}, black[3] = {16, 0, 0}, shadow[3] = {90, 81, 82};
        float base = (181 * 0.3f + 163 * 0.59f + 165 * 0.11f) / 255.0f;
        uint8_t out[3], dark[3], old[3];
        recolor(pale, black, out, base), recolor(shadow, black, dark, base), recolor(pale, black, old);
        assert(out[0] >= 15 && out[0] <= 17 && out[1] <= 1 && out[2] <= 1);
        assert(dark[0] <= out[0] && old[0] > 80);
    }
    // a whole map's repaint (base < 0): measured from the texture, a flat gray map painted black stays black
    {
        std::vector<uint8_t> tex = gray_tex(8, 8, 1, kTexDxt1);
        PaintLayer l;
        l.rgb[0] = l.rgb[1] = l.rgb[2] = 10, l.base = -1;
        assert(paint_tex(tex, nullptr, {l}));
        float v[3];
        texel(tex.data() + 16 + 4, true, 0, v);
        assert(v[0] < 20 && v[1] < 20 && v[2] < 20);
    }
    // equal endpoints (a dark red block): one color everywhere, no borrow across the 565 fields (it gave cyan)
    {
        const float red[3] = {8, 0, 0};
        uint8_t b[8];
        finish_block(b, true, false, red, red, 0xe4e4e4e4u);
        for (int t = 0; t < 16; t++) {
            float v[3];
            texel(b, true, t, v);
            assert(v[0] > 4 && v[1] < 1 && v[2] < 1);
        }
    }
    // refit: a gray four-color DXT1 block turns red, its shading order and mode kept
    uint8_t block[8];
    finish_block(block, true, false, kGray, kDark, 0x1b1b1b1bu);
    uint8_t before[8];
    memcpy(before, block, 8);
    refit_block(block, true, kRed);
    assert(!palette_of(block, true).three);
    float light[3], dark[3];
    texel(block, true, 3, light), texel(block, true, 0, dark); // index 0 (gray) at texel 3, index 3 (darker) at texel 0
    assert(reddish(light) && light[0] > dark[0]);
    // opacity 0 keeps the block's colors, 0.5 lands between
    uint8_t keep[8], half[8];
    memcpy(keep, before, 8), memcpy(half, before, 8);
    refit_block(keep, true, kRed, 0);
    refit_block(half, true, kRed, 0.5f);
    float k[3], h[3], o[3];
    texel(keep, true, 3, k), texel(half, true, 3, h), texel(before, true, 3, o);
    assert(grayish(k) && h[0] > o[0] + 10 && h[0] < light[0] - 10);
    // a three-color DXT1 block keeps its transparent texels
    uint8_t three[8];
    finish_block(three, true, true, kDark, kGray, 0xffffffffu);
    refit_block(three, true, kRed);
    assert(palette_of(three, true).three && palette_of(three, true).bits == 0xffffffffu);
    // a mask edge: the left half's texels take the color, the right half's stay gray
    uint8_t edge[8];
    finish_block(edge, true, false, kGray, kGray, 0); // flat gray
    uint16_t left = 0;
    for (int t = 0; t < 16; t++)
        left |= (t % 4 < 2 ? 1 : 0) << t;
    recolor_edge(edge, true, kRed, left);
    for (int t = 0; t < 16; t++) {
        float v[3];
        texel(edge, true, t, v);
        assert(t % 4 < 2 ? reddish(v) : grayish(v));
    }
    // a tint multiplies the endpoints, clamped at white, mode kept
    uint8_t tinted[8];
    memcpy(tinted, before, 8);
    const float tint[3] = {1, 0.5f, 4};
    tint_block(tinted, true, tint);
    float t0[3];
    texel(tinted, true, 3, t0);
    assert(t0[1] < 70 && t0[2] > 250 && t0[0] > 120 && !palette_of(tinted, true).three);

    // masks: RE5's file format, sampled by UV whatever the level's size
    std::vector<uint8_t> labels = {1, 2, 1, 2}; // 2x2: left column 1, right column 2
    std::vector<uint8_t> file(12);
    uint32_t head[3] = {4, 2, 2};
    memcpy(file.data(), head, 12);
    std::vector<uint8_t> z = zlib_stored(labels.data(), labels.size());
    file.insert(file.end(), z.begin(), z.end());
    LabelMask mask;
    assert(mask_read(file.data(), file.size(), mask) && mask.width == 2 && mask.at(0, 0, 8, 8) == 1 && mask.at(7, 7, 8, 8) == 2);
    uint32_t wrong[3] = {4, 2, 3}; // 4 labels for a 2x3 map: refused (they would be read past)
    memcpy(file.data(), wrong, 12);
    assert(!mask_read(file.data(), file.size(), mask));
    memcpy(file.data(), head, 12);
    assert(mask_read(file.data(), file.size(), mask));
    uint16_t bits;
    assert(block_cover(mask, 1, 0, 0, 8, 8, bits) == 16 && block_cover(mask, 1, 1, 0, 8, 8, bits) == 0);

    // a whole DXT5 texture: label 1 (left half) red at every whole level, the right half and the alpha as they were
    std::vector<uint8_t> tex = gray_tex(8, 8, 4, kTexDxt5);
    PaintLayer layer;
    layer.mask = std::make_shared<const LabelMask>(mask), layer.label = 1;
    memcpy(layer.rgb, kRed, 3);
    assert(paint_tex(tex, nullptr, {layer}));
    TexInfo info;
    assert(tex_parse(tex.data(), tex.size(), info));
    float v[3];
    texel(tex.data() + info.offsets[0] + 8, false, 0, v), assert(reddish(v));      // block (0,0): left
    texel(tex.data() + info.offsets[0] + 16 + 8, false, 0, v), assert(grayish(v)); // block (1,0): right
    assert(tex[info.offsets[0]] == 0x5a && tex[info.offsets[0] + 7] == 0x5a);       // alpha half untouched
    // the 4x4 level is one block on the edge: its left texels red, right texels gray
    texel(tex.data() + info.offsets[1] + 8, false, 0, v), assert(reddish(v));
    texel(tex.data() + info.offsets[1] + 8, false, 3, v), assert(grayish(v));
    // the game's short last level (2x2 DXT1 holding 2 bytes at the end of the file): left alone, nothing past it
    std::vector<uint8_t> shortTex = gray_tex(8, 8, 3, kTexDxt1);
    shortTex.resize(shortTex.size() - 6);
    PaintLayer whole;
    memcpy(whole.rgb, kRed, 3);
    std::vector<uint8_t> tail(shortTex.end() - 2, shortTex.end());
    assert(paint_tex(shortTex, nullptr, {whole}) && std::vector<uint8_t>(shortTex.end() - 2, shortTex.end()) == tail);
    // a tint alone, and a file that is not a texture
    std::vector<uint8_t> plain = gray_tex(4, 4, 1, kTexDxt1);
    const float half_green[3] = {1, 0.5f, 1};
    assert(paint_tex(plain, half_green, {}));
    texel(plain.data() + 20, true, 0, v);
    assert(v[1] < v[0] - 30);
    // a tint goes over a recolor, not under it: red recolor then half red -> a darker red, not full red
    std::vector<uint8_t> both = gray_tex(4, 4, 1, kTexDxt1), redOnly = both;
    const float halfRed[3] = {0.5f, 1, 1};
    assert(paint_tex(both, halfRed, {whole}) && paint_tex(redOnly, nullptr, {whole}));
    float b0[3], r0[3];
    texel(both.data() + 20, true, 0, b0), texel(redOnly.data() + 20, true, 0, r0);
    assert(b0[0] < r0[0] - 40);
    plain[4] = 0x70;
    assert(!paint_tex(plain, half_green, {}));
    puts("test_dxt: ok");
}

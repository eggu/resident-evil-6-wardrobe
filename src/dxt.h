// DXT color blocks recolored in place (RE5 Wardrobe's parts.h and stockings.h, pure: tests/test_dxt.cpp). A part's
// color goes onto the blocks themselves: a block whose texels all belong to the part gets its two endpoints fitted
// again to its recolored palette with the indices kept (the detail stays); a block on a mask's edge is decoded,
// recolored texel by texel and encoded again. A tint multiplies a block's endpoints. Each mip level is done from its
// own blocks, and a label mask is sampled by UV, so one mask serves every size of the texture.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>
#include "arc.h"

// ---- Recoloring a texel and a block ----
// A new color for a texel: the color takes over the texel's shading, and what was a highlight stays a highlight.
// `base`: the part's own mean lightness (its Default color, 0..1), where the texel takes the color itself; darker
// texels are shaded, lighter ones lit up. 0: a fixed curve (RE5's), which whitened a pale part's every texel (Ada
// EX1's dress, Default 181,163,165: almost half white, so black came out gray).
inline void recolor(const uint8_t in[3], const uint8_t color[3], uint8_t out[3], float base = 0) {
    float light = (in[0] * 0.3f + in[1] * 0.59f + in[2] * 0.11f) / 255.0f;
    float shading = 0.55f + light * 3, highlight = (light - 0.25f) / 0.75f * 0.8f;
    shading = shading > 1 ? 1 : shading;
    if (base > 0.02f && base < 0.98f) // lighter texels scaled up (at most twice), only the top half whitened a little
        shading = light / base > 2 ? 2 : light / base, highlight = ((light - base) / (1 - base) - 0.5f) * 0.6f;
    highlight = highlight < 0 ? 0 : highlight;
    for (int i = 0; i < 3; i++) {
        float v = color[i] * shading * (1 - highlight) + 255 * highlight;
        out[i] = (uint8_t)(v > 255 ? 255 : v + 0.5f);
    }
}
inline uint16_t to565(const float c[3]) {
    auto q = [](float v, int max) {
        int n = (int)(v / 255.0f * max + 0.5f);
        return n < 0 ? 0 : n > max ? max : n;
    };
    return (uint16_t)((q(c[0], 31) << 11) | (q(c[1], 63) << 5) | q(c[2], 31));
}
inline void from565(uint16_t v, float c[3]) {
    c[0] = ((v >> 11) & 31) * 255.0f / 31, c[1] = ((v >> 5) & 63) * 255.0f / 63, c[2] = (v & 31) * 255.0f / 31;
}
// A texel's color is the palette entry its 2-bit index names. A DXT1 block with c0 <= c1 has three colors and a
// transparent fourth; the color half of a DXT5 block (at +8 of its 16 bytes) always has four.
struct Palette {
    float color[4][3];
    bool three = false;
    uint32_t bits = 0;
};
inline Palette palette_of(const uint8_t block[8], bool dxt1) {
    Palette p;
    uint16_t c0 = (uint16_t)(block[0] | (block[1] << 8)), c1 = (uint16_t)(block[2] | (block[3] << 8));
    memcpy(&p.bits, block + 4, 4);
    p.three = dxt1 && c0 <= c1;
    from565(c0, p.color[0]), from565(c1, p.color[1]);
    for (int i = 0; i < 3; i++) {
        if (p.three)
            p.color[2][i] = (p.color[0][i] + p.color[1][i]) / 2, p.color[3][i] = 0;
        else
            p.color[2][i] = (2 * p.color[0][i] + p.color[1][i]) / 3, p.color[3][i] = (p.color[0][i] + 2 * p.color[1][i]) / 3;
    }
    return p;
}
// Writes new endpoints a and b over a block, keeping its color mode: a four-color DXT1 block needs c0 > c1 (swapped
// endpoints swap all indices), a three-color one c0 <= c1 (indices 0 and 1 trade places, 2 and the transparent 3
// stay); DXT5 has no such rule.
inline void finish_block(uint8_t block[8], bool dxt1, bool three, const float a[3], const float b[3], uint32_t bits) {
    uint16_t q0 = to565(a), q1 = to565(b), swap;
    if (dxt1 && !three) {
        if (q0 < q1)
            swap = q0, q0 = q1, q1 = swap, bits ^= 0x55555555u;
        if (q0 == q1) // one color: the three-color mode at equal endpoints, index 3 (transparent there) to 2 (the same
            bits &= ~(bits & bits >> 1 & 0x55555555u); // color). q1-- borrowed across fields: 0x0800 (dark red) -> 0x07ff (cyan)
    } else if (dxt1 && q0 > q1)
        swap = q0, q0 = q1, q1 = swap, bits ^= ~(bits >> 1) & 0x55555555u;
    block[0] = (uint8_t)q0, block[1] = (uint8_t)(q0 >> 8), block[2] = (uint8_t)q1, block[3] = (uint8_t)(q1 >> 8);
    memcpy(block + 4, &bits, 4);
}
// recolor() mixed with the texel as loaded by `opacity` (0: as loaded, 1: recolored).
inline void recolor_mix(const uint8_t in[3], const uint8_t to[3], float opacity, uint8_t out[3], float base = 0) {
    recolor(in, to, out, base);
    for (int i = 0; i < 3; i++)
        out[i] = (uint8_t)(in[i] + (out[i] - in[i]) * opacity + 0.5f);
}
// Recolors a whole block: its endpoints are fitted (least squares, each channel) so that the palette the indices name
// comes nearest to the recolored palette, weighted by how many texels use each entry. A little pull towards the
// mapped endpoints settles a block whose texels all share one index.
inline void refit_block(uint8_t block[8], bool dxt1, const uint8_t to[3], float opacity = 1, float base = 0) {
    static const float kWeightFour[4] = {1, 0, 2 / 3.0f, 1 / 3.0f}, kWeightThree[4] = {1, 0, 0.5f, 0};
    Palette p = palette_of(block, dxt1);
    int colors = p.three ? 3 : 4, count[4] = {0, 0, 0, 0};
    const float *w = p.three ? kWeightThree : kWeightFour;
    float target[4][3];
    for (int k = 0; k < colors; k++) {
        uint8_t in[3] = {(uint8_t)(p.color[k][0] + 0.5f), (uint8_t)(p.color[k][1] + 0.5f), (uint8_t)(p.color[k][2] + 0.5f)}, out[3];
        recolor_mix(in, to, opacity, out, base);
        for (int i = 0; i < 3; i++)
            target[k][i] = out[i];
    }
    for (int t = 0; t < 16; t++)
        count[(p.bits >> (t * 2)) & 3]++;
    const float pull = 0.05f;
    float a[3], b[3];
    for (int i = 0; i < 3; i++) {
        float A = pull, B = 0, C = pull, ra = pull * target[0][i], rb = pull * target[1][i];
        for (int k = 0; k < colors; k++) {
            float n = (float)count[k];
            A += n * w[k] * w[k], B += n * w[k] * (1 - w[k]), C += n * (1 - w[k]) * (1 - w[k]);
            ra += n * w[k] * target[k][i], rb += n * (1 - w[k]) * target[k][i];
        }
        float det = A * C - B * B;
        a[i] = (ra * C - rb * B) / det, b[i] = (A * rb - B * ra) / det;
        a[i] = a[i] < 0 ? 0 : a[i] > 255 ? 255 : a[i], b[i] = b[i] < 0 ? 0 : b[i] > 255 ? 255 : b[i];
    }
    finish_block(block, dxt1, p.three, a, b, p.bits);
}
// ---- Encoding a block from its texels (RE5 stockings.h dxt1_block) ----
// The endpoints are two colors of the block itself, far apart (the one farthest from the mean and the one farthest
// from that): at an edge between two unrelated colors both stay exact.
inline void dxt1_block(const uint8_t *rgb, uint8_t out[8]) {
    float mean[3] = {0, 0, 0};
    for (int p = 0; p < 16; p++)
        for (int i = 0; i < 3; i++)
            mean[i] += rgb[p * 3 + i] / 16.0f;
    auto farthest = [&](const float from[3]) {
        int best = 0;
        float bestDistance = -1;
        for (int p = 0; p < 16; p++) {
            float d = 0;
            for (int i = 0; i < 3; i++)
                d += (rgb[p * 3 + i] - from[i]) * (rgb[p * 3 + i] - from[i]);
            if (d > bestDistance)
                bestDistance = d, best = p;
        }
        return best;
    };
    int first = farthest(mean);
    float high[3] = {(float)rgb[first * 3], (float)rgb[first * 3 + 1], (float)rgb[first * 3 + 2]};
    int second = farthest(high);
    float low[3] = {(float)rgb[second * 3], (float)rgb[second * 3 + 1], (float)rgb[second * 3 + 2]};
    uint16_t c0 = to565(high), c1 = to565(low);
    if (c0 < c1) {
        uint16_t t = c0;
        c0 = c1, c1 = t;
    }
    uint32_t bits = 0;
    if (c0 != c1) { // c0 > c1: four colors
        float pal[4][3];
        from565(c0, pal[0]), from565(c1, pal[1]);
        for (int i = 0; i < 3; i++)
            pal[2][i] = (2 * pal[0][i] + pal[1][i]) / 3, pal[3][i] = (pal[0][i] + 2 * pal[1][i]) / 3;
        for (int p = 0; p < 16; p++) {
            int best = 0;
            float bestError = 1e9f;
            for (int k = 0; k < 4; k++) {
                float e = 0;
                for (int i = 0; i < 3; i++)
                    e += (rgb[p * 3 + i] - pal[k][i]) * (rgb[p * 3 + i] - pal[k][i]);
                if (e < bestError)
                    bestError = e, best = k;
            }
            bits |= (uint32_t)best << (p * 2);
        }
    } // equal endpoints: index 0 everywhere is that color
    float ends[2][3];
    from565(c0, ends[0]), from565(c1, ends[1]);
    static const uint8_t kOwn[4] = {3, 0, 2, 1}; // an index's share of c0, in thirds
    auto error_of = [&](const float e[2][3], uint32_t indices) {
        float sum = 0;
        for (int p = 0; p < 16; p++)
            for (int i = 0; i < 3; i++) {
                float w = kOwn[indices >> p * 2 & 3] / 3.0f, d = e[0][i] * w + e[1][i] * (1 - w) - rgb[p * 3 + i];
                sum += d * d;
            }
        return sum;
    };
    // A dark even block lies between two of the format's steps (8 of 255): rounded to one of them, a slow change of
    // shade showed as stains. So the ends are tried on both sides of the best ones, for these indices and for the
    // mix of the two alone, whose thirds are finer steps.
    float best = error_of(ends, bits);
    for (uint32_t indices : {bits, 0xaaaaaaaau}) {
        float tried[2][3];
        for (int i = 0; i < 3; i++) {
            float A = 0, B = 0, C = 0, ra = 0, rb = 0;
            for (int p = 0; p < 16; p++) {
                float w = kOwn[indices >> p * 2 & 3] / 3.0f, v = rgb[p * 3 + i];
                A += w * w, B += w * (1 - w), C += (1 - w) * (1 - w), ra += w * v, rb += (1 - w) * v;
            }
            float det = A * C - B * B, at[2] = {(ra + rb) / 16, (ra + rb) / 16}; // one index everywhere: the mean at both
            if (det > 1e-3f)
                at[0] = (ra * C - rb * B) / det, at[1] = (A * rb - B * ra) / det;
            const float steps = i == 1 ? 63 : 31;
            float least = 1e30f;
            for (int k = 0; k < 4; k++) {
                float a = std::clamp(std::floor(at[0] * steps / 255) + (k & 1), 0.0f, steps) * 255 / steps;
                float b = std::clamp(std::floor(at[1] * steps / 255) + (k >> 1), 0.0f, steps) * 255 / steps;
                float e = A * a * a + 2 * B * a * b + C * b * b - 2 * (ra * a + rb * b);
                if (e < least)
                    least = e, tried[0][i] = a, tried[1][i] = b;
            }
        }
        float e = error_of(tried, indices);
        if (e < best)
            best = e, bits = indices, memcpy(ends, tried, sizeof ends);
    }
    finish_block(out, true, false, ends[0], ends[1], bits);
}

// ---- Label masks ----
// A map of labels at its own size; a texel of a level of any size takes the label at the same place (nearest).
struct LabelMask {
    std::vector<uint8_t> labels;
    int width = 0, height = 0;
    int at(int x, int y, int w, int h) const {
        int mx = (int)((x + 0.5f) / w * width), my = (int)((y + 0.5f) / h * height);
        mx = mx < 0 ? 0 : mx >= width ? width - 1 : mx, my = my < 0 ? 0 : my >= height ? height - 1 : my;
        return labels[(size_t)my * width + mx];
    }
};
// A mask file (RE5's format): u32 size, width, height, then the labels deflated (zlib). False when it does not read.
inline bool mask_read(const uint8_t *data, size_t size, LabelMask &out) {
    uint32_t head[3];
    if (size < 12)
        return false;
    memcpy(head, data, 12);
    if (!head[1] || !head[2] || head[0] != (uint64_t)head[1] * head[2] || head[0] > (64u << 20))
        return false;
    out.width = (int)head[1], out.height = (int)head[2];
    return zlib_inflate(data + 12, size - 12, head[0], out.labels);
}
// A mask's content in a word, for cache names (FNV-1a over size and labels).
inline uint32_t mask_hash(const LabelMask &m) {
    uint32_t h = 2166136261u ^ (uint32_t)(m.width * 31 + m.height);
    for (uint8_t v : m.labels)
        h = (h ^ v) * 16777619u;
    return h;
}
// Which texels of block (bx, by) of a w x h level carry `label`: a bit per texel (row-major), and how many.
inline int block_cover(const LabelMask &m, int label, int bx, int by, int w, int h, uint16_t &bits) {
    bits = 0;
    int n = 0;
    for (int p = 0; p < 16; p++) {
        int x = bx * 4 + p % 4, y = by * 4 + p / 4;
        x = x < w ? x : w - 1, y = y < h ? y : h - 1;
        if (m.at(x, y, w, h) == label)
            bits |= (uint16_t)(1 << p), n++;
    }
    return n;
}
// A block on the edge of a part: the texels inside it take the color and the block is encoded again from its texels.
// A three-color DXT1 block may hold transparent texels the encoder cannot keep: that one is refitted whole at the
// share of its texels inside.
inline void recolor_edge(uint8_t block[8], bool dxt1, const uint8_t to[3], uint16_t inside, float opacity = 1, float base = 0) {
    Palette p = palette_of(block, dxt1);
    if (p.three && (p.bits & p.bits >> 1 & 0x55555555u)) { // a texel transparent
        int n = 0;
        for (int t = 0; t < 16; t++)
            n += (inside >> t) & 1;
        return refit_block(block, dxt1, to, opacity * n / 16.0f, base);
    }
    uint8_t rgb[48];
    for (int t = 0; t < 16; t++) {
        const float *c = p.color[(p.bits >> (t * 2)) & 3];
        uint8_t in[3] = {(uint8_t)(c[0] + 0.5f), (uint8_t)(c[1] + 0.5f), (uint8_t)(c[2] + 0.5f)};
        if (inside & (1 << t))
            recolor_mix(in, to, opacity, rgb + t * 3, base);
        else
            memcpy(rgb + t * 3, in, 3);
    }
    dxt1_block(rgb, block);
}

// ---- A texture's paint ----
struct PaintLayer {
    std::shared_ptr<const LabelMask> mask; // null: the whole texture
    int label = 1;
    uint8_t rgb[3] = {128, 128, 128};
    float opacity = 1;
    float base = 0; // the part's mean lightness (recolor()); < 0: the texture's own, measured
};
// Recolors one level for a layer: every block without a mask, else those whose texels carry the label.
inline void recolor_level(uint8_t *blocks, size_t bytes, int width, int height, bool dxt1, const PaintLayer &l) {
    int w = width > 0 ? width : 1, h = height > 0 ? height : 1, bw = (w + 3) / 4, bh = (h + 3) / 4;
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    for (int by = 0; by < bh; by++)
        for (int bx = 0; bx < bw; bx++) {
            size_t o = ((size_t)by * bw + bx) * stride;
            if (o + stride > bytes) // a short level (the game's 2x2 and 1x1): what it holds
                return;
            uint16_t bits;
            int n = l.mask ? block_cover(*l.mask, l.label, bx, by, w, h, bits) : 16;
            if (n == 16)
                refit_block(blocks + o + at, dxt1, l.rgb, l.opacity, l.base);
            else if (n)
                recolor_edge(blocks + o + at, dxt1, l.rgb, bits, l.opacity, l.base);
        }
}
// A tint: the block's endpoints times rgb (0..4 each, clamped at white), its mode and indices kept.
inline void tint_block(uint8_t block[8], bool dxt1, const float rgb[3]) {
    Palette p = palette_of(block, dxt1);
    float a[3], b[3];
    for (int i = 0; i < 3; i++) {
        a[i] = p.color[0][i] * rgb[i], b[i] = p.color[1][i] * rgb[i]; // to565 clamps at white
    }
    finish_block(block, dxt1, p.three, a, b, p.bits);
}
// Paints a TEX file in place: each layer in order, then its tint (null: none), every level. False when it is not a
// DXT1/DXT5 texture this code reads.
// The mean lightness (0..1) of a level's texels, as their indices name them (a transparent texel left out).
inline float mean_light(const uint8_t *blocks, size_t bytes, bool dxt1) {
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    double sum = 0, n = 0;
    for (size_t o = 0; o + stride <= bytes; o += stride) {
        Palette p = palette_of(blocks + o + at, dxt1);
        for (int t = 0; t < 16; t++) {
            int k = (p.bits >> (t * 2)) & 3;
            if (!(p.three && k == 3))
                sum += p.color[k][0] * 0.3f + p.color[k][1] * 0.59f + p.color[k][2] * 0.11f, n++;
        }
    }
    return n ? (float)(sum / n / 255) : 0;
}
inline bool paint_tex(std::vector<uint8_t> &file, const float *tint, const std::vector<PaintLayer> &given) {
    TexInfo t;
    if (!tex_parse(file.data(), file.size(), t))
        return false;
    bool dxt1 = tex_dxt1(t.format);
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    std::vector<PaintLayer> layers = given;
    for (PaintLayer &l : layers) // base < 0: the texture's own mean (a whole map's repaint has no part color)
        if (l.base < 0)
            l.base = t.mips > 0 ? mean_light(file.data() + t.offsets[0], t.sizes[0], dxt1) : 0;
    for (int level = 0; level < t.mips; level++) {
        uint8_t *blocks = file.data() + t.offsets[level];
        for (const PaintLayer &l : layers)
            recolor_level(blocks, t.sizes[level], t.width >> level, t.height >> level, dxt1, l);
        if (tint) // over what the texture shows, recolors included (RE5's tint scales the texels as drawn)
            for (size_t o = 0; o + stride <= t.sizes[level]; o += stride)
                tint_block(blocks + o + at, dxt1, tint);
    }
    return true;
}

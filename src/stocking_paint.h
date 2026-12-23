// A leg texture's maps painted with a stocking (stockings.h): the color map composed on level 0 and halved for the
// smaller levels, the specular map the same way with the stocking's gloss, the normal map tilted by its relief; only
// blocks over the legs are encoded again. Pure: tests/test_stockings.cpp.
#pragma once
#include <functional>
#include "rows.h"
#include "stockings.h"

// ---- A texture ----
// Level 0 decoded (RGB) with the stocking laid over its leg texels; the smaller levels are made from it, halving, and
// only their blocks over the legs are encoded again (the rest of the texture stays as the game made it).
inline void decode_level(const uint8_t *blocks, size_t bytes, int w, int h, bool dxt1, std::vector<uint8_t> &rgb) {
    rgb.assign((size_t)w * h * 3, 0);
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    each_row(bh, [&](int by) {
        for (int bx = 0; bx < bw; bx++) {
            size_t o = ((size_t)by * bw + bx) * stride;
            if (o + stride > bytes)
                return;
            Palette p = palette_of(blocks + o + at, dxt1);
            for (int t = 0; t < 16; t++) {
                int x = bx * 4 + t % 4, y = by * 4 + t / 4;
                if (x < w && y < h)
                    for (int i = 0; i < 3; i++)
                        rgb[((size_t)y * w + x) * 3 + i] = (uint8_t)(p.color[(p.bits >> (t * 2)) & 3][i] + 0.5f);
            }
        }
    });
}
inline std::vector<uint8_t> halve(const std::vector<uint8_t> &rgb, int w, int h) {
    int hw = w > 1 ? w / 2 : 1, hh = h > 1 ? h / 2 : 1;
    std::vector<uint8_t> out((size_t)hw * hh * 3);
    each_row(hh, [&](int y) {
        for (int x = 0; x < hw; x++)
            for (int i = 0; i < 3; i++) {
                int x0 = std::min(x * 2, w - 1), x1 = std::min(x * 2 + 1, w - 1), y0 = std::min(y * 2, h - 1), y1 = std::min(y * 2 + 1, h - 1);
                int s = rgb[((size_t)y0 * w + x0) * 3 + i] + rgb[((size_t)y0 * w + x1) * 3 + i] + rgb[((size_t)y1 * w + x0) * 3 + i] +
                        rgb[((size_t)y1 * w + x1) * 3 + i];
                out[((size_t)y * hw + x) * 3 + i] = (uint8_t)((s + 2) / 4);
            }
    });
    return out;
}
// A texel's place from the crotch (the crotch map, same layout as the coordinate map: 32768 + 64 * units); false off it.
inline bool crotch_place(const LegCoords *c, size_t i, float out[3]) {
    if (!c || c->raw.empty() || !c->on(i))
        return false;
    for (int k = 0; k < 3; k++)
        out[k] = (c->at(k, i) - 32768) / 64.0f;
    return true;
}
// The coordinate map's texel under texel (x, y) of a w x h level (nearest).
inline size_t coord_index(const LegCoords &c, int x, int y, int w, int h) {
    int cx = (int)((x + 0.5f) / w * c.width), cy = (int)((y + 0.5f) / h * c.height);
    cx = cx < 0 ? 0 : cx >= c.width ? c.width - 1 : cx, cy = cy < 0 ? 0 : cy >= c.height ? c.height - 1 : cy;
    return (size_t)cy * c.width + cx;
}
// ---- Normal maps (RE5 stockings.h): DXT5 blocks with x in the alpha block and y in the color block's green ----
inline void nm_decode_block(const uint8_t b[16], uint8_t x[16], uint8_t y[16]) {
    int a[8] = {b[0], b[1]};
    for (int i = 2; i < 8; i++)
        a[i] = a[0] > a[1] ? ((8 - i) * a[0] + (i - 1) * a[1]) / 7 : i < 6 ? ((6 - i) * a[0] + (i - 1) * a[1]) / 5 : i == 6 ? 0 : 255;
    uint64_t bits = 0;
    memcpy(&bits, b + 2, 6);
    for (int p = 0; p < 16; p++)
        x[p] = (uint8_t)a[(bits >> (p * 3)) & 7];
    auto green = [](int c) { int g = (c >> 5) & 63; return (g << 2) | (g >> 4); };
    int g[4] = {green(b[8] | (b[9] << 8)), green(b[10] | (b[11] << 8))};
    g[2] = (2 * g[0] + g[1]) / 3, g[3] = (g[0] + 2 * g[1]) / 3;
    for (int p = 0; p < 16; p++)
        y[p] = (uint8_t)g[(b[12 + p / 4] >> (p % 4 * 2)) & 3];
}
inline void nm_encode_block(const uint8_t x[16], const uint8_t y[16], uint8_t out[16]) {
    int hi = 0, lo = 255;
    for (int p = 0; p < 16; p++)
        hi = x[p] > hi ? x[p] : hi, lo = x[p] < lo ? x[p] : lo;
    out[0] = (uint8_t)hi, out[1] = (uint8_t)lo;
    uint64_t bits = 0;
    if (hi > lo) // eight steps from hi to lo: index 0 is hi, 1 is lo, 2..7 between them
        for (int p = 0; p < 16; p++) {
            int step = ((hi - x[p]) * 7 + (hi - lo) / 2) / (hi - lo);
            bits |= (uint64_t)(step == 0 ? 0 : step == 7 ? 1 : step + 1) << (p * 3);
        }
    memcpy(out + 2, &bits, 6);
    hi = 0, lo = 255;
    for (int p = 0; p < 16; p++)
        hi = y[p] > hi ? y[p] : hi, lo = y[p] < lo ? y[p] : lo;
    int g0 = (hi * 63 + 127) / 255, g1 = (lo * 63 + 127) / 255, c0 = 0xf81f | (g0 << 5), c1 = 0xf81f | (g1 << 5);
    out[8] = (uint8_t)c0, out[9] = (uint8_t)(c0 >> 8), out[10] = (uint8_t)c1, out[11] = (uint8_t)(c1 >> 8);
    int e0 = (g0 << 2) | (g0 >> 4), e1 = (g1 << 2) | (g1 >> 4);
    const int pal[4] = {e0, e1, (2 * e0 + e1) / 3, (e0 + 2 * e1) / 3};
    memset(out + 12, 0, 4);
    for (int p = 0; p < 16 && g0 != g1; p++) {
        int best = 0;
        for (int k = 1; k < 4; k++)
            if (std::abs(y[p] - pal[k]) < std::abs(y[p] - pal[best]))
                best = k;
        out[12 + p / 4] |= (uint8_t)(best << (p % 4 * 2));
    }
}
// The skin's normals tilted by the slope of the stocking's relief (RE5 relief_normals): level 0 from the mean relief of
// the coordinate texels under each texel, the smaller levels halved from it; only blocks over the legs are encoded.
// The stocking at a texel of a coordinate map (its index): its share (0 off it), color (0..255), and when asked its
// specular level and relief height (stockings.h stocking_texel, or a body's: stocking_body.h).
using TexelEval = std::function<float(size_t i, float color[3], float *specular, float *relief)>;
inline bool stocking_normals(std::vector<uint8_t> &file, const TexInfo &t, const LegCoords &c, const TexelEval &eval, float unit, float normalY) {
    int w = t.width, h = t.height, sub = c.width % w == 0 && c.height % h == 0 && c.width / w == c.height / h ? c.width / w : 1;
    float texel = (unit > 0 ? unit : 0.04f) * sub; // model units a texel of this map
    std::vector<float> height((size_t)w * h, 0);
    std::vector<uint8_t> on((size_t)w * h, 0), xy((size_t)w * h * 2);
    each_row(h, [&](int y) {
        for (int x = 0; x < w; x++) {
            float sum = 0, color[3];
            for (int sy = 0; sy < sub; sy++)
                for (int sx = 0; sx < sub; sx++) {
                    size_t i = sub > 1 ? (size_t)(y * sub + sy) * c.width + x * sub + sx : coord_index(c, x, y, w, h);
                    float r = 0;
                    if (c.on(i) && eval(i, color, nullptr, &r) > 0)
                        sum += r, on[(size_t)y * w + x] = 1;
                }
            height[(size_t)y * w + x] = sum / (sub * sub) / texel;
        }
    });
    auto at = [&](int x, int y) { return height[(size_t)std::clamp(y, 0, h - 1) * w + std::clamp(x, 0, w - 1)]; };
    int bw = (w + 3) / 4, bh = (h + 3) / 4;
    each_row(bh, [&](int by) {
        for (int bx = 0; bx < bw; bx++) {
            uint8_t sx[16], sy[16];
            nm_decode_block(file.data() + t.offsets[0] + ((size_t)by * bw + bx) * 16, sx, sy);
            for (int k = 0; k < 16; k++) {
                int x = bx * 4 + k % 4, y = by * 4 + k / 4;
                if (x >= w || y >= h)
                    continue;
                float nx = sx[k] / 255.0f * 2 - 1, ny = sy[k] / 255.0f * 2 - 1, nz = std::sqrt(std::clamp(1 - nx * nx - ny * ny, 0.01f, 1.0f));
                if (on[(size_t)y * w + x]) {
                    float gx = (at(x + 1, y) - at(x - 1, y)) * 0.5f, gy = (at(x, y + 1) - at(x, y - 1)) * 0.5f;
                    nx -= gx * nz, ny += normalY * gy * nz;
                    float n = std::sqrt(nx * nx + ny * ny + nz * nz);
                    nx /= n, ny /= n;
                }
                xy[((size_t)y * w + x) * 2] = (uint8_t)std::clamp(nx * 127.5f + 128, 0.0f, 255.0f);
                xy[((size_t)y * w + x) * 2 + 1] = (uint8_t)std::clamp(ny * 127.5f + 128, 0.0f, 255.0f);
            }
        }
    });
    for (int level = 0, lw = w, lh = h; level < t.mips; level++) {
        if (level) { // the 2x2 means
            int pw = lw, ph = lh;
            lw = lw > 1 ? lw / 2 : 1, lh = lh > 1 ? lh / 2 : 1;
            std::vector<uint8_t> half((size_t)lw * lh * 2);
            each_row(lh, [&](int y) {
                for (int x = 0; x < lw; x++)
                    for (int i = 0; i < 2; i++) {
                        int x0 = std::min(x * 2, pw - 1), x1 = std::min(x * 2 + 1, pw - 1), y0 = std::min(y * 2, ph - 1), y1 = std::min(y * 2 + 1, ph - 1);
                        half[((size_t)y * lw + x) * 2 + i] = (uint8_t)((xy[((size_t)y0 * pw + x0) * 2 + i] + xy[((size_t)y0 * pw + x1) * 2 + i] +
                                                                        xy[((size_t)y1 * pw + x0) * 2 + i] + xy[((size_t)y1 * pw + x1) * 2 + i] + 2) / 4);
                    }
            });
            xy.swap(half);
        }
        int lbw = (lw + 3) / 4, lbh = (lh + 3) / 4;
        each_row(lbh, [&](int by) {
            for (int bx = 0; bx < lbw; bx++) {
                size_t o = ((size_t)by * lbw + bx) * 16;
                if (o + 16 > t.sizes[level])
                    break;
                bool leg = false;
                uint8_t x16[16], y16[16];
                for (int k = 0; k < 16; k++) {
                    int x = std::min(bx * 4 + k % 4, lw - 1), y = std::min(by * 4 + k / 4, lh - 1);
                    leg = leg || c.on(coord_index(c, x, y, lw, lh));
                    x16[k] = xy[((size_t)y * lw + x) * 2], y16[k] = xy[((size_t)y * lw + x) * 2 + 1];
                }
                if (leg)
                    nm_encode_block(x16, y16, file.data() + t.offsets[level] + o);
            }
        });
    }
    return true;
}
// The thickness of trims (RE5 make_cut): bands, straps, clasps, hems and elastics stand out over the skin and the stocking,
// rounded over [Cuts] Round at their edges, with a darker rim and a shadow (Cast) on what lies beside them. Sheer ones
// stand out as much as dense ones.
struct TrimRise {
    std::vector<uint8_t> cover, mean; // where a trim is, and its mean round each texel; empty: no trims
    float thickness = 0, cast = 0;
    // `at(i)`: how much of coordinate texel i a trim covers. The mean is of the map's own texels only, so a trim running
    // on across an island's edge has no edge there.
    template <class At> void make(const LegCoords &c, const StockingJob &j, float unit, At at) {
        thickness = j.thickness, cast = j.cast;
        const int w = c.width, h = c.height, n = std::max(1, (int)std::lround(j.roundness / (unit > 0 ? unit : 0.04f)));
        cover.assign((size_t)w * h, 0), mean.assign((size_t)w * h, 0);
        std::vector<uint8_t> rows((size_t)h, 0); // a byte each: written from several threads
        each_row(h, [&](int y) {
            for (int x = 0; x < w; x++) {
                const size_t i = (size_t)y * w + x;
                if (c.on(i) && (cover[i] = (uint8_t)(std::clamp(at(i), 0.0f, 1.0f) * 255 + 0.5f)))
                    rows[(size_t)y] = 1;
            }
        });
        each_row(h, [&](int y) {
            const int y0 = std::max(y - n, 0), y1 = std::min(y + n, h - 1);
            if (std::none_of(rows.begin() + y0, rows.begin() + y1 + 1, [](uint8_t v) { return v; }))
                return;
            std::vector<uint32_t> sum((size_t)w * 2, 0); // per column: the cover's and the map's texels
            for (int k = y0; k <= y1; k++)
                for (int x = 0; x < w; x++) {
                    const size_t i = (size_t)k * w + x;
                    if (c.on(i))
                        sum[(size_t)x * 2] += cover[i], sum[(size_t)x * 2 + 1]++;
                }
            uint32_t covered = 0, count = 0;
            for (int x = -n; x < w; x++) {
                if (x + n < w)
                    covered += sum[(size_t)(x + n) * 2], count += sum[(size_t)(x + n) * 2 + 1];
                if (x > n)
                    covered -= sum[(size_t)(x - n - 1) * 2], count -= sum[(size_t)(x - n - 1) * 2 + 1];
                if (x >= 0 && count)
                    mean[(size_t)y * w + x] = (uint8_t)((covered + count / 2) / count);
            }
        });
    }
    // Texel i's share `a`, color and gloss with the rim and the shadow, its relief with the thickness.
    float over(size_t i, float a, float color[3], float *specular, float *relief) const {
        if (mean.empty() || !mean[i])
            return a;
        const float b = mean[i] / 255.0f, up = b * b * (3 - 2 * b), beside = std::min(1.0f, 2 * b), on = cover[i] / 255.0f;
        const float light = 1 - cast * beside * beside * (1 - on), rim = 1 - 0.3f * on * (1 - up);
        const float share = 1 - (1 - a) * light; // the shadow on the skin under a sheer stocking, or beside its end: black over it
        const float k = share > 0 ? a * light / share : 0;
        for (int c = 0; c < 3; c++) {
            color[c] *= k * rim;
            if (specular)
                specular[c] *= k * rim;
        }
        if (relief)
            *relief += thickness * up;
        return share;
    }
};
// Which of a leg texture's maps a paint is for.
enum class StockingMap { Color, Specular, Normal };
// Whether `path` is one of leg texture k's maps (its color, specular or normal map), and which. The debug stripes
// paint the color map only.
inline bool stocking_map_of(const StockingData &d, size_t k, const std::string &path, bool debug, StockingMap &out) {
    auto same = [&](const std::string &p) { return !p.empty() && lower(p) == lower(path); };
    if (same(d.textures[k].path))
        return out = StockingMap::Color, true;
    if (!debug && same(d.speculars[k]))
        return out = StockingMap::Specular, true;
    if (!debug && same(d.normals[k]))
        return out = StockingMap::Normal, true;
    return false;
}
// Lays the stocking over a TEX file's every level (its specular color on a specular map); false when it is not a
// DXT1/DXT5 texture. A texel of a texture smaller than the coordinate map (the specular map) is the mean of the map's
// texels under it, so a fine pattern does not alias.
// `crotch` (may be null) is the costume's crotch map.
inline bool stocking_paint(std::vector<uint8_t> &file, const LegCoords &c, StockingMap map, const TexelEval &eval, float unit, float normalY) {
    TexInfo t;
    if (!tex_parse(file.data(), file.size(), t) || c.width <= 0)
        return false;
    if (map == StockingMap::Normal)
        return t.format == kTexNormal && stocking_normals(file, t, c, eval, unit, normalY);
    bool specular = map == StockingMap::Specular;
    bool dxt1 = tex_dxt1(t.format);
    size_t stride = dxt1 ? 8 : 16, at = dxt1 ? 0 : 8;
    int w = t.width > 0 ? t.width : 1, h = t.height > 0 ? t.height : 1;
    std::vector<uint8_t> rgb;
    decode_level(file.data() + t.offsets[0], t.sizes[0], w, h, dxt1, rgb);
    int sub = c.width % w == 0 && c.height % h == 0 && c.width / w == c.height / h ? c.width / w : 1;
    each_row(h, [&](int y) {
        for (int x = 0; x < w; x++) {
            float share = 0, sum[3] = {0, 0, 0};
            for (int sy = 0; sy < sub; sy++)
                for (int sx = 0; sx < sub; sx++) {
                    size_t i = sub > 1 ? (size_t)(y * sub + sy) * c.width + x * sub + sx : coord_index(c, x, y, w, h);
                    if (!c.on(i))
                        continue;
                    float color[3], spec[3], a = eval(i, color, specular ? spec : nullptr, nullptr);
                    share += a;
                    for (int k = 0; k < 3; k++)
                        sum[k] += (specular ? spec[k] : color[k]) * a;
                }
            if (share <= 0)
                continue;
            float n = (float)(sub * sub);
            uint8_t *p = &rgb[((size_t)y * w + x) * 3];
            for (int k = 0; k < 3; k++) {
                float v = p[k] * (1 - share / n) + sum[k] / n;
                p[k] = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
            }
        }
    });
    for (int level = 0; level < t.mips; level++) {
        int lw = w >> level, lh = h >> level;
        lw = lw > 0 ? lw : 1, lh = lh > 0 ? lh : 1;
        if (level)
            rgb = halve(rgb, (w >> (level - 1)) > 0 ? w >> (level - 1) : 1, (h >> (level - 1)) > 0 ? h >> (level - 1) : 1);
        uint8_t *blocks = file.data() + t.offsets[level];
        int bw = (lw + 3) / 4, bh = (lh + 3) / 4;
        each_row(bh, [&](int by) {
            for (int bx = 0; bx < bw; bx++) {
                size_t o = ((size_t)by * bw + bx) * stride;
                if (o + stride > t.sizes[level])
                    break;
                bool leg = false;
                uint8_t texels[48];
                for (int k = 0; k < 16; k++) {
                    int x = std::min(bx * 4 + k % 4, lw - 1), y = std::min(by * 4 + k / 4, lh - 1);
                    leg = leg || c.on(coord_index(c, x, y, lw, lh));
                    memcpy(texels + k * 3, &rgb[((size_t)y * lw + x) * 3], 3);
                }
                if (leg)
                    dxt1_block(texels, blocks + o + at);
            }
        });
    }
    return true;
}
// A leg texture's map with the legs' stocking; `crotch` (may be null) is the costume's crotch map. `painted` (may be
// null): set per coordinate texel the stocking covers, for a body map on the same texture (stocking_body_tex).
inline bool stocking_tex(std::vector<uint8_t> &file, const LegCoords &c, const StockingJob &j, StockingMap map = StockingMap::Color,
                         const LegCoords *crotch = nullptr, std::vector<uint8_t> *painted = nullptr) {
    if (painted)
        painted->assign((size_t)c.width * c.height, 0);
    TrimRise rise;
    if (!j.look.debug && (j.cut || j.look.length == StockingLength::Thigh || j.foot > 0))
        rise.make(c, j, j.texel, [&](size_t i) {
            float place[3], color[3], there;
            bool placed = crotch_place(crotch, i, place);
            return stocking_texel(j, c.turn_at(i), c.length_at(i), c.radius_at(i), color, nullptr, nullptr, placed ? place : nullptr, -1, kRestR, &there);
        });
    TexelEval eval = [&](size_t i, float color[3], float *specular, float *relief) {
        float place[3];
        bool placed = crotch_place(crotch, i, place);
        float a = stocking_texel(j, c.turn_at(i), c.length_at(i), c.radius_at(i), color, specular, relief, placed ? place : nullptr);
        if (painted && a > 0 && i < painted->size())
            (*painted)[i] = 1; // a byte each: rows are painted on several threads (each_row)
        return rise.over(i, a, color, specular, relief);
    };
    return stocking_paint(file, c, map, eval, j.texel, j.normalY);
}

// The body map `path` is one of the maps of (its color, specular or normal map), and which; null when none. The
// debug stripes paint the color map only.
inline const StockingData::BodyMap *body_map_of(const StockingData &d, const std::string &path, bool debug, StockingMap &out) {
    auto same = [&](const std::string &p) { return !p.empty() && lower(p) == lower(path); };
    for (const StockingData::BodyMap &b : d.bodies) {
        if (same(b.texture))
            return out = StockingMap::Color, &b;
        if (!debug && same(b.specular))
            return out = StockingMap::Specular, &b;
        if (!debug && same(b.normal))
            return out = StockingMap::Normal, &b;
    }
    return nullptr;
}
// Whether a look covers the body or the hands.
inline bool covers_body(const StockingLook &l) { return l.debug || (l.on && (l.body || l.hands)); }
// ---- A body's map: the torso, the arms and the hands (stocking_body.h) ----
// Its look is the legs' (no cut, no foot) or its own (B=); the gloves' the body's or their own (G=). The torso is
// covered up to the neckline, the arms out to the sleeves' end (sleeveless: to the armhole), the hands by gloves;
// each edge has a hem, the band's trim ([Cuts] Hem) in the fabric's color.
struct StockingBodyJob {
    StockingJob body, glove;
    body::Marks marks;
    int kind = 0, neck = body::Crew;
    float neckValue = 0, neckExtra[2] = {0, 0}, sleeveCut = body::kNone, gloveTop = body::kNone, soft = 0.15f, hemHeight = 0.8f;
    bool hands = false, wholeSleeves = false, debug = false;
    float hemThickness = 0.15f, hemCast = 0.225f, hemDensity = 1; // thinner than the legs' bands, its shadow as much lighter
    StockingTrim hem;
};
// The look a body or its gloves take: the legs' without their cut and foot, an own look over it.
inline StockingLook body_look(const StockingLook &legs, bool own, const body::Look &b) {
    StockingLook l = legs;
    l.cut.clear(), l.cutValues.clear(), l.length = StockingLength::Tights, l.footless = false, l.partColors = false, l.top = 0;
    if (own) {
        l.material = b.material, l.pattern = b.pattern, l.denier = b.denier, l.gloss = b.gloss, l.scale = b.scale, l.angle = b.angle;
        l.strength = b.strength, l.motifSet = true;
        memcpy(l.rgb, b.rgb, sizeof l.rgb), memcpy(l.motif, b.motif, sizeof l.motif);
    }
    return l;
}
inline bool stocking_body_job(const StockingLook &look, const StockingData &data, const stocking_lib::Ini &patterns, const stocking_lib::Ini &cuts,
                              const LibReader &read, StockingBodyJob &out, std::string &why) {
    out = StockingBodyJob();
    if (!data.body.ready())
        return why = "body data", false;
    StockingData d = data;
    d.texel = data.bodyTexel > 0 ? data.bodyTexel : data.texel, d.foot = 0, d.waist = 0; // the legs' waist is not the body's end
    StockingLook b = body_look(look, look.ownBody, look.bodyLook);
    b.stretch = body_stretch(look);
    StockingLook g = body_look(b, look.ownGlove, look.gloveLook);
    if (look.ownGlove && look.gloveLook.stretch >= 0)
        g.stretch = look.gloveLook.stretch;
    if (!stocking_job(b, d, patterns, cuts, read, out.body, why) || !stocking_job(g, d, patterns, cuts, read, out.glove, why))
        return false;
    out.marks = data.body, out.debug = look.debug;
    for (StockingJob *j : {&out.body, &out.glove})
        j->zoneAround[0] = data.body.armAround, j->zoneAround[1] = data.body.torsoAround;
    out.kind = look.body, out.neck = look.neck, out.neckValue = look.neckValue, out.hands = look.hands;
    memcpy(out.neckExtra, look.neckExtra, sizeof out.neckExtra);
    out.wholeSleeves = look.body == 2 && look.sleeve >= 1;
    out.sleeveCut = look.body == 1 ? look.armhole : look.body == 2 ? (out.wholeSleeves ? body::kNone : look.sleeve * data.body.armLength) : -body::kNone;
    if (look.hands)
        out.gloveTop = out.wholeSleeves ? body::kNone : body::glove_top(look.glove, data.body.armLength, look.body ? out.sleeveCut : -body::kNone);
    out.soft = cuts.num("Cuts", "Soft", 0.15f), out.hemHeight = look.hem, out.hemDensity = look.hemDensity;
    out.hemThickness = std::max(cuts.num("Cuts", "HemThickness", 0.15f), 0.0f), out.hemCast = cuts.num("Cuts", "HemCast", 0.225f);
    std::string at = "trims/" + cuts.get("Cuts", "Hem", "band-narrow") + "/";
    if (!look.debug && (!lib_map(read, at + "opacity.z", out.hem.opacity) || !lib_map(read, at + "height.z", out.hem.height) ||
                        !lib_map(read, at + "gloss.z", out.hem.gloss)))
        return why = "hem", false;
    return true;
}
// A body texel: how far inside the covered part it is (above 0), the gloves' share of its look.
inline float body_inside(const StockingBodyJob &j, const LegCoords &c, size_t i, float &gloveShare) {
    float along = c.along_at(i);
    const body::Marks &m = j.marks;
    gloveShare = 0;
    if (c.torso_at(i)) {
        if (!j.kind)
            return -body::kNone;
        body::Place p;
        p.length = c.length_at(i), p.x = along + m.armX, p.turn = c.turn_at(i), p.radius = c.radius_at(i);
        float value = j.neck == body::Crew ? 0 : j.neckValue;
        return body::distance(j.neck, value, j.neckExtra, p, m);
    }
    bool hand = along > m.armLength;
    float in = body::arm_inside(along, j.sleeveCut, j.hands ? j.gloveTop : body::kNone);
    if (j.wholeSleeves && !j.hands)
        in = std::min(in, m.armLength - along); // whole sleeves end at the wrist with bare hands
    if (j.hands)
        gloveShare = hand ? 1 : j.gloveTop < body::kNone / 2 ? std::clamp(0.5f + (along - (j.gloveTop - body::kGap / 2)) / j.soft, 0.0f, 1.0f) : 0;
    return in;
}
// `legs` (may be null): the texels the legs' stocking painted on this texture (a map holding both: Sherry Monitor's,
// Ada Carla's), left as they are: painted twice, the waist showed a darker band.
inline bool stocking_body_tex(std::vector<uint8_t> &file, const LegCoords &c, const StockingBodyJob &j, StockingMap map,
                              const std::vector<uint8_t> *legs = nullptr) {
    if (legs && legs->size() != (size_t)c.width * c.height)
        legs = nullptr; // another resolution: no texel matches
    // the hem along each edge: the band's trim, its edge at the edge
    auto hem_at = [&](size_t i, float in) {
        float within = j.hemHeight > 0 ? std::clamp(0.5f - (in - j.hemHeight) / j.soft, 0.0f, 1.0f) : 0;
        return within > 0 && in < j.hemHeight + j.soft ? stocking_lib::sample(j.hem.opacity, c.turn_at(i) * 4, in / j.hemHeight, true, false) * within : 0;
    };
    TrimRise rise;
    if (!j.debug && j.hemHeight > 0)
        rise.make(c, j.body, j.body.texel, [&](size_t i) {
            float share, in = body_inside(j, c, i, share), keep = std::clamp(0.5f + in / j.soft, 0.0f, 1.0f);
            return keep > 0 ? hem_at(i, in) * keep : 0;
        });
    rise.thickness = j.hemThickness, rise.cast = j.hemCast;
    TexelEval fabric = [&](size_t i, float color[3], float *specular, float *relief) {
        int zone = c.torso_at(i) ? 1 : 0;
        if (j.debug)
            return stocking_texel(j.body, c.turn_at(i), c.length_at(i), c.radius_at(i), color, specular, relief, nullptr, zone);
        float share, in = body_inside(j, c, i, share);
        float keep = std::clamp(0.5f + in / j.soft, 0.0f, 1.0f);
        if (keep <= 0)
            return 0.0f;
        const float ring = zone ? torso_ring(j.body.torso.data(), c.length_at(i)) : arm_ring(j.body.torso.data(), c.along_at(i), j.marks.armLength);
        float cb[3] = {0, 0, 0}, cg[3] = {0, 0, 0}, sb[3] = {0, 0, 0}, sg[3] = {0, 0, 0}, rb = 0, rg = 0;
        float ab = share < 1 ? stocking_texel(j.body, c.turn_at(i), c.length_at(i), c.radius_at(i), cb, specular ? sb : nullptr, relief ? &rb : nullptr, nullptr, zone, ring) : 0;
        float ag = share > 0 ? stocking_texel(j.glove, c.turn_at(i), c.length_at(i), c.radius_at(i), cg, specular ? sg : nullptr, relief ? &rg : nullptr, nullptr, zone, ring) : 0;
        float a = ab * (1 - share) + ag * share;
        const StockingLook &own = share > 0.5f ? j.glove.look : j.body.look;
        for (int k = 0; k < 3; k++) {
            color[k] = a > 0 ? (cb[k] * ab * (1 - share) + (share > 0 ? cg[k] * ag * share : 0)) / a : own.rgb[k] * 255;
            if (specular)
                specular[k] = sb[k] * (1 - share) + sg[k] * share;
        }
        if (relief)
            *relief = rb * (1 - share) + rg * share;
        if (const float there = hem_at(i, in), hem = there * j.hemDensity; there > 0) { // in the fabric's color, over the fabric
            const float under = a * (1 - hem), all = under + hem;
            for (int k = 0; k < 3 && all > 0; k++)
                color[k] = (color[k] * under + own.rgb[k] * 255 * (1 - j.body.cutShade) * hem) / all;
            if (relief)
                *relief = std::max(*relief, j.body.cutRelief * stocking_lib::sample(j.hem.height, c.turn_at(i) * 4, in / j.hemHeight, true, false) * there);
            a = all;
        }
        return a * keep;
    };
    TexelEval eval = [&](size_t i, float color[3], float *specular, float *relief) {
        if (legs && (*legs)[i])
            return 0.0f;
        color[0] = color[1] = color[2] = 0; // off the stocking: only the hem's shadow
        if (specular)
            specular[0] = specular[1] = specular[2] = 0;
        if (relief)
            *relief = 0;
        return rise.over(i, fabric(i, color, specular, relief), color, specular, relief);
    };
    return stocking_paint(file, c, map, eval, j.body.texel, j.body.normalY);
}

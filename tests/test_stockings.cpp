// Host checks of src/stockings.h and src/stocking_lib.h: the data file, the panel's state row (0.4's rows still read),
// the library and coordinate map files, a look's job, the share and color of a texel (plain, material, pattern, the
// plain band, a library band and garter) and a texture painted: legs covered on every level, the rest untouched.
#include <cassert>
#include <cstdio>
#include "../src/stocking_paint.h"

static const float kGray[3] = {128, 128, 128};
// A TEX 0x9a file of w x h with `mips` levels, every block flat gray; DXT5 alpha bytes 0x5a.
static std::vector<uint8_t> gray_tex(int w, int h, uint8_t format, int mips = 1) {
    std::vector<uint8_t> t(16 + 4 * mips, 0);
    memcpy(t.data(), "TEX\0", 4);
    uint32_t v[3] = {0x2000009a, (uint32_t)mips | (uint32_t)w << 6 | (uint32_t)h << 19, 1u | (uint32_t)format << 8 | 1u << 16};
    memcpy(t.data() + 4, v, sizeof v);
    size_t stride = tex_dxt1(format) ? 8 : 16;
    for (int m = 0; m < mips; m++) {
        uint32_t at = (uint32_t)t.size();
        memcpy(t.data() + 16 + m * 4, &at, 4);
        for (size_t n = tex_level_size(format, w >> m, h >> m) / stride; n--;) {
            uint8_t blk[16];
            memset(blk, 0x5a, 16);
            finish_block(blk + (stride == 16 ? 8 : 0), tex_dxt1(format), false, kGray, kGray, 0);
            t.insert(t.end(), blk, blk + stride);
        }
    }
    return t;
}
static void texel(const std::vector<uint8_t> &tex, bool dxt1, int level, int w, int x, int y, float out[3]) {
    TexInfo t;
    assert(tex_parse(tex.data(), tex.size(), t));
    size_t stride = dxt1 ? 8 : 16, o = t.offsets[level] + ((size_t)(y / 4) * ((w + 3) / 4) + x / 4) * stride + (dxt1 ? 0 : 8);
    Palette p = palette_of(tex.data() + o, dxt1);
    int k = (y % 4) * 4 + x % 4;
    memcpy(out, p.color[(p.bits >> (k * 2)) & 3], sizeof(float) * 3);
}
// A .z file of 8-bit texels, or (planes 3, u16) a coordinate map with each row's differences.
static std::vector<uint8_t> z_file(const std::vector<uint8_t> &raw, uint32_t size, uint32_t w, uint32_t h) {
    std::vector<uint8_t> out(12);
    uint32_t head[3] = {size, w, h};
    memcpy(out.data(), head, 12);
    std::vector<uint8_t> z = zlib_stored(raw.data(), raw.size());
    out.insert(out.end(), z.begin(), z.end());
    return out;
}
// An 8x8 coordinate map: the left half legs at length `len`, turn by column (0..0.5), radius 5; the right half off.
static std::vector<uint8_t> coord_file(float len) {
    std::vector<uint16_t> planes(8 * 8 * 3, 0);
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 4; x++) {
            size_t i = (size_t)y * 8 + x;
            planes[i] = (uint16_t)(x * 8192), planes[64 + i] = (uint16_t)((len + 64) * 256), planes[128 + i] = 5 * 64;
        }
    for (int p = 0; p < 3; p++) // each row as differences
        for (int y = 0; y < 8; y++)
            for (int x = 7; x > 0; x--)
                planes[p * 64 + y * 8 + x] = (uint16_t)(planes[p * 64 + y * 8 + x] - planes[p * 64 + y * 8 + x - 1]);
    std::vector<uint8_t> raw(planes.size() * 2);
    memcpy(raw.data(), planes.data(), raw.size());
    return z_file(raw, (uint32_t)raw.size(), 8, 8);
}
// A tile of n x n texels of one value.
static std::vector<uint8_t> flat(int n, uint8_t v) { return z_file(std::vector<uint8_t>((size_t)n * n, v), (uint32_t)(n * n), n, n); }

int main() {
    { // NeckEdge: 32 height,radius pairs; a place's distance from the opening between the bins
        std::string text;
        for (int k = 0; k < body::kEdgeBins; k++)
            text += (k ? ";" : "") + std::string(k < 16 ? "146,3" : "142,5");
        body::Marks m;
        assert(body::neck_edge_parse(text, m) && m.edged && m.edgeH[31] == 142 && m.edgeR[0] == 3);
        assert(!body::neck_edge_parse("146,3;142", m) && !m.edged);
        body::neck_edge_parse(text, m);
        body::Place p{};
        p.turn = 0.25f, p.length = 143, p.radius = 7; // bin 8 (146,3): 3 down and 4 out
        assert(std::fabs(body::neck_edge_distance(p, m) - 5) < 1e-4f);
    }
    // the data file
    StockingData d;
    assert(stocking_data_parse("; c\r\n[Legs]\r\nHem=83.9\r\nTexel=0.0376\r\nTexture=data\\a\\pl0590_01skin_BM pl0590_01skin_BM.coord.z\r\n", d));
    assert(d.hem > 83.89f && d.texel > 0.0375f && d.textures.size() == 1 && d.textures[0].mask == "pl0590_01skin_BM.coord.z");
    assert(d.speculars.size() == 1 && d.speculars[0].empty());
    assert(stocking_data_parse("Texture=a_BM a.coord.z a_MM\n", d) && d.speculars[0] == "a_MM" && d.normals[0].empty());
    assert(stocking_data_parse("Texture=a_BM a.coord.z - a_NM\n", d) && d.speculars[0].empty() && d.normals[0] == "a_NM");
    assert(stocking_data_parse("Foot=17.5\nCrotchFront=4,6\nCrotchSize=2\nTexture=a_BM a.coord.z - - a.crotch.z\n", d) && d.foot == 17.5f &&
           d.crotch.front[1] == 6 && d.crotch.size == 2 && d.crotches[0] == "a.crotch.z");
    assert(!stocking_data_parse("CrotchSize=0\nTexture=a_BM a.coord.z\n", d) && !stocking_data_parse("CrotchBack=4\nTexture=a_BM a.coord.z\n", d));
    assert(stocking_data_parse("Texture=a_BM a.coord.z - a_NM\n", d)); // for the map checks below
    StockingMap which;
    assert(stocking_map_of(d, 0, "A_nm", false, which) && which == StockingMap::Normal && !stocking_map_of(d, 0, "a_NM", true, which));
    assert(stocking_map_of(d, 0, "a_BM", true, which) && which == StockingMap::Color && !stocking_map_of(d, 0, "b_BM", false, which));
    assert(!stocking_data_parse("[Legs]\nHem=50\n", d) && !stocking_data_parse("Texture=only_a_path\n", d));

    // the state row: 0.4's rows, then the library's names, color, cut and size
    StockingLook l;
    assert(stocking_parse("on 20,18,18 40 thigh 47.5", l) && l.on && l.denier == 40 && l.length == StockingLength::Thigh && l.top == 47.5f);
    assert(stocking_format(l) == "on 20,18,18 40 thigh 47.5" && l.material.empty() && l.cut.empty() && !l.motifSet);
    assert(stocking_parse("off 0,0,0 15 tights", l) && !l.on && stocking_format(l) == "off 0,0,0 15 tights");
    const char *full = "on 20,18,18 15 thigh 70.0 m=sheer p=fishnet+fine c=150,20,40 cut=garter+lace s=1.50 g=0.25";
    assert(stocking_parse(full, l) && l.material == "sheer" && l.pattern == "fishnet fine" && l.cut == "garter lace" && l.motifSet &&
           l.scale == 1.5f && l.gloss == 0.25f && stocking_format(l) == full);
    assert(stocking_parse("on 1,2,3 40 tights g=0.00", l) && l.gloss == 0 && stocking_parse("on 1,2,3 40 tights", l) && l.gloss < 0);
    const char *more = "on 20,18,18 15 thigh 70.0 p=fishnet cut=garter+lace a=45 st=0.50 t=255,0,0;0,255,0;0,0,255 cv=BandHeight:3,StrapWidth:2";
    assert(stocking_parse(more, l) && l.angle == 45 && l.strength == 0.5f && l.partColors && l.parts[1][1] == 1 &&
           l.cutValues.size() == 2 && l.cutValues["StrapWidth"] == 2 && stocking_format(l) == more);
    const char *deep = "on 1,2,3 40 tights p=fishnet st=0.50 dp=1.25";
    assert(stocking_parse(deep, l) && l.depth == 1.25f && stocking_format(l) == deep && stocking_parse("on 1,2,3 40 tights p=fishnet", l) && l.depth == 1);
    assert(stocking_parse("on 1,2,3 40 tights p=fishnet dp=0.00", l) && l.depth == 0);
    assert(stocking_parse("on 1,2,3 40 tights 72.0 cut=girdle+line", l) && l.top == 72 && l.cut == "girdle line");
    std::map<std::string, float> cv;
    assert(cut_values_parse("StrapWidth:2,BandHeight:3", cv) && cut_values_format(cv) == "BandHeight:3,StrapWidth:2");
    assert(!cut_values_parse("", cv) && !cut_values_parse("BandHeight:3,BandHeight:4", cv) && !cut_values_parse("BandHeight", cv));
    for (const char *bad : {"", "on", "on 1,2,3 40", "maybe 1,2,3 40 tights", "on 1,2,3 4 tights", "on 1,2,3 500 tights",
                            "on 1,2,3 40 socks", "on 1,2,3 40 tights 300", "on 1,2,3 40 thigh 0", "on 1,2,3 40x thigh", "on 1,2,3 40 tights m=",
                            "on 1,2,3 40 tights a=120", "on 1,2,3 40 tights s=9", "on 1,2,3 40 tights q=1", "on 1,2,3 40 tights c=red", "on 1,2,3 40 tights g=3",
                            "on 1,2,3 40 thigh cut=x t=1,2,3;4,5,6", "on 1,2,3 40 thigh cut=x cv=BandHeight:99", "on 1,2,3 40 thigh cut=x cv=Nope:1",
                            "on 1,2,3 40 tights st=3", "on 1,2,3 40 tights dp=2", "on 1,2,3 40 tights dp=-1"})
        assert(!stocking_parse(bad, l) && !l.on);

    // opacity by denier, and a thigh-high's default top under the hem
    float a20 = denier_opacity(20);
    StockingLook thigh;
    thigh.length = StockingLength::Thigh;
    assert(a20 > 0.3f && a20 < 0.4f && stocking_top(thigh, 54) == 54 - kThighBelowHem);
    assert(layer_opacity(20, 1, 1) > a20 - 1e-6f && layer_opacity(20, 1, 1) < a20 + 1e-6f && layer_opacity(20, 2, 1) > a20);

    // the library: INIs, maps and the names the panel lists
    stocking_lib::Ini patterns, cuts;
    patterns.parse("[mesh]\nKind=pattern\nTile=mesh@motif\nAround=4\nHeight=2\nShade=0.5\n[sheer]\nKind=material\nTile=sheer\nAround=6\n"
                   "Height=6\nDenier=20\nGloss=0.5\n[latex]\nKind=material\nTile=sheer\nAround=1\nHeight=1\n[pearl]\nKind=material\n"
                   "Tile=sheer\nAround=1\nHeight=1\nSpecWhite=0.85\n[Patterns]\nOversample=1.5\n");
    cuts.parse("[Cuts]\nBandRepeats=4\nStraps=0.42 0.08\n[lace]\nBand=band\nBandHeight=4\n[garter]\nBand=band\nBandHeight=4\nStrap=strap\n"
               "StrapWidth=1\nStrapRepeat=10\nPiece=clasp\nPieceWidth=2\nPieceHeight=4\n[girdle]\nTights=1\nPanty=0.5\n");
    assert((stocking_lib::pattern_names(patterns, true) == std::vector<std::string>{"sheer", "latex"})); // pearl: a hued shine
    assert(stocking_lib::pattern_names(patterns, false) == std::vector<std::string>{"mesh"});
    assert((stocking_lib::cut_names(cuts, false) == std::vector<std::string>{"lace", "garter"}));
    assert((stocking_lib::cut_names(cuts, true) == std::vector<std::string>{"girdle"}));
    assert(stocking_lib::tile_size(2, 0.0376f, 1.5f) == 128 && stocking_lib::tile_size(100, 0.01f, 1.5f) == 1024);
    std::map<std::string, std::vector<uint8_t>> files;
    for (const char *tile : {"tiles/mesh@motif/", "tiles/sheer/"})
        for (int n = 8; n <= 1024; n *= 2) {
            files[std::string(tile) + "opacity_" + std::to_string(n) + ".z"] = flat(n, 255);
            files[std::string(tile) + "height_" + std::to_string(n) + ".z"] = flat(n, 255);
            files[std::string(tile) + "gloss_" + std::to_string(n) + ".z"] = flat(n, 200);
        }
    for (const char *trim : {"band", "strap", "clasp"}) {
        files[std::string("trims/") + trim + "/opacity.z"] = flat(8, 255);
        files[std::string("trims/") + trim + "/height.z"] = flat(8, 0);
        files[std::string("trims/") + trim + "/gloss.z"] = flat(8, 50);
    }
    LibReader read = [&](const std::string &path, std::vector<uint8_t> &out) {
        auto it = files.find(path);
        return it != files.end() && (out = it->second, true);
    };
    stocking_lib::Map8 m8;
    assert(stocking_lib::map8_read(files["trims/band/opacity.z"], m8) && m8.w == 8 && stocking_lib::sample(m8, 0.3f, 0.6f, true, true) == 1);
    assert(stocking_lib::sample(m8, 1.5f, 0.5f, false, true) == 0); // outside a clamped axis

    { // every row once, whatever the threads
        for (int rows : {0, 1, 7, 500}) {
            std::vector<int> seen((size_t)rows, 0);
            each_row(rows, [&](int y) { seen[(size_t)y]++; });
            assert(std::count(seen.begin(), seen.end(), 1) == rows);
        }
    }
    { // stretch: the hips sheerest, then the thighs, the knees and calves, all below the denier set; the feet a little over it; more so for more stretch, 0 even
        StockingLook s;
        assert(stocking_parse("on 1,2,3 20 tights sx=0.60", s) && s.stretch == 0.6f && stocking_format(s) == "on 1,2,3 20 tights sx=0.60");
        assert(stocking_parse("on 1,2,3 20 tights", s) && s.stretch == 0 && !stocking_parse("on 1,2,3 20 tights sx=2.10", s));
        auto at = [](float stretch, float y) { return stretched_denier(20, stretch, kRingR, y, leg_ring(kRingR, y)); };
        assert(at(0, 90) == 20 && at(1, 90) < at(1, 72) && at(1, 72) < at(1, 52) && at(1, 52) < at(1, 36) && at(1, 36) < 20 && 20 < at(1, 20) && at(1, 20) < 23);
        assert(at(2, 90) < at(1, 90) && at(2, 20) > at(1, 20) && std::fabs(at(1, 90) - 10) < 0.2f && at(2, 20) < 25);
        assert(stretched_denier(20, 1, kRingR, 4, 13) == stretched_denier(20, 1, kRingR, 4, 3)); // a foot's distance does not count
        std::vector<float> wide(kRingR, kRingR + kLegRings);
        for (float &r : wide)
            r *= 1.5f;
        assert(stretched_denier(20, 1, wide.data(), 72, 7.4f) < at(1, 72));
        StockingJob even, pulled;
        std::string why;
        s = StockingLook(), s.on = true;
        assert(stocking_job(s, 90, 0.0376f, patterns, cuts, read, even, why));
        s.stretch = 1;
        assert(stocking_job(s, 90, 0.0376f, patterns, cuts, read, pulled, why));
        float c[3];
        assert(stocking_texel(pulled, 0.5f, 85, 8.4f, c) < stocking_texel(even, 0.5f, 85, 8.4f, c));
        assert(stocking_texel(pulled, 0.5f, 26, 3.6f, c) > stocking_texel(even, 0.5f, 26, 3.6f, c));
        // a body stocking goes on above, stretched too: the same density where they meet, the waist denser than the hips
        // and the bust, the arms as the shoulders all along
        pulled.look.body = 1, even.look.body = 1;
        pulled.look.stretch = 0.7f; // a body's job holds its own stretch already
        auto torso = [&](const StockingJob &j, float y) { return stocking_texel(j, 0.5f, y, 11, c, nullptr, nullptr, nullptr, 1, torso_ring(j.torso.data(), y)); };
        auto arm = [&](const StockingJob &j) { return stocking_texel(j, 0.5f, 120, 3, c, nullptr, nullptr, nullptr, 0, arm_ring(j.torso.data())); };
        StockingJob whole = pulled; // the legs'
        whole.look.stretch = 1;
        assert(std::fabs(stocking_texel(whole, 0.5f, 100, 8.4f, c) - torso(pulled, 100)) < 1e-4f);
        assert(torso(pulled, 100) < torso(pulled, 112) && torso(pulled, 130) < torso(pulled, 112) && torso(pulled, 112) < torso(even, 112));
        assert(std::fabs(arm(pulled) - torso(pulled, 140)) < 1e-4f && arm(pulled) < arm(even));
        StockingJob less = even; // the torso takes 0.7 of the legs' stretch
        less.look.denier = pulled.look.denier * std::pow(kRestR / kRingR[kLegRings - 1], kPull * 0.7f);
        assert(std::fabs(torso(pulled, 100) - torso(less, 100)) < 1e-4f && torso(pulled, 100) > stocking_texel(whole, 0.5f, 90, 8.9f, c));
        { // a stretch of the body's own: in the text, and what the legs meet
            StockingLook mine = whole.look, back;
            mine.cut.clear(), mine.length = StockingLength::Tights, mine.ownBody = true, mine.bodyLook.denier = mine.denier;
            assert(std::fabs(body_stretch(mine) - 0.7f) < 1e-6f && stocking_parse(stocking_format(mine), back) && back.bodyLook.stretch < 0);
            mine.bodyLook.stretch = 0.25f;
            assert(body_stretch(mine) == 0.25f && stocking_parse(stocking_format(mine), back) && back.bodyLook.stretch == 0.25f);
            StockingJob legs = pulled;
            legs.look = mine;
            StockingJob body = pulled;
            body.look.stretch = 0.25f;
            assert(std::fabs(stocking_texel(legs, 0.5f, 100, 8.4f, c) - torso(body, 100)) < 1e-4f);
            mine.bodyLook.stretch = 2.5f;
            assert(!stocking_parse(stocking_format(mine), back));
        }
        assert(torso(even, 112) == torso(even, 130) && torso(even, 112) == arm(even));
        pulled.look.stretch = 1;
        // a body of the same cloth in a denier of its own: the legs reach that one by the waist, and only there
        StockingJob own = pulled, thin = even;
        own.look.ownBody = true, own.look.bodyLook.material = own.look.material, own.look.bodyLook.denier = thin.look.denier = 12, thin.look.stretch = 1;
        assert(std::fabs(stocking_texel(own, 0.5f, 100, 8.4f, c) - stocking_texel(thin, 0.5f, 100, 8.4f, c)) < 1e-4f);
        assert(stocking_texel(own, 0.5f, 85, 8.4f, c) == stocking_texel(pulled, 0.5f, 85, 8.4f, c));
        own.look.bodyLook.pattern = "mesh"; // another cloth: its own business
        assert(stocking_texel(own, 0.5f, 100, 8.4f, c) == stocking_texel(pulled, 0.5f, 100, 8.4f, c));
    }

    { // a dark cloth getting slowly sheerer: no steps of 8 in its reds and blues, which show as stains
        float worst = 0;
        for (int step = 0; step <= 240; step++) {
            uint8_t rgb[48], block[8];
            float want[3] = {12 + step * 0.10f, 11 + step * 0.06f, 11 + step * 0.05f}, got[3] = {0, 0, 0}, mean[3] = {0, 0, 0};
            for (int p = 0; p < 48; p++)
                rgb[p] = (uint8_t)(want[p % 3] + 0.5f), mean[p % 3] += rgb[p] / 16.0f;
            dxt1_block(rgb, block);
            Palette q = palette_of(block, true);
            for (int p = 0; p < 16; p++)
                for (int k = 0; k < 3; k++)
                    got[k] += q.color[q.bits >> p * 2 & 3][k] / 16;
            for (int k = 0; k < 3; k++)
                worst = std::max(worst, std::fabs(got[k] - mean[k]));
        }
        assert(worst < 1.5f);
    }

    // jobs: a missing name fails, a plain look needs nothing
    StockingJob job;
    std::string why;
    StockingLook look;
    look.on = true, look.denier = 200, look.material = "sheer", look.pattern = "mesh";
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && job.fabric.ready() && job.pattern.ready() && !job.cut);
    look.pattern = "nothing";
    assert(!stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && why == "pattern nothing");
    look.pattern.clear(), look.length = StockingLength::Thigh, look.cut = "girdle";
    assert(!stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why)); // a tights cut on a thigh-high
    look.cut = "nowhere";
    assert(!stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && why == "cut nowhere");

    // texels: a full-density pattern is the motif color; a garter's band and straps are trims in the motif color
    float c[3];
    look = StockingLook(), look.on = true, look.denier = 20, look.pattern = "mesh", look.motifSet = true, look.motif[0] = 1;
    look.motif[1] = look.motif[2] = 0;
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why));
    assert(stocking_texel(job, 0.3f, 30, 5, c) > 0.99f && c[0] > 250 && c[1] < 5);
    look.pattern.clear(), look.length = StockingLength::Thigh, look.top = 40, look.cut = "garter";
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && job.garter);
    assert(stocking_texel(job, 0.3f, 38, 5, c) > 0.99f && c[0] > 150 && c[1] < 5); // the band, 2 under the top
    assert(stocking_texel(job, 0.42f, 45, 5, c) > 0.99f && c[0] > 150);           // a strap above the top
    assert(stocking_texel(job, 0.25f, 45, 5, c) == 0);                            // between the straps: bare
    float below = stocking_texel(job, 0.3f, 20, 5, c);
    assert(below > a20 - 0.01f && below < a20 + 0.01f && c[0] < 25); // the fabric under the band
    look.cut.clear();
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why));
    assert(stocking_texel(job, 0.3f, 38, 5, c) >= 0.92f && stocking_texel(job, 0.3f, 41, 5, c) == 0); // the plain band
    assert(stocking_texel(job, 0.3f, 30, 5, c) > a20 - 0.01f && stocking_texel(job, 0.3f, 30, 5, c) < a20 + 0.01f);
    look.length = StockingLength::Tights;
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && stocking_texel(job, 0.3f, 80, 5, c) > a20 - 0.01f);
    // a tights cut: the stocking all the way up, its control top (Panty) denser from the band up
    look.cut = "girdle", look.top = 40;
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && job.tights && !job.banded);
    float leg = stocking_texel(job, 0.3f, 30, 5, c), brief = stocking_texel(job, 0.3f, 45, 5, c);
    assert(leg > a20 - 0.01f && leg < a20 + 0.01f && brief > leg + 0.2f);
    // the cut's numbers from the look, and its parts' own colors: a red band, green straps, blue clasps
    look = StockingLook(), look.on = true, look.denier = 20, look.length = StockingLength::Thigh, look.top = 40, look.cut = "garter";
    look.cutValues["BandHeight"] = 8, look.cutValues["StrapWidth"] = 3, look.partColors = true;
    look.parts[0][0] = 1, look.parts[1][1] = 1, look.parts[2][2] = 1;
    assert(stocking_job(look, 54, 0.0376f, patterns, cuts, read, job, why) && job.bandHeight == 8 && job.strapWidth == 3);
    stocking_texel(job, 0.3f, 34, 5, c); // 6 under the top: in the band only with its own height of 8
    assert(c[0] > 150 && c[1] < 20);
    stocking_texel(job, 0.42f, 45, 5, c); // a strap
    assert(c[1] > 150 && c[0] < 20);
    // a pattern turned a quarter round: the same tile, its axes swapped; strength scales its opacity
    {
        files["tiles/mesh@motif/opacity_8.z"] = flat(8, 255);
        StockingLook turned;
        turned.on = true, turned.denier = 20, turned.pattern = "mesh", turned.angle = 90, turned.strength = 0.5f;
        assert(stocking_job(turned, 54, 1, patterns, cuts, read, job, why) && job.pattern.turnCos == 0 && job.pattern.turnSin == 1);
        float half = stocking_texel(job, 0.3f, 30, 5, c);
        float full = 1 - (1 - a20) * (1 - 0.5f); // fabric under a half-strength full pattern
        assert(std::fabs(half - full) < 0.02f);
        // depth scales the pattern's relief and shading (never past black); 0: flat. Its opacity stays
        stocking_lib::Ini raised = patterns;
        raised.sections["mesh"]["Relief"] = "0.2", raised.sections["mesh"]["Shade"] = "0.8";
        turned.depth = 1.5f;
        assert(stocking_job(turned, 54, 1, raised, cuts, read, job, why) && std::fabs(job.pattern.relief - 0.3f) < 1e-5f && job.pattern.shade == 1);
        turned.depth = 0;
        assert(stocking_job(turned, 54, 1, raised, cuts, read, job, why) && job.pattern.relief == 0 && job.pattern.shade == 0);
        assert(std::fabs(stocking_texel(job, 0.3f, 30, 5, c) - half) < 1e-5f);
    }

    // gloss: the fabric's gloss map by its Gloss (or the look's), RE6's scale, in the fabric's hue lightened to white
    {
        StockingLook shiny;
        shiny.on = true, shiny.denier = 200, shiny.material = "sheer", shiny.rgb[0] = 1, shiny.rgb[1] = shiny.rgb[2] = 0;
        float col[3], spec[3];
        assert(stocking_job(shiny, 54, 0.0376f, patterns, cuts, read, job, why) && job.glossLevel == 0.5f);
        stocking_texel(job, 0.3f, 30, 5, col, spec);
        float g = 200 * 0.5f * kGlossScale;
        assert(std::fabs(spec[0] - g) < 1 && spec[1] == spec[0] && spec[2] == spec[0]); // gray, whatever the color
        shiny.gloss = 0;
        assert(stocking_job(shiny, 54, 0.0376f, patterns, cuts, read, job, why));
        stocking_texel(job, 0.3f, 30, 5, col, spec);
        assert(spec[0] == 0 && spec[1] == 0);                       // matte
        shiny.material.clear(), shiny.gloss = -1;                    // plain: sheer nylon's gloss
        assert(stocking_job(shiny, 54, 0.0376f, patterns, cuts, read, job, why) && job.glossLevel == 0.78f);
    }

    // the coordinate map
    LegCoords coords;
    assert(leg_coords_read(coord_file(20), coords) && coords.width == 8 && coords.on(0) && !coords.on(5));
    assert(coords.turn_at(2) == 0.25f && coords.length_at(9) == 20 && coords.radius_at(1) == 5);
    std::vector<uint8_t> broken = coord_file(20);
    broken[4] = 9; // another width
    assert(!leg_coords_read(broken, coords) && leg_coords_read(coord_file(20), coords));

    // a texture: opaque black tights over the left half on every level, the right half and the DXT5 alpha untouched
    for (uint8_t format : {kTexDxt1, kTexDxt5}) {
        bool dxt1 = format == kTexDxt1;
        std::vector<uint8_t> tex = gray_tex(8, 8, format, 2);
        StockingLook black;
        black.on = true, black.rgb[0] = black.rgb[1] = black.rgb[2] = 0, black.denier = 200;
        assert(stocking_job(black, 54, 0.0376f, patterns, cuts, read, job, why) && stocking_tex(tex, coords, job));
        float v[3];
        texel(tex, dxt1, 0, 8, 1, 1, v);
        assert(v[0] < 20 && v[1] < 20 && v[2] < 20);
        texel(tex, dxt1, 0, 8, 6, 6, v);
        assert(v[0] > 120 && v[0] < 136);
        texel(tex, dxt1, 1, 4, 0, 0, v); // level 1: made from level 0, half legs half gray in its one block
        assert(v[0] < 136);
        if (!dxt1)
            for (size_t b = 0; b < 4; b++)
                for (size_t i = 0; i < 8; i++)
                    assert(tex[24 + b * 16 + i] == 0x5a);
    }
    // a specular map at half the coordinate map's size: each texel the mean of the four under it (half on the legs)
    {
        std::vector<uint8_t> tex = gray_tex(4, 4, kTexSpecular);
        StockingLook shiny;
        shiny.on = true, shiny.denier = 200, shiny.gloss = 2;
        shiny.rgb[0] = shiny.rgb[1] = shiny.rgb[2] = 1;
        assert(stocking_job(shiny, 54, 0.0376f, patterns, cuts, read, job, why) && stocking_tex(tex, coords, job, StockingMap::Specular));
        float v[3], g = kPlainGloss * 2 * kGlossScale * denier_opacity(200);
        texel(tex, true, 0, 4, 0, 0, v); // the left half: legs
        assert(std::fabs(v[0] - (128 * (1 - denier_opacity(200)) + g)) < 10);
        texel(tex, true, 0, 4, 3, 3, v); // the right half: as it was
        assert(v[0] > 120 && v[0] < 136);
    }
    // a crotchless pantyhose: bare skin in the opening, its elastic round it, the stocking beyond
    {
        StockingData legs;
        legs.hem = 54, legs.texel = 0.04f;
        cuts.parse("[open]\nTights=1\nCrotch=5\nCrotchHem=0.5\n");
        StockingLook open;
        open.on = true, open.denier = 40, open.cut = "open";
        assert(stocking_job(open, legs, patterns, cuts, read, job, why) && job.opening == 5);
        float inside[3] = {0, 5, 4.2f}, elastic[3] = {0, 5, 4.2f + 1.3f * 5 * 1.2f + 0.3f}, away[3] = {6, -20, 0};
        float c3[3];
        assert(stocking_texel(job, 0.5f, 60, 5, c3, nullptr, nullptr, inside) < 0.01f);  // the front opening's middle
        assert(stocking_texel(job, 0.5f, 60, 5, c3, nullptr, nullptr, elastic) > 0.7f); // its edge
        float far = stocking_texel(job, 0.5f, 30, 5, c3, nullptr, nullptr, away);
        assert(std::fabs(far - denier_opacity(40)) < 0.01f); // down the thigh: the stocking
        // footless: the stocking above the line, its hem just above it, bare below
        legs.foot = 15;
        StockingLook bare;
        bare.on = true, bare.denier = 20, bare.footless = true;
        files["trims/band-narrow/opacity.z"] = flat(8, 255), files["trims/band-narrow/height.z"] = flat(8, 0), files["trims/band-narrow/gloss.z"] = flat(8, 0);
        assert(stocking_job(bare, legs, patterns, cuts, read, job, why) && job.foot == 15);
        assert(stocking_texel(job, 0.3f, 10, 5, c3) == 0 && stocking_texel(job, 0.3f, 15.4f, 5, c3) > 0.9f);
        assert(std::fabs(stocking_texel(job, 0.3f, 25, 5, c3) - a20) < 0.01f);
        bare.footless = false; // a look that asks for its feet keeps them
        assert(stocking_job(bare, legs, patterns, cuts, read, job, why) && job.foot == 0 && stocking_texel(job, 0.3f, 10, 5, c3) > 0.3f);
        assert(stocking_parse("on 1,2,3 20 tights footless", l) && l.footless && stocking_format(l) == "on 1,2,3 20 tights footless");
    }
    // a normal map: a ridge of relief tilts the normals on its sides, flat skin elsewhere stays as it was
    {
        files["tiles/mesh@motif/height_8.z"] = flat(8, 0);
        std::vector<uint8_t> tex(16, 0), level(64 * 16 / 16);
        memcpy(tex.data(), "TEX\0", 4);
        uint32_t v[3] = {0x2000009a, 1u | 8u << 6 | 8u << 19, 1u | (uint32_t)kTexNormal << 8 | 1u << 16}, at = 20;
        memcpy(tex.data() + 4, v, sizeof v);
        tex.resize(20), memcpy(tex.data() + 16, &at, 4);
        uint8_t flatBlock[16], fx[16], fy[16];
        memset(fx, 128, 16), memset(fy, 128, 16);
        nm_encode_block(fx, fy, flatBlock);
        for (int b = 0; b < 4; b++)
            tex.insert(tex.end(), flatBlock, flatBlock + 16);
        std::vector<uint8_t> before = tex;
        StockingLook ridge;
        ridge.on = true, ridge.denier = 200, ridge.length = StockingLength::Thigh, ridge.top = 20.5f, ridge.cut = "lace";
        cuts.parse("[Cuts]\nRelief=0.5\n");
        files["trims/band/height.z"] = flat(8, 255);
        assert(stocking_job(ridge, 54, 0.1f, patterns, cuts, read, job, why) && job.cutRelief == 0.5f && stocking_tex(tex, coords, job, StockingMap::Normal));
        uint8_t x[16], y[16];
        nm_decode_block(tex.data() + 20, x, y); // the legs' block: the band's relief over all of it, flat inside it
        nm_decode_block(tex.data() + 20 + 16, fx, fy); // off the legs: as it was
        assert(memcmp(tex.data() + 20 + 16, before.data() + 20 + 16, 16) == 0);
        int tilted = 0;
        for (int k = 0; k < 16; k++)
            tilted += std::abs(x[k] - 128) > 6 || std::abs(y[k] - 128) > 6;
        assert(tilted > 0); // the edge of the raised band and legs
        std::vector<uint8_t> colorMap = gray_tex(8, 8, kTexDxt1);
        assert(!stocking_tex(colorMap, coords, job, StockingMap::Normal)); // not a normal map
    }
    // the body: its row, the necklines, the gloves, a body map painted
    {
        StockingLook b;
        const char *row = "on 20,18,18 20 tights b=2 L=0.50 n=v,0.40,7.00 B=sheer;fishnet;10,10,10;200,0,0;30;-1.00;1.00;0;1.00 hands gl=0.30 "
                          "G=;;255,0,0;255,0,0;80;0.50;1.00;0;1.00";
        assert(stocking_parse(row, b) && b.body == 2 && b.sleeve == 0.5f && b.neck == body::Vee && b.neckExtra[0] == 7 && b.ownBody &&
               b.bodyLook.pattern == "fishnet" && b.hands && b.glove == 0.3f && b.ownGlove && b.gloveLook.rgb[0] == 1);
        StockingLook again;
        assert(stocking_parse(stocking_format(b), again) && stocking_format(again) == stocking_format(b));
        for (const char *bad : {"on 1,2,3 20 tights b=2 n=cami,0.80,5.00,7.00", "on 1,2,3 20 tights n=round,0.50", "on 1,2,3 20 tights b=1 L=9",
                                "on 1,2,3 20 tights b=2 L=2", "on 1,2,3 20 tights gl=0.5", "on 1,2,3 20 tights b=3", "on 1,2,3 20 tights b=1 n=v,2,7"})
            assert(!stocking_parse(bad, b));
        assert(stocking_parse("on 1,2,3 20 tights b=1 L=2.00 n=tube,5.00,7.00 hands", b) && b.armhole == 2 && b.neck == body::Tube);
        // the edge band: default 0.4 left out of the text, another kept, out of range refused
        assert(b.hem == kBodyHem && stocking_format(b).find("hh=") == std::string::npos);
        assert(stocking_parse("on 1,2,3 20 tights b=1 hh=0.40", b) && b.hem == 0.4f && stocking_format(b).find(" hh=0.40") != std::string::npos);
        assert(!stocking_parse("on 1,2,3 20 tights b=1 hh=3", b));
        assert(stocking_parse("on 1,2,3 20 tights b=1 hd=0.80", b) && b.hemDensity == 0.8f && stocking_format(b).find(" hd=0.80") != std::string::npos);
        assert(stocking_parse("on 1,2,3 20 tights b=1", b) && b.hemDensity == 0.5f && stocking_format(b).find("hd=") == std::string::npos);
        assert(!stocking_parse("on 1,2,3 20 tights b=1 hd=1.5", b));

        body::Marks m;
        m.armX = 12, m.armLength = 48, m.pit = 130, m.neck = 140, m.top = 146, m.navel = 106;
        body::Place p;
        p.length = 120, p.x = 3, p.turn = 0.5f, p.radius = 9;
        float none[2] = {0, 0}, vee[2] = {7, 0};
        assert(body::distance(body::Crew, 0, none, p, m) == 26);                       // 26 under the neck's edge
        p.x = 1;
        assert(body::distance(body::Vee, 1, vee, p, m) < 0);                            // inside a deep V at the front
        p.turn = 0;                                                                      // at the back: a shallow scoop
        assert(body::distance(body::Vee, 1, vee, p, m) > 0);
        p.x = 20, p.length = 131;                                                        // past the armhole: a tube top takes it off
        float tube[2] = {7, 0};
        assert(body::distance(body::Tube, 5, tube, p, m) < 0);
        p.x = 13, p.length = 110;                    // hips wider than ArmX, under the armpit: a camisole covers them
        float cami[2] = {5, 7};
        assert(body::distance(body::Cami, 0.4f, cami, p, m) > 0 && body::distance(body::Tube, 5, tube, p, m) > 0);
        assert(body::glove_top(0, 48, body::kNone) == 47.5f && body::glove_top(1, 48, 10) == 12); // at the wrist; never into a sleeve
        assert(body::glove_top(1, 48, 47) == body::kNone);

        // a body map, a 4x4 block each: the torso at height 120 (top left), an arm 10 out (top right), a hand past the
        // wrist (bottom left)
        std::vector<uint16_t> planes(8 * 8 * 5, 0);
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++) {
                int part = y < 4 ? (x < 4 ? 0 : 1) : (x < 4 ? 2 : 3);
                if (part == 3)
                    continue;
                size_t i = (size_t)y * 8 + x;
                planes[i] = 16384, planes[64 + i] = (uint16_t)((120 + 64) * 256), planes[128 + i] = 5 * 64;
                planes[192 + i] = part == 0 ? 65535 : 0, planes[256 + i] = (uint16_t)((part == 0 ? -4 : part == 1 ? 10 : 50) * 256 + 32 * 256);
            }
        for (int q = 0; q < 5; q++)
            for (int y = 0; y < 8; y++)
                for (int x = 7; x > 0; x--)
                    planes[q * 64 + y * 8 + x] = (uint16_t)(planes[q * 64 + y * 8 + x] - planes[q * 64 + y * 8 + x - 1]);
        std::vector<uint8_t> raw(planes.size() * 2);
        memcpy(raw.data(), planes.data(), raw.size());
        LegCoords bodyMap;
        assert(leg_coords_read(z_file(raw, (uint32_t)raw.size(), 8, 8), bodyMap) && bodyMap.planes == 5);
        assert(bodyMap.torso_at(0) && !bodyMap.torso_at(4) && bodyMap.along_at(4) == 10 && bodyMap.along_at(32) == 50);
        StockingData d;
        d.hem = 54, d.texel = 0.04f, d.body = m, d.body.torsoAround = 1.5f, d.body.armAround = 0.5f;
        StockingLook over;
        over.on = true, over.denier = 200, over.rgb[0] = over.rgb[1] = over.rgb[2] = 0, over.body = 2, over.sleeve = 0.1f, over.hands = true;
        over.ownGlove = true, over.gloveLook.denier = 200, over.gloveLook.rgb[0] = 1, over.gloveLook.rgb[1] = over.gloveLook.rgb[2] = 0;
        StockingBodyJob bj;
        assert(stocking_body_job(over, d, patterns, cuts, read, bj, why) && bj.body.zoneAround[1] == 1.5f && bj.sleeveCut == 4.8f);
        assert(bj.hemDensity == 0.5f && bj.hemThickness == 0.15f && bj.body.thickness == 0.3f); // a body's hem is thinner than the legs' bands
        std::vector<uint8_t> tex = gray_tex(8, 8, kTexDxt1);
        assert(stocking_body_tex(tex, bodyMap, bj, StockingMap::Color));
        float v[3];
        texel(tex, true, 0, 8, 0, 1, v); // the torso: the body's black
        assert(v[0] < 40);
        texel(tex, true, 0, 8, 5, 1, v); // the arm past a short sleeve, before the glove: bare
        assert(v[0] > 110 && v[0] < 140 && v[1] > 110);
        texel(tex, true, 0, 8, 1, 5, v); // the hand: the glove's red
        assert(v[0] > 180 && v[1] < 60);
        over.body = 0, over.hands = false;
        assert(!covers_body(over) && stocking_body_job(over, d, patterns, cuts, read, bj, why));
        d.body = body::Marks();
        assert(!stocking_body_job(over, d, patterns, cuts, read, bj, why)); // a costume without a body map
    }
    { // a trim's thickness: a rounded step, a darker rim, a shadow beside it; nothing further off, or without trims
        LegCoords flatMap;
        std::vector<uint16_t> planes(3 * 32 * 32, 0);
        for (int y = 0; y < 32; y++)
            planes[1024 + y * 32] = 65535; // on everywhere (rows are stored as differences)
        std::vector<uint8_t> raw(planes.size() * 2);
        memcpy(raw.data(), planes.data(), raw.size());
        assert(leg_coords_read(z_file(raw, (uint32_t)raw.size(), 32, 32), flatMap) && flatMap.on(0) && flatMap.on(1023));
        StockingJob sewn;
        TrimRise rise;
        float color[3] = {100, 100, 100}, relief = 0;
        assert(rise.over(0, 0.5f, color, nullptr, &relief) == 0.5f && color[0] == 100 && relief == 0);
        rise.make(flatMap, sewn, 0.08f, [](size_t i) { return i % 32 >= 16 ? 1.0f : 0.0f; }); // two texels round
        const size_t row = 16 * 32;
        assert(rise.over(row + 5, 0, color, nullptr, &relief) == 0 && relief == 0); // far beside: bare as it was
        assert(rise.over(row + 26, 1, color, nullptr, &relief) == 1 && color[0] == 100 && std::fabs(relief - 0.3f) < 1e-4f); // well inside
        float rim = 0, out = 0;
        assert(rise.over(row + 16, 1, color, nullptr, &rim) == 1 && color[0] < 100 && color[0] > 65 && rim > 0.1f && rim < 0.3f);
        const float shade = rise.over(row + 15, 0, color, nullptr, &out);
        assert(shade > 0.05f && shade < 0.45f && color[0] == 0 && out > 0 && out < rim);
    }
    // the debug stripes paint every leg texel
    {
        std::vector<uint8_t> tex = gray_tex(8, 8, kTexDxt1);
        StockingLook dbg;
        dbg.debug = true;
        assert(stocking_job(dbg, 54, 0.0376f, patterns, cuts, read, job, why) && stocking_tex(tex, coords, job));
        float v[3];
        texel(tex, true, 0, 8, 0, 0, v); // turn 0: red
        assert(v[0] > 180 && v[2] < 60);
        std::vector<uint8_t> notTex(4, 0);
        assert(!stocking_tex(notTex, coords, job));
    }
    puts("test_stockings: ok");
}

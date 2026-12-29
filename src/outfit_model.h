// Editing RE6 player models for outfit swaps: rebuild a MOD 0xd3 with meshes appended, add a material to an MRL, graft
// a body's neck skin into another body and ease a collar around a thicker neck. Pure code (tests/test_outfit.cpp);
// tools/re6_neck_graft.py is the same logic checked offline against the game's files.
//
// MOD 0xd3 (BH6.exe 1.0.6 player models): u16 bones +6, meshes +8, materials +10; u32 vertices +0xc, indices +0x10,
// triangles +0x14, vertex bytes +0x18; offsets +0x24 bones, +0x28 groups, +0x2c material name hashes, +0x30 mesh rows
// (48 bytes), +0x34 vertex buffer, +0x38 index buffer, +0x3c its end (4-byte aligned; 4 zero bytes follow); box min +0x50.
// After the rows: u32 count and 144-byte boxes, one per bone a mesh's vertices weight (u32 bone index first, bone
// order), handed out to the meshes in order (row +37). Row: u16 kind +0 (0xfdf7 drawn, 0xe6c8 hidden shell), vertex
// count +2, lod mask << 24 | material << 12 | group id +4, stride +10, base +12, vertex offset +16, format +20, first
// index +24, index count +28, box count +37, u16 serial +38 (1..meshes, any order), index min/max +40/+42. Indices are
// triangle lists counted from the vertex offset. Positions: s16 x3 at +0 times (first inverse bind diagonal / 32767)
// from the box minimum; skin formats 0x14d40020 / 0x64593023 hold weight 0 in pos.w, bone indices at +16, weights
// 1-2 as halfs at +24/+26. MRL 0x21: u32 materials +8, textures +0xc, texture table +0x14, material table +0x18;
// 76-byte texture rows (path at +12), 60-byte material rows (name hash +4, block size +8, block offset +0x34,
// animation block size/offset +0x30/+0x38); parameter rows of 12 bytes (kind = low nibble, 3: texture, 1-based).
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace outfit {

static const uint16_t kDrawn = 0xfdf7, kHidden = 0xe6c8;
static const size_t kRow = 48, kBox = 144;

template <typename T> inline T rd(const std::vector<uint8_t> &d, size_t at) {
    T v;
    memcpy(&v, d.data() + at, sizeof v);
    return v;
}
template <typename T> inline void wr(std::vector<uint8_t> &d, size_t at, T v) { memcpy(d.data() + at, &v, sizeof v); }
inline float half(uint16_t h) {
    int e = (h >> 10) & 0x1f, m = h & 0x3ff;
    float v = e == 0 ? std::ldexp((float)m, -24) : e == 31 ? INFINITY : std::ldexp((float)(m | 0x400), e - 25);
    return h & 0x8000 ? -v : v;
}
inline bool skin_format(uint32_t f) { return f == 0x14d40020 || f == 0x64593023; }

struct Vec3 {
    double x, y, z; // double and round-half-even, as tools/re6_neck_graft.py: the same bytes
};

// A parsed model; false from parse() when the layout is not the one described above.
struct Model {
    std::vector<uint8_t> d;
    uint32_t meshes = 0, materials = 0, nverts = 0, nidx = 0, ntris = 0;
    uint32_t bonesAt = 0, groupsAt = 0, matsAt = 0, rowsAt = 0, vb = 0, ib = 0, ibEnd = 0, boxesAt = 0, boxCount = 0;
    std::vector<uint8_t> boneIds;
    double lo[3] = {0, 0, 0}, scale = 0;

    bool parse(std::vector<uint8_t> data) {
        d = std::move(data);
        if (d.size() < 0x70 || memcmp(d.data(), "MOD\0", 4) || rd<uint16_t>(d, 4) != 0xd3)
            return false;
        uint16_t nb = rd<uint16_t>(d, 6);
        meshes = rd<uint16_t>(d, 8), materials = rd<uint16_t>(d, 10);
        nverts = rd<uint32_t>(d, 0xc), nidx = rd<uint32_t>(d, 0x10), ntris = rd<uint32_t>(d, 0x14);
        bonesAt = rd<uint32_t>(d, 0x24), groupsAt = rd<uint32_t>(d, 0x28), matsAt = rd<uint32_t>(d, 0x2c);
        rowsAt = rd<uint32_t>(d, 0x30), vb = rd<uint32_t>(d, 0x34), ib = rd<uint32_t>(d, 0x38), ibEnd = rd<uint32_t>(d, 0x3c);
        boxesAt = rowsAt + meshes * (uint32_t)kRow;
        if (!nb || (size_t)bonesAt + 88u * nb + 4 > d.size() || (uint64_t)matsAt + materials * 4ull > d.size() || boxesAt + 4 > d.size() || ibEnd > d.size() || ib > ibEnd || vb > ib)
            return false;
        boxCount = rd<uint32_t>(d, boxesAt);
        // the game pads the indices to 4 bytes; a mod's tool may end them otherwise (Requiem Sherry: 2 bytes more)
        if ((uint64_t)boxesAt + 4 + (uint64_t)boxCount * kBox != vb || (uint64_t)ib + nidx * 2ull > ibEnd || ibEnd > ((ib + nidx * 2 + 3) & ~3u) + 4)
            return false;
        boneIds.clear();
        for (uint16_t i = 0; i < nb; i++)
            boneIds.push_back(d[bonesAt + i * 24]);
        for (int a = 0; a < 3; a++)
            lo[a] = rd<float>(d, 0x50 + a * 4);
        scale = rd<float>(d, bonesAt + 88 * nb) / 32767.0;
        for (uint32_t i = 0; i < meshes; i++) { // every row's indices and vertices inside the buffers
            size_t o = rowsAt + i * kRow;
            uint32_t stride = d[o + 10], off = rd<uint32_t>(d, o + 16), first = rd<uint32_t>(d, o + 24), n = rd<uint32_t>(d, o + 28);
            if ((uint64_t)ib + ((uint64_t)first + n) * 2 > ibEnd || stride < 8)
                return false;
            uint16_t top = 0;
            for (uint32_t k = 0; k < n; k++)
                top = std::max(top, rd<uint16_t>(d, ib + (first + k) * 2));
            if ((uint64_t)vb + off + ((uint64_t)top + 1) * stride > ib) // a damaged or foreign model: not edited
                return false;
        }
        return scale > 0;
    }
    size_t row(uint32_t i) const { return rowsAt + i * kRow; }
    uint32_t material_hash(uint32_t m) const { return rd<uint32_t>(d, matsAt + m * 4); }
    std::vector<std::vector<uint8_t>> boxes_of(uint32_t i) const {
        size_t start = 0;
        for (uint32_t j = 0; j < i; j++)
            start += d[row(j) + 37];
        std::vector<std::vector<uint8_t>> out;
        for (size_t k = 0; k < d[row(i) + 37]; k++) {
            size_t at = boxesAt + 4 + (start + k) * kBox;
            out.emplace_back(d.begin() + at, d.begin() + at + kBox);
        }
        return out;
    }
    // Steps from the box's low corner, signed: a mod's vertices may lie behind the box it kept (Sherry Magic girl).
    Vec3 position(size_t at) const {
        return {lo[0] + rd<int16_t>(d, at) * scale, lo[1] + rd<int16_t>(d, at + 2) * scale, lo[2] + rd<int16_t>(d, at + 4) * scale};
    }
    // byte address of every vertex a mesh uses and its material (each vertex once, in the file's order); `only`: these materials
    // `drawnOnly`: not the hidden shells (Ada EX1's komono, Sherry EX1's pants: whole-body proxies)
    std::vector<std::pair<size_t, uint32_t>> vertices(const std::set<uint32_t> *only = nullptr, bool drawnOnly = false) const {
        std::vector<std::pair<size_t, uint32_t>> out;
        std::vector<bool> seen(ib - vb);
        for (uint32_t i = 0; i < meshes; i++) {
            size_t o = row(i);
            uint32_t material = (rd<uint32_t>(d, o + 4) >> 12) & 0xfff;
            if ((only && !only->count(material)) || (drawnOnly && rd<uint16_t>(d, o) != kDrawn))
                continue;
            uint32_t stride = d[o + 10], off = rd<uint32_t>(d, o + 16), first = rd<uint32_t>(d, o + 24), n = rd<uint32_t>(d, o + 28);
            for (uint32_t k = 0; k < n; k++) {
                size_t at = vb + off + (size_t)rd<uint16_t>(d, ib + (first + k) * 2) * stride;
                if (at + 6 <= ib && !seen[at - vb])
                    seen[at - vb] = true, out.emplace_back(at, material);
            }
        }
        std::sort(out.begin(), out.end());
        return out;
    }
    // Points over the drawn triangles of `only` (LOD 0) at most `step` apart, from height `fromY` up: a big triangle
    // has no vertex where a small one of another model lies over it (Sherry Monitor's breastbone).
    std::vector<Vec3> surface(const std::set<uint32_t> *only, double step, double fromY) const {
        std::vector<Vec3> out;
        for (uint32_t i = 0; i < meshes; i++) {
            size_t o = row(i);
            uint32_t word = rd<uint32_t>(d, o + 4), material = (word >> 12) & 0xfff;
            if ((only && !only->count(material)) || rd<uint16_t>(d, o) != kDrawn || !((word >> 24) & 1))
                continue;
            uint32_t stride = d[o + 10], off = rd<uint32_t>(d, o + 16), first = rd<uint32_t>(d, o + 24), n = rd<uint32_t>(d, o + 28);
            for (uint32_t t = 0; t + 2 < n; t += 3) {
                Vec3 c[3];
                for (int k = 0; k < 3; k++)
                    c[k] = position(vb + off + (size_t)rd<uint16_t>(d, ib + (first + t + k) * 2) * stride);
                if (std::max({c[0].y, c[1].y, c[2].y}) < fromY)
                    continue;
                double longest = 0;
                for (int k = 0; k < 3; k++)
                    longest = std::max(longest, std::hypot(c[k].x - c[(k + 1) % 3].x, c[k].y - c[(k + 1) % 3].y, c[k].z - c[(k + 1) % 3].z));
                int parts = std::max(1, (int)std::ceil(longest / step));
                for (int a = 0; a <= parts; a++)
                    for (int b = 0; a + b <= parts; b++) {
                        double u = (double)a / parts, v = (double)b / parts, w = 1 - u - v;
                        out.push_back({c[0].x * w + c[1].x * u + c[2].x * v, c[0].y * w + c[1].y * u + c[2].y * v, c[0].z * w + c[1].z * u + c[2].z * v});
                    }
            }
        }
        return out;
    }
};

// Whether two models differ in nothing but their vertices (another body shape of the same model, or briefs of another cut).
inline bool vertices_only(const std::vector<uint8_t> &a, std::vector<uint8_t> b) {
    Model m;
    if (a.size() != b.size() || !m.parse(a))
        return false;
    std::copy(a.begin() + m.vb, a.begin() + m.ib, b.begin() + m.vb);
    return a == b;
}

struct NewMesh {
    std::vector<uint8_t> row; // 48 bytes; offsets and counts filled in by build()
    std::vector<std::vector<uint8_t>> boxes;
    std::vector<uint8_t> verts;
    std::vector<uint16_t> indices;
};
// The model with these material name hashes and meshes appended. Nothing appended gives the same bytes.
inline std::vector<uint8_t> build(const Model &m, const std::vector<uint32_t> &newHashes, const std::vector<NewMesh> &newMeshes) {
    const std::vector<uint8_t> &d = m.d;
    std::vector<uint8_t> hashes(d.begin() + m.matsAt, d.begin() + m.rowsAt);
    for (uint32_t h : newHashes)
        hashes.insert(hashes.end(), (uint8_t *)&h, (uint8_t *)&h + 4);
    std::vector<uint8_t> rows(d.begin() + m.rowsAt, d.begin() + m.boxesAt), boxes(d.begin() + m.boxesAt + 4, d.begin() + m.vb),
        vb(d.begin() + m.vb, d.begin() + m.ib), ib(d.begin() + m.ib, d.begin() + m.ib + m.nidx * 2);
    uint32_t nverts = m.nverts, nidx = m.nidx;
    for (const NewMesh &mesh : newMeshes) {
        std::vector<uint8_t> r = mesh.row;
        uint32_t stride = r[10], count = (uint32_t)(mesh.verts.size() / stride);
        wr<uint16_t>(r, 2, (uint16_t)count);
        wr<uint32_t>(r, 12, 0);
        wr<uint32_t>(r, 16, (uint32_t)vb.size());
        wr<uint32_t>(r, 24, (uint32_t)(ib.size() / 2));
        wr<uint32_t>(r, 28, (uint32_t)mesh.indices.size());
        wr<uint16_t>(r, 40, *std::min_element(mesh.indices.begin(), mesh.indices.end()));
        wr<uint16_t>(r, 42, *std::max_element(mesh.indices.begin(), mesh.indices.end()));
        r[37] = (uint8_t)mesh.boxes.size();
        wr<uint16_t>(r, 38, (uint16_t)(rows.size() / kRow + 1)); // a new serial
        wr<uint32_t>(r, 4, rd<uint32_t>(r, 4) & ~0xfffu);       // group 0: every model has it
        rows.insert(rows.end(), r.begin(), r.end());
        for (const auto &b : mesh.boxes)
            boxes.insert(boxes.end(), b.begin(), b.end());
        vb.insert(vb.end(), mesh.verts.begin(), mesh.verts.end());
        ib.insert(ib.end(), (const uint8_t *)mesh.indices.data(), (const uint8_t *)mesh.indices.data() + mesh.indices.size() * 2);
        nverts += count, nidx += (uint32_t)mesh.indices.size();
    }
    std::vector<uint8_t> out(d.begin(), d.begin() + m.matsAt);
    uint32_t rowsAt = m.matsAt + (uint32_t)hashes.size(), boxesAt = rowsAt + (uint32_t)rows.size();
    uint32_t vbAt = boxesAt + 4 + (uint32_t)boxes.size(), ibAt = vbAt + (uint32_t)vb.size();
    ib.resize((ib.size() + 3) & ~(size_t)3, 0);
    wr<uint16_t>(out, 8, (uint16_t)(rows.size() / kRow));
    wr<uint16_t>(out, 10, (uint16_t)(hashes.size() / 4));
    wr<uint32_t>(out, 0xc, nverts);
    wr<uint32_t>(out, 0x10, nidx);
    wr<uint32_t>(out, 0x14, m.ntris + (nidx - m.nidx) / 3);
    wr<uint32_t>(out, 0x18, (uint32_t)vb.size());
    wr<uint32_t>(out, 0x2c, m.matsAt);
    wr<uint32_t>(out, 0x30, rowsAt);
    wr<uint32_t>(out, 0x34, vbAt);
    wr<uint32_t>(out, 0x38, ibAt);
    wr<uint32_t>(out, 0x3c, ibAt + (uint32_t)ib.size());
    uint32_t boxCount = (uint32_t)(boxes.size() / kBox);
    out.insert(out.end(), hashes.begin(), hashes.end());
    out.insert(out.end(), rows.begin(), rows.end());
    out.insert(out.end(), (uint8_t *)&boxCount, (uint8_t *)&boxCount + 4);
    out.insert(out.end(), boxes.begin(), boxes.end());
    out.insert(out.end(), vb.begin(), vb.end());
    out.insert(out.end(), ib.begin(), ib.end());
    out.insert(out.end(), d.begin() + m.ibEnd, d.end());
    return out;
}

// ---- MRL ----
struct Mrl {
    std::vector<uint8_t> d;
    uint32_t mats = 0, texs = 0, texAt = 0, matAt = 0;
    bool parse(std::vector<uint8_t> data) { // false for a stub (costumes with texture sets: 28 bytes, no materials)
        d = std::move(data);
        if (d.size() <= 0x20 || memcmp(d.data(), "MRL\0", 4))
            return false;
        mats = rd<uint32_t>(d, 8), texs = rd<uint32_t>(d, 0xc), texAt = rd<uint32_t>(d, 0x14), matAt = rd<uint32_t>(d, 0x18);
        if ((uint64_t)texAt + texs * 76ull > d.size() || (uint64_t)matAt + mats * 60ull > d.size())
            return false;
        for (uint32_t i = 0; i < mats; i++)
            if ((uint64_t)rd<uint32_t>(d, matAt + i * 60 + 0x34) + rd<uint32_t>(d, matAt + i * 60 + 8) > d.size())
                return false;
        return mats > 0;
    }
    std::string texture(uint32_t i) const { // 0-based
        const char *p = (const char *)d.data() + texAt + i * 76 + 12;
        return std::string(p, strnlen(p, 64));
    }
    int find(uint32_t nameHash) const {
        for (uint32_t i = 0; i < mats; i++)
            if (rd<uint32_t>(d, matAt + i * 60 + 4) == nameHash)
                return (int)i;
        return -1;
    }
    // texture paths a material names, in parameter order (kind 3 rows)
    std::vector<std::string> material_textures(uint32_t i) const {
        std::vector<std::string> out;
        uint32_t size = rd<uint32_t>(d, matAt + i * 60 + 8), at = rd<uint32_t>(d, matAt + i * 60 + 0x34);
        for (uint32_t p = at; p + 12 <= at + size; p += 12) {
            uint32_t info = rd<uint32_t>(d, p), value = rd<uint32_t>(d, p + 4);
            if (((info >> 8) & 0xff) != 0xcd)
                break;
            if ((info & 0xf) == 3 && value && value <= texs)
                out.push_back(texture(value - 1));
        }
        return out;
    }
    // the first color map (_BM) that is not the shared blood overlay, lower case, file name only
    std::string main_map(uint32_t i) const {
        for (const std::string &t : material_textures(i)) {
            std::string low = t;
            for (char &c : low)
                c = (char)tolower((unsigned char)c);
            if (low.size() > 3 && low.compare(low.size() - 3, 3, "_bm") == 0 && low.find("blood") == std::string::npos)
                return low.substr(low.rfind('\\') + 1);
        }
        return "";
    }
};
// Where a vertex's texture coordinates are (two halves), by its format; -1: it has none.
inline int uv_at(uint32_t format) {
    return skin_format(format) ? 20 : format == 0xc31f201c || format == 0xa8fab018 || format == 0xd877801b ? 16 : -1;
}
// What is hidden: color maps (lower-case file names), and where on one that a part still seen shares (`at`; none: all of it), named `key`.
struct HiddenArea {
    std::string key;
    std::function<bool(double u, double v)> at;
};
typedef std::map<std::string, HiddenArea> Hidden;
// The meshes drawn with a material whose color map (main_map) is one of `maps` hidden: every
// index of their triangles set to their first vertex, so they draw nothing (zero-area triangles). The rows stay as they
// are: a row's kind (kHidden) is not a "do not draw" switch in the game (the whole model went away). Of the rows no distance
// draws (a whole head's shadow is one mesh, its hat in it) the triangles on the hidden points go too. Of a map hidden in part,
// the triangles whose middle is there; of its meshes with no coordinates, those on the hidden points. The number hidden; -1
// when the model or the MRL does not read.
inline int hide_meshes(std::vector<uint8_t> &model, const std::vector<uint8_t> &mrl, const Hidden &maps) {
    Model m;
    Mrl r;
    if (!m.parse(model) || !r.parse(mrl))
        return -1;
    int n = 0;
    std::set<std::array<int16_t, 3>> gone; // the points of what is hidden
    std::vector<size_t> shades;            // the rows judged by them: those no distance draws, a map's with no coordinates
    auto point = [&](size_t o, uint32_t j) {
        const size_t at = m.vb + rd<uint32_t>(model, o + 16) + (size_t)rd<uint16_t>(model, m.ib + j * 2) * model[o + 10];
        return std::array<int16_t, 3>{rd<int16_t>(model, at), rd<int16_t>(model, at + 2), rd<int16_t>(model, at + 4)};
    };
    for (uint32_t i = 0; i < m.meshes; i++) {
        size_t o = m.row(i);
        uint32_t material = (rd<uint32_t>(model, o + 4) >> 12) & 0xfff, first = rd<uint32_t>(model, o + 24), count = rd<uint32_t>(model, o + 28);
        int k = material < m.materials ? r.find(m.material_hash(material)) : -1;
        const auto part = k < 0 || !count ? maps.end() : maps.find(r.main_map((uint32_t)k));
        const int uv = uv_at(rd<uint32_t>(model, o + 20));
        const bool some = part != maps.end() && part->second.at;
        if (part == maps.end() || (some && uv < 0)) {
            if (some || (count && rd<uint16_t>(model, o) != kDrawn && model[o + 7] == 0xff))
                shades.push_back(o);
            continue;
        }
        if (some) {
            bool any = false;
            for (uint32_t j = first; j + 3 <= first + count; j += 3) {
                double c[2] = {0, 0};
                for (uint32_t v = 0; v < 6; v++)
                    c[v % 2] += half(rd<uint16_t>(model, m.vb + rd<uint32_t>(model, o + 16) + (size_t)rd<uint16_t>(model, m.ib + (j + v / 2) * 2) * model[o + 10] + (size_t)uv + v % 2 * 2)) / 3.0;
                if (!part->second.at(c[0], c[1]))
                    continue;
                for (uint32_t v = 0; v < 3; v++)
                    gone.insert(point(o, j + v));
                for (uint32_t v : {1u, 2u})
                    wr<uint16_t>(model, m.ib + (j + v) * 2, rd<uint16_t>(model, m.ib + j * 2));
                any = true;
            }
            n += any;
            continue;
        }
        for (uint32_t j = 0; j < count; j++)
            gone.insert(point(o, first + j));
        uint16_t v = rd<uint16_t>(model, m.ib + first * 2);
        for (uint32_t j = 1; j < count; j++)
            wr<uint16_t>(model, m.ib + (first + j) * 2, v);
        n++;
    }
    for (size_t o : shades)
        for (uint32_t j = rd<uint32_t>(model, o + 24), end = j + rd<uint32_t>(model, o + 28); j + 3 <= end; j += 3)
            if (gone.count(point(o, j)) && gone.count(point(o, j + 1)) && gone.count(point(o, j + 2)))
                for (uint32_t k : {1u, 2u})
                    wr<uint16_t>(model, m.ib + (j + k) * 2, rd<uint16_t>(model, m.ib + j * 2));
    return n;
}
// Where meshes are moved to: grown by `size` and tilted back by `tilt` (radians) round `pivot`, then `up` and `ahead` (cm).
struct Placement {
    double pivot[3] = {0, 0, 0}, up = 0, ahead = 0, tilt = 0, size = 1;
};
typedef std::map<std::string, Placement> Places; // by color map, a lower-case file name
// The meshes drawn with a material whose color map is one of `places` (as hide_meshes picks them, their shadows too) moved
// there, before any is hidden. The number moved: a part with a point beyond what the positions can say stays where it was.
// -1, and the model as it was, when one does not read.
inline int place_meshes(std::vector<uint8_t> &model, const std::vector<uint8_t> &mrl, const Places &places) {
    Model m;
    Mrl r;
    if (!m.parse(model) || !r.parse(mrl))
        return -1;
    std::vector<uint8_t> out = model;
    std::set<size_t> done; // a vertex is moved once
    int n = 0;
    for (uint32_t i = 0; i < m.meshes; i++) {
        const size_t o = m.row(i);
        const uint32_t material = (rd<uint32_t>(model, o + 4) >> 12) & 0xfff, stride = model[o + 10], off = rd<uint32_t>(model, o + 16);
        const uint32_t first = rd<uint32_t>(model, o + 24), count = rd<uint32_t>(model, o + 28);
        const int k = material < m.materials ? r.find(m.material_hash(material)) : -1;
        const auto place = k < 0 || !count ? places.end() : places.find(r.main_map((uint32_t)k));
        if (place == places.end())
            continue;
        const Placement &to = place->second;
        const double c = std::cos(to.tilt), s = std::sin(to.tilt);
        const bool lit = skin_format(rd<uint32_t>(model, o + 20)) && stride >= 16; // a normal at +8, a tangent at +12 (figure.h)
        for (uint32_t j = 0; j < count; j++) {
            const size_t at = m.vb + off + (size_t)rd<uint16_t>(model, m.ib + (first + j) * 2) * stride;
            if (!done.insert(at).second)
                continue;
            const Vec3 p = m.position(at);
            const double x = p.x - to.pivot[0], y = p.y - to.pivot[1], z = p.z - to.pivot[2];
            const double q[3] = {to.pivot[0] + to.size * x, to.pivot[1] + to.size * (y * c + z * s) + to.up, to.pivot[2] + to.size * (z * c - y * s) + to.ahead};
            for (int a = 0; a < 3; a++) {
                const double step = std::nearbyint((q[a] - m.lo[a]) / m.scale);
                if (!(step >= -0x8000 && step <= 0x7fff)) { // this part stays, the others move
                    Places rest = places;
                    rest.erase(place->first);
                    return place_meshes(model, mrl, rest);
                }
                wr<int16_t>(out, at + a * 2, (int16_t)step);
            }
            for (size_t b : {at + 8, at + 12})
                if (lit) {
                    const double ny = model[b + 1] / 127.0 - 1, nz = model[b + 2] / 127.0 - 1;
                    out[b + 1] = (uint8_t)std::clamp(std::nearbyint((ny * c + nz * s + 1) * 127), 0.0, 254.0);
                    out[b + 2] = (uint8_t)std::clamp(std::nearbyint((nz * c - ny * s + 1) * 127), 0.0, 254.0);
                }
        }
        n++;
    }
    model = std::move(out);
    return n;
}
// `into` with material `index` of `from` appended under `nameHash`: its parameter block copied, its texture references
// mapped onto `into`'s texture paths (new rows appended). The tables move to the end, so no block changes offset.
inline std::vector<uint8_t> add_material(const Mrl &into, const Mrl &from, uint32_t index, uint32_t nameHash) {
    std::vector<std::vector<uint8_t>> texRows;
    std::vector<std::string> paths;
    auto lowered = [](std::string s) {
        for (char &c : s)
            c = (char)tolower((unsigned char)c);
        return s;
    };
    for (uint32_t i = 0; i < into.texs; i++) {
        texRows.emplace_back(into.d.begin() + into.texAt + i * 76, into.d.begin() + into.texAt + (i + 1) * 76);
        paths.push_back(lowered(into.texture(i)));
    }
    size_t rowAt = from.matAt + index * 60;
    uint32_t size = rd<uint32_t>(from.d, rowAt + 8), at = rd<uint32_t>(from.d, rowAt + 0x34);
    std::vector<uint8_t> block(from.d.begin() + at, from.d.begin() + at + size);
    for (size_t p = 0; p + 12 <= block.size(); p += 12) {
        uint32_t info = rd<uint32_t>(block, p), value = rd<uint32_t>(block, p + 4);
        if (((info >> 8) & 0xff) != 0xcd)
            break;
        if ((info & 0xf) == 3 && value && value <= from.texs) {
            std::string path = lowered(from.texture(value - 1));
            auto hit = std::find(paths.begin(), paths.end(), path);
            if (hit == paths.end()) {
                texRows.emplace_back(from.d.begin() + from.texAt + (value - 1) * 76, from.d.begin() + from.texAt + value * 76);
                paths.push_back(path);
                hit = paths.end() - 1;
            }
            wr<uint32_t>(block, p + 4, (uint32_t)(hit - paths.begin()) + 1);
        }
    }
    std::vector<uint8_t> out = into.d;
    out.resize((out.size() + 15) & ~(size_t)15, 0);
    uint32_t blockAt = (uint32_t)out.size();
    out.insert(out.end(), block.begin(), block.end());
    out.resize((out.size() + 15) & ~(size_t)15, 0);
    uint32_t texAt = (uint32_t)out.size();
    for (const auto &r : texRows)
        out.insert(out.end(), r.begin(), r.end());
    uint32_t matAt = (uint32_t)out.size();
    out.insert(out.end(), into.d.begin() + into.matAt, into.d.begin() + into.matAt + into.mats * 60);
    std::vector<uint8_t> r(from.d.begin() + rowAt, from.d.begin() + rowAt + 60);
    wr<uint32_t>(r, 4, nameHash);
    wr<uint32_t>(r, 0x30, 0), wr<uint32_t>(r, 0x34, blockAt), wr<uint32_t>(r, 0x38, 0); // no animation block
    out.insert(out.end(), r.begin(), r.end());
    wr<uint32_t>(out, 8, into.mats + 1);
    wr<uint32_t>(out, 0xc, (uint32_t)texRows.size());
    wr<uint32_t>(out, 0x14, texAt);
    wr<uint32_t>(out, 0x18, matAt);
    return out;
}

// ---- bones ----
struct Bones {
    size_t at = 0, n = 0;
    std::vector<uint8_t> id, parent;
    std::vector<Vec3> world;
};
// A model's bone table with each bone's bind place (up the parents); false when it does not read.
inline bool read_bones(const std::vector<uint8_t> &d, Bones &b) {
    if (d.size() < 0x5c)
        return false;
    b.n = rd<uint16_t>(d, 6), b.at = rd<uint32_t>(d, 0x24);
    if (!b.n || b.at + 152 * b.n > d.size())
        return false;
    std::vector<Vec3> off(b.n);
    for (size_t i = 0; i < b.n; i++) {
        b.id.push_back(d[b.at + i * 24]), b.parent.push_back(d[b.at + i * 24 + 1]);
        off[i] = {rd<float>(d, b.at + i * 24 + 12), rd<float>(d, b.at + i * 24 + 16), rd<float>(d, b.at + i * 24 + 20)};
        if (b.parent[i] != 255 && b.parent[i] >= b.n)
            return false;
    }
    b.world.assign(b.n, Vec3{0, 0, 0});
    for (size_t i = 0; i < b.n; i++) { // up the parents (at most n steps: no loops)
        size_t k = i, steps = 0;
        for (; k != 255 && steps <= b.n; k = b.parent[k], steps++)
            b.world[i] = {b.world[i].x + off[k].x, b.world[i].y + off[k].y, b.world[i].z + off[k].z};
        if (steps > b.n)
            return false;
    }
    return true;
}
// `model` (a donor body) with the bones `ids` moved to where `recv` (the receiver's body) has them, when both have them:
// a bone row's offset (+12) and local matrix translation (+48) are from its parent, the inverse bind translation (+48)
// is the box minimum less the bone's place; every bind rotation is the identity. Children keep their places. The rest
// pose stays as it is (each vertex weights bones whose bind matches); the bones the game moves sit where the
// receiver's motions and physics put them (Helena's breast bones are 2.7 above Ada's and Sherry's: the donor's chest
// rose under her collarbone). False when a model's bone table does not read.
inline bool align_bones(std::vector<uint8_t> &model, const std::vector<uint8_t> &recv, const std::set<uint8_t> &ids) {
    Bones m, r;
    if (!read_bones(model, m) || !read_bones(recv, r))
        return false;
    std::vector<Vec3> world = m.world;
    for (size_t i = 0; i < m.n; i++)
        for (size_t j = 0; ids.count(m.id[i]) && j < r.n; j++)
            if (r.id[j] == m.id[i])
                world[i] = r.world[j];
    const double lo[3] = {rd<float>(model, 0x50), rd<float>(model, 0x54), rd<float>(model, 0x58)};
    for (size_t i = 0; i < m.n; i++) {
        Vec3 base = m.parent[i] == 255 ? Vec3{0, 0, 0} : world[m.parent[i]];
        const double off[3] = {world[i].x - base.x, world[i].y - base.y, world[i].z - base.z}, w[3] = {world[i].x, world[i].y, world[i].z};
        for (int a = 0; a < 3; a++) {
            wr<float>(model, m.at + i * 24 + 12 + a * 4, (float)off[a]);
            wr<float>(model, m.at + 24 * m.n + 64 * i + 48 + a * 4, (float)off[a]);
            wr<float>(model, m.at + 88 * m.n + 64 * i + 48 + a * 4, (float)(lo[a] - w[a]));
        }
    }
    return true;
}

// `chain` (a donor's CTC) for the bones `was` moved to `now` by align_bones: the chains of two joints in `ids` (a breast)
// swing about the wearer's joint as wide at the donor's surface as about the donor's own, and their cones lean the way her
// joints go. Sherry's cone, made for joints 8.5 apart on the chest, flung the chest half as far again on Helena's, 15 apart
// from her back, and held it up 7 on her EX1's, which hang. After 60 bytes the file has a row of 80 per chain (node count
// first), then their nodes of 96: bone, +16 the cone's matrix (its axis is the first row), +80 its angle. A chain file that
// does not read, and joints that stayed, are left alone.
inline void fit_chains(std::vector<uint8_t> &chain, const Bones &was, const Bones &now, const std::set<uint8_t> &ids) {
    static const size_t kHead = 60, kChain = 80, kNode = 96, kAxes = 16, kAngle = 80;
    const uint64_t count = chain.size() < kHead ? 0 : rd<uint32_t>(chain, 16);
    uint64_t at = kHead + count * kChain;
    for (uint64_t k = 0; k < count && at <= chain.size(); k++) {
        const uint64_t nodes = rd<uint32_t>(chain, (size_t)(kHead + k * kChain)), here = at;
        at += nodes * kNode;
        if (at > chain.size() || nodes != 2)
            continue;
        size_t row[2] = {was.n, was.n};
        for (size_t j = 0; j < 2; j++)
            for (size_t i = 0; i < was.n; i++)
                if (ids.count(was.id[i]) && was.id[i] == rd<uint16_t>(chain, (size_t)(here + j * kNode)))
                    row[j] = i;
        if (row[0] == was.n || row[1] == was.n)
            continue;
        auto from = [](const Vec3 &a, const Vec3 &b) { return Vec3{b.x - a.x, b.y - a.y, b.z - a.z}; };
        auto dot = [](const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
        auto cross = [](const Vec3 &a, const Vec3 &b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
        const Vec3 &tip = was.world[row[1]], a = from(was.world[row[0]], tip), b = from(now.world[row[0]], now.world[row[1]]), out = from(now.world[row[0]], tip);
        const Vec3 step = from(was.world[row[0]], now.world[row[0]]), end = from(tip, now.world[row[1]]);
        const double la = std::sqrt(dot(a, a)), lb = std::sqrt(dot(b, b)), reach = std::sqrt(dot(out, out));
        if (la < 1e-3 || lb < 1e-3 || dot(step, step) + dot(end, end) < 1e-4)
            continue;
        const double c = dot(a, b) / (la * lb);
        if (c < -0.99) // straight back: no one way to turn it
            continue;
        const Vec3 w = cross(Vec3{a.x / la, a.y / la, a.z / la}, Vec3{b.x / lb, b.y / lb, b.z / lb});
        for (size_t r = 0; r < 3; r++) { // the least turn from a to b
            const size_t o = (size_t)here + kAxes + r * 16;
            const Vec3 v = {rd<float>(chain, o), rd<float>(chain, o + 4), rd<float>(chain, o + 8)}, u = cross(w, v), uu = cross(w, u);
            wr<float>(chain, o, (float)(v.x + u.x + uu.x / (1 + c)));
            wr<float>(chain, o + 4, (float)(v.y + u.y + uu.y / (1 + c)));
            wr<float>(chain, o + 8, (float)(v.z + u.z + uu.z / (1 + c)));
        }
        if (reach > la)
            wr<float>(chain, (size_t)here + kAngle, (float)(rd<float>(chain, (size_t)here + kAngle) * la / reach));
    }
}

// `model` with every triangle that has a corner below `y` made empty (its three indices the same: nothing drawn; the
// layout stays). Returns the triangles emptied, -1 when the model does not read.
inline long trim_below(std::vector<uint8_t> &model, double y) {
    Model m;
    if (!m.parse(model))
        return -1;
    long out = 0;
    for (uint32_t i = 0; i < m.meshes; i++) {
        size_t row = m.row(i);
        uint32_t stride = model[row + 10], off = rd<uint32_t>(model, row + 16), first = rd<uint32_t>(model, row + 24), n = rd<uint32_t>(model, row + 28);
        for (uint32_t t = 0; t + 2 < n; t += 3) {
            size_t at = m.ib + (size_t)(first + t) * 2;
            bool low = false;
            for (int c = 0; c < 3 && !low; c++)
                low = m.position(m.vb + off + (size_t)rd<uint16_t>(model, at + c * 2) * stride).y < y;
            if (low)
                wr<uint16_t>(model, at + 2, rd<uint16_t>(model, at)), wr<uint16_t>(model, at + 4, rd<uint16_t>(model, at)), out++;
        }
    }
    return out;
}

// ---- neck graft ----
static const double kAxisX = 0.0, kAxisZ = -1.0; // the neck axis, x and z
static const double kTuck = 0.8;                  // how far the grafted neck goes under the donor's skin where both are
inline double axis_r(const Vec3 &p) { return std::sqrt((p.x - kAxisX) * (p.x - kAxisX) + (p.z - kAxisZ) * (p.z - kAxisZ)); }

inline uint32_t crc32(const std::string &s) {
    uint32_t c = 0xffffffffu;
    for (unsigned char ch : s) {
        c ^= ch;
        for (int k = 0; k < 8; k++)
            c = c >> 1 ^ (0xedb88320u & (0u - (c & 1)));
    }
    return ~c;
}

// The receiver's drawn skin meshes of `skin` materials cut to whole triangles in the neck column (corners at y >= cut,
// within `radius` of the axis; corners within `reachOf` of a point of `cover`, the donor's own skin, are tucked under
// it: two skins in one place showed the receiver's over the donor's necklace, and dropping those triangles instead
// opened holes where the donor's skin ends at a collar, Helena under Ada EX1's), rebuilt for the donor (positions
// requantized, bone indices by id). Per new mesh: the
// receiver material it came from. `top` > 0: the triangles below that height instead (a head's neck base). Empty when a used bone is missing in the donor or a vertex leaves its box.
inline bool neck_meshes(const Model &src, const Model &donor, const std::set<uint32_t> &skin, double cut, double radius,
                        std::vector<NewMesh> &out, std::vector<uint32_t> &fromMaterial, const std::vector<Vec3> &cover = {},
                        double reachOf = 1.2, double top = 0) {
    auto covered = [&](const Vec3 &p) {
        for (const Vec3 &q : cover)
            if ((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y) + (p.z - q.z) * (p.z - q.z) < reachOf * reachOf)
                return true;
        return false;
    };
    std::map<uint8_t, uint8_t> toDonor;
    for (size_t i = 0; i < donor.boneIds.size(); i++)
        toDonor[donor.boneIds[i]] = (uint8_t)i;
    if (!toDonor.count(2))
        return false;
    for (uint32_t i = 0; i < src.meshes; i++) {
        size_t o = src.row(i);
        uint32_t word = rd<uint32_t>(src.d, o + 4), stride = src.d[o + 10], off = rd<uint32_t>(src.d, o + 16);
        uint32_t fmt = rd<uint32_t>(src.d, o + 20), first = rd<uint32_t>(src.d, o + 24), n = rd<uint32_t>(src.d, o + 28);
        uint32_t material = (word >> 12) & 0xfff;
        if (rd<uint16_t>(src.d, o) != kDrawn || !((word >> 24) & 1) || !skin_format(fmt) || !skin.count(material))
            continue;
        auto vertex = [&](uint16_t k) { return src.vb + off + (size_t)k * stride; };
        std::vector<uint16_t> keep;
        for (uint32_t t = 0; t + 2 < n; t += 3) {
            bool inside = true;
            for (int c = 0; c < 3 && inside; c++) {
                Vec3 p = src.position(vertex(rd<uint16_t>(src.d, src.ib + (first + t + c) * 2)));
                inside = (top > 0 ? p.y <= top : p.y >= cut) && axis_r(p) < radius;
            }
            if (inside)
                for (int c = 0; c < 3; c++)
                    keep.push_back(rd<uint16_t>(src.d, src.ib + (first + t + c) * 2));
        }
        if (keep.empty())
            continue;
        std::vector<uint16_t> order(keep);
        std::sort(order.begin(), order.end());
        order.erase(std::unique(order.begin(), order.end()), order.end());
        NewMesh mesh;
        std::set<uint8_t> used; // receiver bone indices with weight
        for (uint16_t k : order) {
            std::vector<uint8_t> v(src.d.begin() + vertex(k), src.d.begin() + vertex(k) + stride);
            Vec3 p = src.position(vertex(k));
            if (covered(p)) { // under the donor's skin: tucked in toward the axis, so the donor's skin (and a stocking
                double r = axis_r(p); // painted on it) is drawn over the neck's ragged lower edge
                if (r > kTuck) {
                    double f = (r - kTuck) / r;
                    p = {kAxisX + (p.x - kAxisX) * f, p.y, kAxisZ + (p.z - kAxisZ) * f};
                }
            }
            const double xyz[3] = {p.x, p.y, p.z};
            for (int a = 0; a < 3; a++) {
                double q = std::nearbyint((xyz[a] - donor.lo[a]) / donor.scale);
                if (q < -0x8000 || q > 0x7fff)
                    return false;
                wr<uint16_t>(v, a * 2, (uint16_t)(int16_t)q);
            }
            double w[4] = {rd<uint16_t>(v, 6) / 32767.0, half(rd<uint16_t>(v, 24)), half(rd<uint16_t>(v, 26)), 0};
            w[3] = 1 - w[0] - w[1] - w[2];
            for (int j = 0; j < 4; j++) {
                uint8_t b = v[16 + j];
                uint8_t id = b < src.boneIds.size() ? src.boneIds[b] : 255;
                if (w[j] > 0.001) {
                    if (!toDonor.count(id))
                        return false;
                    used.insert(b);
                }
                v[16 + j] = toDonor.count(id) ? toDonor[id] : toDonor[2]; // weightless slots: any bone the donor has
            }
            mesh.verts.insert(mesh.verts.end(), v.begin(), v.end());
        }
        std::map<uint32_t, std::vector<uint8_t>> sourceBoxes;
        for (auto &b : src.boxes_of(i))
            sourceBoxes[rd<uint32_t>(b, 0)] = b;
        std::vector<std::pair<uint8_t, uint8_t>> byDonor; // (donor index, receiver index)
        for (uint8_t b : used) {
            if (!sourceBoxes.count(b))
                return false;
            byDonor.emplace_back(toDonor[src.boneIds[b]], b);
        }
        std::sort(byDonor.begin(), byDonor.end());
        for (auto &pr : byDonor) {
            std::vector<uint8_t> box = sourceBoxes[pr.second];
            wr<uint32_t>(box, 0, pr.first);
            mesh.boxes.push_back(box);
        }
        for (uint16_t k : keep)
            mesh.indices.push_back((uint16_t)(std::lower_bound(order.begin(), order.end(), k) - order.begin()));
        mesh.row.assign(src.d.begin() + o, src.d.begin() + o + kRow);
        out.push_back(std::move(mesh));
        fromMaterial.push_back(material);
    }
    return !out.empty();
}

struct Graft {
    std::vector<uint8_t> model;                    // the donor model with the neck
    std::map<std::string, std::vector<uint8_t>> mrls; // each donor MRL with the neck material(s)
    std::set<uint32_t> keep;                       // skin materials of the result: the neck's and the donor's own
    std::set<uint32_t> grafted;                    // the neck's
    std::set<std::string> textures;                // the neck's, lower case
    size_t triangles = 0;
};
// The receiver body's neck skin grafted into the donor body. `donorMrls`: name -> MRL of every body material set;
// `skinMrl`: the one naming the donor's skin (its body archive's base). `top` > 0: `recv` is the donor's own head and its
// neck base up to that height is taken as it is (the same skin the body's skin was made to meet: nothing is tucked).
inline bool graft(const Model &donor, const std::map<std::string, Mrl> &donorMrls, const Mrl &skinMrl, const Model &recv, const Mrl &recvMrl,
                  double cut, Graft &out, double radius = 8.5, double top = 0) {
    std::set<uint32_t> skin;
    for (uint32_t i = 0; i < recv.materials; i++) {
        int m = recvMrl.find(recv.material_hash(i));
        std::string map = m >= 0 ? recvMrl.main_map((uint32_t)m) : "";
        if (top > 0 ? map.find("face") != std::string::npos : map.find("skin") != std::string::npos || map.find("_00body_bm") != std::string::npos) // Helena Usa/Asia: pl0100_00body_BM
            skin.insert(i);
    }
    std::set<uint32_t> donorSkin; // by color map name, as `keep` below
    for (uint32_t i = 0; i < donor.materials; i++) {
        int m = skinMrl.find(donor.material_hash(i));
        std::string map = m >= 0 ? skinMrl.main_map((uint32_t)m) : "";
        for (const char *w : {"skin", "_arm", "_hand"})
            if (map.find(w) != std::string::npos)
                donorSkin.insert(i);
    }
    std::vector<Vec3> cover;
    for (const auto &kv : donor.vertices(&donorSkin)) {
        Vec3 p = donor.position(kv.first);
        if (top <= 0 && p.y >= cut - 2 && axis_r(p) < radius + 2)
            cover.push_back(p);
    }
    std::vector<NewMesh> meshes;
    std::vector<uint32_t> from;
    if (!neck_meshes(recv, donor, skin, cut, radius, meshes, from, cover, 1.2, top))
        return false;
    std::vector<uint32_t> used(from);
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    std::map<uint32_t, uint32_t> index, hash;
    std::vector<uint32_t> newHashes;
    for (uint32_t m : used) {
        char name[32];
        snprintf(name, sizeof name, "wardrobe_neck_%08x", recv.material_hash(m));
        hash[m] = crc32(name);
        index[m] = donor.materials + (uint32_t)newHashes.size();
        newHashes.push_back(hash[m]);
        for (std::string t : recvMrl.material_textures((uint32_t)std::max(0, recvMrl.find(recv.material_hash(m))))) {
            for (char &c : t)
                c = (char)tolower((unsigned char)c);
            out.textures.insert(t);
        }
        out.grafted.insert(index[m]);
    }
    for (size_t k = 0; k < meshes.size(); k++) {
        uint32_t word = rd<uint32_t>(meshes[k].row, 4);
        wr<uint32_t>(meshes[k].row, 4, 0xffu << 24 | index[from[k]] << 12 | (word & 0xfff)); // every LOD
        out.triangles += meshes[k].indices.size() / 3;
    }
    out.model = build(donor, newHashes, meshes);
    for (const auto &kv : donorMrls) {
        Mrl cur = kv.second;
        for (uint32_t m : used) {
            int at = recvMrl.find(recv.material_hash(m));
            if (at < 0)
                return false;
            Mrl next;
            if (!next.parse(add_material(cur, recvMrl, (uint32_t)at, hash[m])))
                return false;
            cur = next;
        }
        out.mrls[kv.first] = cur.d;
    }
    out.keep = out.grafted; // and the donor's own skin: the collar push leaves it alone
    out.keep.insert(donorSkin.begin(), donorSkin.end());
    return true;
}

// ---- collar ----
static const int kSectors = 32;
static const double kPi = 3.14159265358979323846; // math.pi (M_PI is not in strict MinGW)
inline std::pair<int, int> bin_of(const Vec3 &p) {
    double a = std::atan2(p.x - kAxisX, p.z - kAxisZ);
    int s = (int)((a + kPi) / (2 * kPi) * kSectors) % kSectors;
    return {s, (int)std::floor(p.y)};
}
// `model` with everything but the `keep` materials pushed away from the neck axis where `neck` (points) comes within
// `margin`: per direction and 1-unit height, clothing within `layer` of the innermost surface moves out by the shortfall
// (spread to ±1 direction, ±2 heights); anything further out stays. Returns the largest move.
inline double clear_collar(std::vector<uint8_t> &model, const std::vector<Vec3> &neck, const std::set<uint32_t> &keep, double margin = 0.8,
                           double yLo = 138.0, double yHi = 156.0, double reach = 12.0, double layer = 1.5) {
    Model m;
    if (!m.parse(model))
        return 0;
    std::map<std::pair<int, int>, double> need, inner, push;
    for (const Vec3 &p : neck)
        if (p.y >= yLo && p.y <= yHi && axis_r(p) < reach) {
            double &v = need[bin_of(p)];
            v = std::max(v, axis_r(p) + margin);
        }
    std::vector<std::pair<size_t, Vec3>> cloth;
    for (const auto &kv : m.vertices()) {
        if (keep.count(kv.second))
            continue;
        Vec3 p = m.position(kv.first);
        if (p.y < yLo || p.y > yHi || axis_r(p) >= reach)
            continue;
        cloth.emplace_back(kv.first, p);
        auto b = bin_of(p);
        auto hit = inner.find(b);
        inner[b] = hit == inner.end() ? axis_r(p) : std::min(hit->second, axis_r(p));
    }
    for (const auto &kv : inner) {
        double best = 0;
        for (int ds = -1; ds <= 1; ds++)
            for (int dy = -2; dy <= 2; dy++) {
                std::pair<int, int> b{(kv.first.first + ds + kSectors) % kSectors, kv.first.second + dy};
                auto n = need.find(b);
                auto i = inner.find(b);
                if (n != need.end() && i != inner.end())
                    best = std::max(best, n->second - i->second);
            }
        push[kv.first] = best;
    }
    double moved = 0;
    for (const auto &c : cloth) {
        auto b = bin_of(c.second);
        double delta = push[b], r = axis_r(c.second);
        if (delta <= 0 || r - inner[b] > layer || r <= 0)
            continue;
        double f = (r + delta) / r;
        double xz[2] = {kAxisX + (c.second.x - kAxisX) * f, kAxisZ + (c.second.z - kAxisZ) * f};
        for (int k = 0; k < 2; k++) {
            int a = k ? 2 : 0;
            double q = std::nearbyint((xz[k] - m.lo[a]) / m.scale);
            if (q < -0x8000 || q > 0x7fff)
                return -1;
            wr<uint16_t>(model, c.first + a * 2, (uint16_t)(int16_t)q);
        }
        moved = std::max(moved, delta);
    }
    return moved;
}

// A head's skin materials: any color map with "face" in its name (Helena Usa's chest plate is face skin too).
inline std::set<uint32_t> face_materials(const Model &head, const Mrl &headMrl) {
    std::set<uint32_t> face;
    for (uint32_t i = 0; i < head.materials; i++) {
        int m = headMrl.find(head.material_hash(i));
        if (m < 0)
            continue;
        for (std::string t : headMrl.material_textures((uint32_t)m)) { // any color map of the face
            for (char &c : t)
                c = (char)tolower((unsigned char)c);
            std::string name = t.substr(t.rfind('\\') + 1);
            if (t.size() > 3 && t.compare(t.size() - 3, 3, "_bm") == 0 && name.find("face") != std::string::npos)
                face.insert(i);
        }
    }
    return face;
}
// Bind-pose points of the receiver's neck: its head's face skin and the grafted materials of the body.
inline std::vector<Vec3> neck_points(const Model &head, const Mrl &headMrl, const Model &body, const std::set<uint32_t> &grafted) {
    std::set<uint32_t> face = face_materials(head, headMrl);
    std::vector<Vec3> out;
    for (const auto &kv : head.vertices(&face))
        out.push_back(head.position(kv.first));
    for (const auto &kv : body.vertices(&grafted))
        out.push_back(body.position(kv.first));
    return out;
}

// `model`'s `mats` vertices pulled in under `cover` (the body's skin): per direction (±1 sector) and 1-unit height
// where the cover has points, a vertex less than `margin` inside the cover's innermost point moves in to that depth.
// The receiver's head reaches down onto the chest (Helena Usa's), over the donor's skin and necklace; tucked, the
// donor's skin shows there. Nothing is taken away: a head bends and turns over the body, and a triangle left out
// opened a hole in the neck (Helena under Ada EX1, and under Sherry Monitor). `cover` must be the body's surface,
// not only its vertices (Model::surface: a big triangle has none where the chest plate's tip lay over it).
// `fade`: within how many units over the cover's edge the pull runs out. Returns the vertices moved, -1 when one leaves the model box.
// `below`: only vertices lower than that are tucked. The jaw and what is above the neck never move (above_neck): under a
// collar or a headset they went to its innermost surface (Helena Usa <- Hound Wolf Sheva: the chin open from below;
// <- Business Miniskirt: holes at the ears). The back of the neck beside the jaw still goes under a scarf.
static const double kJawY = 146, kJawZ = 0; // every chin of Helena, Sherry and Ada starts at y 147, in front of the neck axis
static const double kNapeY = 151;           // ears and skull from here
static const int kTuckFade = 4; // how far over a collar's edge a neck tucked under it runs back out to its own width: at once it was a ledge (Ada in a low collar)
struct Neck {
    double jaw = kJawY, nape = kNapeY;
};
static const Neck kMansNeck{155.5, 161}; // the four men's chins start at y 156, their ears at 161
inline bool above_neck(const Vec3 &p, const Neck &n = {}) { return p.y >= n.nape || (p.y >= n.jaw && p.z > kJawZ); }
// `m`: the model before; `at`: the vertices; `held` gets those at the cover's own height, moved or inside it already.
inline int tuck_points(std::vector<uint8_t> &model, const Model &m, const std::set<size_t> &at, const std::vector<Vec3> &cover, double margin,
                       double below, const Neck &neck, int fade, std::set<size_t> *held = nullptr) {
    double low = 1e9, high = -1e9; // what the vertices look at of the cover
    for (const size_t v : at) {
        const Vec3 p = m.position(v);
        if (p.y < below && !above_neck(p, neck))
            low = std::min(low, std::floor(p.y) - fade), high = std::max(high, std::floor(p.y) + 1);
    }
    std::map<std::pair<int, int>, double> inside;
    for (const Vec3 &p : cover) {
        if (p.y < low || p.y >= high)
            continue;
        const double r = axis_r(p);
        const auto at = inside.emplace(bin_of(p), r);
        at.first->second = std::min(at.first->second, r);
    }
    int moved = 0;
    for (const size_t v : at) {
        Vec3 p = m.position(v);
        if (p.y >= below || above_neck(p, neck))
            continue;
        auto b = bin_of(p);
        double inner = -1;
        int over = 0; // how many units the cover ends below
        for (; over <= fade && inner < 0; over++)
            for (int ds = -1; ds <= 1; ds++) {
                auto hit = inside.find({(b.first + ds + kSectors) % kSectors, b.second - over});
                if (hit != inside.end())
                    inner = inner < 0 ? hit->second : std::min(inner, hit->second);
            }
        if (held && inner >= 0 && over == 1)
            held->insert(v);
        double r = axis_r(p), want = inner - margin;
        if (inner < 0 || r <= want || want <= 0)
            continue;
        if (--over > 0) {
            const double t = std::min(1.0, (over - 1 + p.y - b.second) / fade);
            want += (r - want) * t * t * (3 - 2 * t);
        }
        double f = want / r, xz[2] = {kAxisX + (p.x - kAxisX) * f, kAxisZ + (p.z - kAxisZ) * f};
        for (int k = 0; k < 2; k++) {
            int a = k ? 2 : 0;
            double q = std::nearbyint((xz[k] - m.lo[a]) / m.scale);
            if (q < -0x8000 || q > 0x7fff)
                return -1;
            wr<uint16_t>(model, v + a * 2, (uint16_t)(int16_t)q);
        }
        moved++;
    }
    return moved;
}
inline int tuck_under(std::vector<uint8_t> &model, const std::set<uint32_t> &mats, const std::vector<Vec3> &cover, double margin = 1.0,
                      double below = 1e9, const Neck &neck = {}, int fade = 0) {
    Model m;
    if (!m.parse(model))
        return -1;
    std::set<size_t> at;
    for (const auto &kv : m.vertices(&mats))
        at.insert(kv.first);
    return tuck_points(model, m, at, cover, margin, below, neck, fade);
}
// Where a vertex names its bones, by its format: the first byte and how many (one: the low byte of a u16); {0, 0}: not known.
inline std::pair<int, int> bones_at(uint32_t format) {
    return skin_format(format) ? std::make_pair(16, 4) : format == 0xcb68015 ? std::make_pair(8, 4) : format == 0xa320c016 ? std::make_pair(8, 8)
           : format == 0xbb424024 ? std::make_pair(16, 8) : format == 0xa8fab018 || format == 0xb0983013 ? std::make_pair(6, 1) : std::make_pair(0, 0);
}
static const uint8_t kSwings = 100;    // bones from this id on are moved by a chain, not by the motions
static const double kHairMargin = 0.6; // how far inside the clothes the hair goes
static const double kHairDeeper = 0.35, kHairDeepFrom = 146; // and how much further for each unit below that: the neck it hangs on bends against the back of a coat
static const int kHairFade = 6;        // over how much height above them it runs back out
// The hair (`mats`) under a scarf or collar (`cover`): inside it, running out again above, its shadow with it. The strands
// that end in there no longer swing (they whipped back out through the cloth): what their bones moved goes with the
// bone those hang on. Returns the vertices moved, -1 when one leaves the model box or the model does not read.
inline int tuck_hair(std::vector<uint8_t> &model, const std::set<uint32_t> &mats, std::vector<Vec3> cover) {
    Model m;
    Bones b;
    if (!m.parse(model) || !read_bones(model, b))
        return -1;
    cover.erase(std::remove_if(cover.begin(), cover.end(), [](const Vec3 &p) { return p.y >= kNapeY; }), cover.end()); // a hat, a hair ornament
    for (Vec3 &p : cover) {
        const double r = axis_r(p), f = std::max(0.0, r - kHairDeeper * std::max(0.0, kHairDeepFrom - p.y)) / std::max(r, 1e-9);
        p.x = kAxisX + (p.x - kAxisX) * f, p.z = kAxisZ + (p.z - kAxisZ) * f;
    }
    std::set<size_t> at, held;
    std::map<size_t, uint32_t> format; // every vertex
    for (uint32_t i = 0; i < m.meshes; i++) {
        const size_t o = m.row(i);
        const bool hair = mats.count((rd<uint32_t>(model, o + 4) >> 12) & 0xfff) || (rd<uint16_t>(model, o) != kDrawn && model[o + 7] == 0xff);
        for (uint32_t k = rd<uint32_t>(model, o + 24), end = k + rd<uint32_t>(model, o + 28); k < end; k++) {
            const size_t v = m.vb + rd<uint32_t>(model, o + 16) + (size_t)rd<uint16_t>(model, m.ib + k * 2) * model[o + 10];
            format[v] = rd<uint32_t>(model, o + 20);
            if (hair)
                at.insert(v);
        }
    }
    const int moved = tuck_points(model, m, at, cover, kHairMargin, 1e9, {1e9, 1e9}, kHairFade, &held);
    if (moved < 0)
        return -1;
    std::map<uint8_t, uint8_t> still; // a swinging bone -> the first one up from it that does not swing
    for (size_t v : held)
        for (auto w = bones_at(format[v]); w.second > 0; w.first++, w.second--) {
            std::vector<uint8_t> up;
            uint8_t k = model[v + w.first];
            for (; k < b.n && b.id[k] >= kSwings && up.size() < b.n; k = b.parent[k])
                up.push_back(k);
            for (uint8_t s : up)
                if (k < b.n)
                    still[s] = k;
        }
    for (const auto &kv : format)
        for (auto w = bones_at(kv.second); w.second > 0; w.first++, w.second--) {
            const auto to = still.find(model[kv.first + w.first]);
            if (to != still.end())
                model[kv.first + w.first] = to->second;
        }
    return moved;
}

static const double kHemY = 139; // a head whose skin ends above is a neck (Sherry, Ada); Helena's reaches onto the chest
// The open lower edge of `mats` (the neck's hem) laid just under `skin` (the body's), past the edge of the body's neck
// opening: a hem that ends inside a wider opening, or above it, leaves a hole there. Only where the body has skin within
// `reach`. Returns the vertices moved, -1 when one leaves the model box.
inline int close_hem(std::vector<uint8_t> &model, const std::set<uint32_t> &mats, const std::vector<Vec3> &skin, double past = 0.8,
                     double under = 0.6, double reach = 3.0) {
    Model m;
    if (!m.parse(model))
        return -1;
    typedef std::array<uint16_t, 3> Key; // by position: a texture seam is no open edge
    auto key = [&](size_t at) { return Key{rd<uint16_t>(m.d, at), rd<uint16_t>(m.d, at + 2), rd<uint16_t>(m.d, at + 4)}; };
    std::map<std::pair<Key, Key>, int> edges;
    for (uint32_t i = 0; i < m.meshes; i++) {
        size_t o = m.row(i);
        uint32_t word = rd<uint32_t>(m.d, o + 4);
        if (!mats.count((word >> 12) & 0xfff) || !((word >> 24) & 1) || rd<uint16_t>(m.d, o) != kDrawn)
            continue;
        uint32_t stride = m.d[o + 10], off = rd<uint32_t>(m.d, o + 16), first = rd<uint32_t>(m.d, o + 24), n = rd<uint32_t>(m.d, o + 28);
        for (uint32_t t = 0; t + 2 < n; t += 3) {
            Key c[3];
            for (int k = 0; k < 3; k++)
                c[k] = key(m.vb + off + (size_t)rd<uint16_t>(m.d, m.ib + (first + t + k) * 2) * stride);
            for (int k = 0; k < 3; k++)
                if (c[k] != c[(k + 1) % 3])
                    edges[std::minmax(c[k], c[(k + 1) % 3])]++;
        }
    }
    std::set<Key> open;
    for (const auto &e : edges)
        if (e.second == 1)
            open.insert(e.first.first), open.insert(e.first.second);
    struct Around {
        double a, r, y; // direction, radius, height
    };
    std::vector<Around> around;
    for (const Vec3 &s : skin)
        if (s.y > kHemY - 4 && s.y < kNapeY && axis_r(s) < 16)
            around.push_back({std::atan2(s.x - kAxisX, s.z - kAxisZ), axis_r(s), s.y});
    int moved = 0;
    for (const auto &kv : m.vertices(&mats)) {
        Vec3 p = m.position(kv.first);
        if (p.y < kHemY || above_neck(p) || !open.count(key(kv.first)))
            continue;
        double a = std::atan2(p.x - kAxisX, p.z - kAxisZ), r = axis_r(p), edge = 1e9;
        std::vector<std::pair<double, double>> ray; // the skin in this direction: radius, height
        for (const Around &s : around) {
            double d = std::fabs(s.a - a); // both within one turn
            if (std::min(d, 2 * kPi - d) < kPi / 32)
                ray.emplace_back(s.r, s.y), edge = std::min(edge, s.r);
        }
        double want = std::max(edge + past, r), y = -1e9;
        for (const auto &s : ray)
            if (std::fabs(s.first - want) < 0.4)
                y = std::max(y, s.second);
        if (y < 0 || std::hypot(want - r, y - under - p.y) > reach)
            continue;
        double to[3] = {kAxisX + std::sin(a) * want, y - under, kAxisZ + std::cos(a) * want};
        for (int k = 0; k < 3; k++) {
            double q = std::nearbyint((to[k] - m.lo[k]) / m.scale);
            if (q < -0x8000 || q > 0x7fff)
                return -1;
            wr<uint16_t>(model, kv.first + k * 2, (uint16_t)(int16_t)q);
        }
        moved++;
    }
    return moved;
}

} // namespace outfit

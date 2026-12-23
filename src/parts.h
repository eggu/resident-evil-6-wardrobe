// Pure rules of the composed archives (no Windows calls): tests/test_parts.cpp and tools/parts_host.cpp run them on the
// host. part_key names the garment of a color map (pl0520_23_pants_BM and its damaged pl0520_73_pants_d1_BM are both
// "pants"; tools/re6_parts.py names whole-map parts with it), costume_archives lists the files a costume loads, and an
// archive's painted textures (dxt.h) are packed again into a cache file named after everything that went into it.
#pragma once
#include <cctype>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "arc.h"
#include "costumes.h"
#include "dxt.h"
#include "outfit.h"
#include "stocking_paint.h"

// ---- Grouping ----
// The part of a texture path: a lower-case key ("pants", "hair", "dress_under"), or empty when it is not a costume's
// color map. Only plNNNN textures count; effects, common pl_/BH_/tx textures, other characters' (em) maps, the FS
// lighting spheres and the ear light maps are not garments.
inline std::string part_key(const std::string &path) {
    std::string low = lower(path);
    if (low.compare(0, 7, "effect\\") == 0)
        return {};
    size_t slash = low.rfind('\\');
    std::string base = slash == std::string::npos ? low : low.substr(slash + 1);
    if (base.size() < 9 || base.compare(base.size() - 3, 3, "_bm") || base.compare(0, 2, "pl"))
        return {};
    for (int i = 2; i < 6; i++)
        if (!isdigit((unsigned char)base[i]))
            return {};
    std::string s = base.substr(6, base.size() - 9);
    size_t i = 0;
    while (i < s.size() && s[i] == '_')
        i++;
    while (i < s.size() && isdigit((unsigned char)s[i]))
        i++;
    while (i < s.size() && s[i] == '_')
        i++;
    s = s.substr(i);
    for (bool cut = true; cut;) { // "_d1" (damaged sets) and "_01" (a second sheet) belong to the same part
        cut = false;
        size_t u = s.rfind('_');
        if (u != std::string::npos && u + 1 < s.size()) {
            size_t d = s[u + 1] == 'd' ? u + 2 : u + 1;
            bool digits = d < s.size();
            for (size_t k = d; k < s.size(); k++)
                digits = digits && isdigit((unsigned char)s[k]);
            if (digits)
                s.resize(u), cut = true;
        }
    }
    if (s == "eye" || s == "eye_s")
        s = "eyes";
    auto ends = [&](const char *tail) { return ends_with_nocase(s, tail); };
    if (s.empty() || ends("fs") || ends("fs2") || ends("earlight"))
        return {};
    return s;
}
// "dress_under" -> "Dress under"; the INI and the panel use this name.
inline std::string part_label(const std::string &key) {
    std::string out = key;
    for (char &c : out)
        c = c == '_' ? ' ' : c;
    if (!out.empty())
        out[0] = (char)toupper((unsigned char)out[0]);
    return out;
}
inline std::string part_from_label(const std::string &label) {
    std::string out = lower(label);
    for (char &c : out)
        c = c == ' ' ? '_' : c;
    return out;
}

// ---- The archives of a costume (lower-case file names) ----
// The game's texture set table (BH6.exe 0x1737df8, read by 0x54e840): character, costume, the costume digit of the set
// it uses (uPlTex%02d%d0_n) and a bit per set n. Costumes that are not listed have no texture set. A costume whose row
// names another costume's digit borrows that set (Sherry Monitor and Snow use 0500: the shared head's face and hair).
struct TextureSetRow {
    uint8_t character, costume, set, mask;
};
static const TextureSetRow kTextureSetRows[] = {
    {0, 0, 0, 0x0f}, {0, 1, 1, 0x0f}, {1, 0, 0, 0x0f}, {1, 1, 1, 0x0f}, {1, 2, 0, 0x0e}, {2, 0, 0, 0x0f}, {2, 1, 0, 0x08},
    {3, 0, 0, 0x0f}, {3, 1, 0, 0x08}, {4, 0, 0, 0x0f}, {4, 1, 0, 0x08}, {4, 2, 2, 0x0f}, {4, 3, 0, 0x0e}, {5, 0, 0, 0x0f},
    {5, 1, 0, 0x08}, {5, 2, 2, 0x0f}, {5, 3, 0, 0x0e}, {6, 0, 0, 0x0f}, {6, 2, 0, 0x08},
};
struct CostumeArchive {
    std::string file;
    bool borrowed; // another costume's texture set
};
// The body, its head, accessory head and hand archives, and the texture sets the table gives. Files that do not exist
// are skipped by the caller.
inline std::vector<CostumeArchive> costume_archives(int character, uint8_t costume) {
    std::vector<CostumeArchive> out;
    const CostumeInfo *info = find_costume(character, costume);
    if (!info)
        return out;
    char cc[4];
    snprintf(cc, sizeof cc, "%02d", character);
    std::string tail = lower(std::string(kCharacterInfo[character].name) + info->suffix) + ".arc";
    for (const char *part : {"", "head", "achead", "handleft", "handright"})
        out.push_back(CostumeArchive{"upl" + std::string(cc) + part + tail, false});
    for (const TextureSetRow &r : kTextureSetRows)
        if (r.character == character && r.costume == costume)
            for (int n = 0; n < 4; n++)
                if (r.mask >> n & 1)
                    out.push_back(CostumeArchive{"upltex" + std::string(cc) + std::to_string(r.set) + "0_" + std::to_string(n) + ".arc", r.set != costume});
    return out;
}
// A borrowed set is dressed on another costume's body: only its head parts are this costume's.
inline bool head_part(const std::string &key) {
    return key == "face" || key == "hair" || key == "eyes" || key == "eyelash" || key == "eyecov";
}
// Whether a costume paints a texture of one of its archives: always in its own, only head maps in a borrowed set
// (the owner's colors win on the rest: parts.cpp asks owners first).
inline bool archive_paints(const CostumeArchive &a, const std::string &texture) { return !a.borrowed || head_part(part_key(texture)); }
// The costumes that may paint a texture of `file`, as indices into `costumes` (character, costume): those whose own
// archive it is first, then those borrowing it (a shared texture set) for its head maps. The first with a paint wins.
inline std::vector<size_t> paint_order(const std::string &file, const std::string &texture, const std::vector<std::pair<int, uint8_t>> &costumes) {
    std::vector<size_t> out;
    for (int borrowedPass = 0; borrowedPass < 2; borrowedPass++)
        for (size_t i = 0; i < costumes.size(); i++)
            for (const CostumeArchive &a : costume_archives(costumes[i].first, costumes[i].second))
                if (a.file == file && a.borrowed == (borrowedPass == 1) && archive_paints(a, texture))
                    out.push_back(i);
    return out;
}

// ---- Composing an archive ----
// What one texture gets: a tint (multiplier per channel, 1 = none) and the part layers over it, in order; `key` names
// all of it for the cache.
// A leg texture also gets the costume's stockings (stockings.h) over all of it: `legs` reads its coordinate map when the
// texture is painted (a plan only names its paints: most are then found in the cache, and the map is large).
struct TexturePaint {
    bool tinted = false;
    float tint[3] = {1, 1, 1};
    std::vector<PaintLayer> layers;
    std::function<bool(LegCoords &, LegCoords &)> legs; // the coordinate map and the crotch map (left empty: none)
    std::shared_ptr<const StockingJob> stocking;
    std::shared_ptr<const StockingBodyJob> body; // a body map's, read by `bodyMap` (after the legs' on a map with both)
    std::function<bool(LegCoords &)> bodyMap;
    StockingMap map = StockingMap::Color; // a specular map: the stocking's gloss; a normal map: its relief
    std::string key;
    std::set<std::string> hide; // a model entry: the color maps whose meshes are hidden (outfit::hide_meshes)
    size_t hideMrl = 0;         // with the MRL entry of the same path beside it
    std::shared_ptr<const std::vector<uint8_t>> mrl; // or, that one a stub (a costume with texture sets), a set's MRL
    bool any() const { return tinted || !layers.empty() || (legs && stocking) || (bodyMap && body) || !hide.empty(); }
};
// The color maps (lower-case file names) of the parts hidden (a part with Hide=1, hidden in its state).
inline std::set<std::string> hidden_maps(const std::vector<PartDef> &defs, const std::vector<PartState> &states) {
    std::set<std::string> out;
    for (size_t i = 0; i < defs.size() && i < states.size(); i++)
        if (defs[i].hideable && states[i].hidden)
            for (const PartTexture &t : defs[i].textures)
                out.insert(lower(t.path.substr(t.path.find_last_of('\\') + 1)));
    return out;
}
// The plan's entries for hidden maps: each player model (not the effect models) with its MRL beside it (the same path) gets them. A stub MRL (a
// costume with texture sets keeps its materials there) takes `setMrl`, one of its own sets' MRLs (the same materials).
inline void hide_plan(const std::vector<ArcEntry> &entries, const std::set<std::string> &maps, std::map<size_t, TexturePaint> &plan,
                      std::shared_ptr<const std::vector<uint8_t>> setMrl = nullptr) {
    if (maps.empty())
        return;
    std::string key = "hide";
    for (const std::string &m : maps)
        key += ":" + m;
    for (size_t i = 0; i < entries.size(); i++)
        for (size_t j = 0; entries[i].type == kModelType && entries[i].path.find("\\model\\pl") != std::string::npos && j < entries.size(); j++)
            if (entries[j].type == outfit::kMrlType && lower(entries[j].path) == lower(entries[i].path)) {
                TexturePaint &p = plan[i];
                p.hide = maps, p.hideMrl = j, p.key = key;
                p.mrl = entries[j].size <= 0x20 ? setMrl : nullptr;
                break;
            }
}
// Paints a TEX file as `p` says: the part layers and the tint (dxt.h), then the stockings over the skin as it now looks.
// False when it is not a DXT1/DXT5 texture or the coordinate map does not read.
inline bool paint_texture(std::vector<uint8_t> &file, const TexturePaint &p) {
    if (!paint_tex(file, p.tinted ? p.tint : nullptr, p.layers))
        return false;
    std::vector<uint8_t> legs; // the texels the legs painted, when a body map follows on this texture
    bool both = p.legs && p.stocking && p.bodyMap && p.body;
    if (p.legs && p.stocking) {
        LegCoords coords, crotch;
        if (!p.legs(coords, crotch) || !stocking_tex(file, coords, *p.stocking, p.map, crotch.raw.empty() ? nullptr : &crotch, both ? &legs : nullptr))
            return false;
    }
    if (p.bodyMap && p.body) { // read after the legs' map is let go: one map in memory at a time
        LegCoords coords;
        if (!p.bodyMap(coords) || !stocking_body_tex(file, coords, *p.body, p.map, both ? &legs : nullptr))
            return false;
    }
    return true;
}
// One planned entry made: a model with meshes hidden, else a painted texture. False when it does not read.
template <typename Unpack>
inline bool make_entry(const std::vector<ArcEntry> &entries, size_t at, const TexturePaint &p, Unpack unpack, std::vector<uint8_t> &out) {
    if (p.hide.empty())
        return unpack(entries[at], out) && paint_texture(out, p);
    std::vector<uint8_t> mrl;
    if (!unpack(entries[at], out) || (p.mrl ? (mrl = *p.mrl, false) : !unpack(entries[p.hideMrl], mrl)))
        return false;
    outfit::hide_meshes(out, mrl, p.hide); // a model it does not read stays as it is
    return true;
}
// The painted textures of a plan (entry index -> paint), packed again (stored zlib). `unpack(entry, out)` gets an
// entry unpacked. False when one cannot be read or is not a DXT1/DXT5 texture: the archive is then served as it is.
template <typename Unpack>
inline bool recolor_entries(const std::vector<ArcEntry> &entries, const std::map<size_t, TexturePaint> &plan, Unpack unpack,
                             std::map<size_t, ArcReplacement> &out) {
    std::vector<uint8_t> tex;
    for (const auto &p : plan) {
        if (!make_entry(entries, p.first, p.second, unpack, tex))
            return false;
        out[p.first] = ArcReplacement{zlib_stored(tex.data(), tex.size()), tex.size()};
    }
    return true;
}
// A cache file name for an archive composed from `source` (its identity: path, size and time) with this plan. The
// same inputs give the same name, so a look chosen again is served from the cache.
inline std::string cache_name(const std::string &file, const std::string &source, const std::map<size_t, TexturePaint> &plan) {
    uint32_t h = 2166136261u;
    auto mix = [&](const std::string &s) {
        for (unsigned char c : s)
            h = (h ^ c) * 16777619u;
    };
    mix(lower(source));
    for (const auto &p : plan)
        mix(std::to_string(p.first) + "=" + p.second.key + ";");
    char hex[16];
    snprintf(hex, sizeof hex, "%08x", h);
    std::string stem = file.size() > 4 ? file.substr(0, file.size() - 4) : file;
    return stem + "." + hex + ".arc";
}

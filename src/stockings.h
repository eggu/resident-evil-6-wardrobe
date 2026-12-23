// Stockings over the legs' skin (RE5 Wardrobe's stocking generator): the skin color map's texels on the legs take a
// fabric (a library material, or plain), a pattern over it, and for a thigh-high a band (plain, or a library cut: lace,
// satin, garter straps and clasps, a bow), skin showing through by the denier. Only the color map changes: the costume
// keeps its own skin material and shaders. The leg's specular map (_MM, a gray level at a quarter of the color map's
// size) takes the stocking's gloss the same way, so satin, latex and nylon shine as they should, and its normal map
// (_NM) the relief of the knit, the pattern and the trims (RE5 relief_normals). Pure: tests/test_stockings.cpp.
//
// Data (Wardrobe\_parts\<Character>\<Costume>\stockings.ini, tools/re6_stockings.py):
//   [Legs] Hem=<height>                           the lowest garment edge above the legs: a thigh-high's top under it
//          Texel=<units>                          model units per texel along the legs (picks the library tile size)
//          Texture=<game path> <coordinate map> [<specular map path> [<normal map path> [<crotch map>]]]   per leg
//                                                 texture (stocking_lib.h LegCoords; "-" for a map it has not)
//          Foot=<height>                          a footless stocking's lower edge (only when the legs' maps hold the feet)
//          CrotchFront=<forward>,<up> CrotchBack=<back>,<up> CrotchSize, CrotchFrontSize, CrotchBackSize
//                                                 a crotchless pantyhose's openings from the crotch (RE5 stocking_mid.py)
// The panel's state, [Stockings] <Character>/<Costume> =
//   on|off r,g,b denier tights|thigh [top] [m=<material>] [p=<pattern>] [c=r,g,b] [cut=<cut>] [s=<scale>] [g=<gloss>]
//   [sx=<stretch>] [a=<angle>] [st=<strength>] [dp=<depth>] [t=r,g,b;r,g,b;r,g,b] [cv=<Key>:<value>,...] [footless]
//   [b=1|2 [L=<armhole or sleeve>] [n=<kind>,<value>[,<extra>...]] [B=<look>]] [hands [gl=<glove length>] [G=<look>]]
// (library names with '+' for their spaces; c the pattern's and the cut's color, the fabric's when left out; a and st
// the pattern turned (degrees) and stronger or weaker; t the band's, the garter straps' and the pieces' own colors;
// cv the cut's numbers where they differ from the library's: kCutNumbers).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
#include "costumes.h"
#include "dxt.h"
#include "part_data.h"
#include "stocking_body.h"
#include "stocking_lib.h"

// A crotchless pantyhose's openings (RE5 CrotchShape): the front one's middle (forward, up) from the crotch, the back
// one's (back, up), the overall size and each one's.
struct CrotchShape {
    float front[2] = {4.2f, 5.0f}, back[2] = {7.5f, 4.0f}, size = 1.2f, frontSize = 1, backSize = 1.08f;
};
// How far a point (|x|, y, z from the crotch) lies from the nearer opening, over the size (RE5 crotch_distance): each
// opening an ellipsoid, longer front to back and taller, narrower at the crotch; faster below it (not down the thighs).
inline float crotch_distance(float x, float y, float z, const CrotchShape &s) {
    const float narrowAt = 0.5f, rise = 5, longer = 1.3f, taller = 1.3f, steep = 0.9f;
    x /= narrowAt + (1 - narrowAt) * std::clamp(y / rise, 0.0f, 1.0f);
    auto sq = [](float v) { return v * v; };
    float front = std::sqrt(sq(x) + sq((y - s.front[1]) / taller) + sq((z - s.front[0]) / longer)) / s.frontSize;
    float rear = std::sqrt(sq(x) + sq((y - s.back[1]) / taller) + sq((z + s.back[0]) / longer)) / s.backSize;
    return (std::min(front, rear) + steep * std::max(-y, 0.0f)) / s.size;
}
struct StockingData {
    float hem = 0, texel = 0, foot = 0; // foot 0: the legs' maps have no feet
    float waist = 0; // a leg map that also holds the torso (Sherry Monitor's): where tights end (0: the map's own end)
    std::string identity;               // the stockings.ini's hash (the caller's): part of the cache names
    body::Marks body;                   // [Body]: the torso, arms and hands' map, when the costume has one
    struct BodyMap {
        std::string texture, coords, specular, normal;
    };
    std::vector<BodyMap> bodies; // Body= lines: the maps of the torso, arms and hands (one may also be a leg map)
    float bodyTexel = 0;
    CrotchShape crotch;
    std::vector<std::string> crotches;  // each texture's crotch map, empty: none
    std::vector<PartTexture> textures; // path and coordinate map (label unused)
    std::vector<std::string> speculars, normals; // each texture's specular and normal maps, empty: none
};
// False when there is no Texture line or a line does not read.
inline bool stocking_data_parse(const std::string &ini, StockingData &out) {
    out = StockingData();
    size_t at = 0;
    while (at <= ini.size()) {
        size_t end = ini.find('\n', at);
        std::string line = part_trim(ini.substr(at, end == std::string::npos ? std::string::npos : end - at));
        at = end == std::string::npos ? ini.size() + 1 : end + 1;
        if (line.empty() || line[0] == ';' || line[0] == '[')
            continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            return false;
        std::string key = part_trim(line.substr(0, eq)), value = part_trim(line.substr(eq + 1));
        if (key == "Hem") {
            out.hem = (float)atof(value.c_str());
        } else if (key == "Texel") {
            out.texel = (float)atof(value.c_str());
        } else if (key == "ArmX" || key == "ArmLength" || key == "Pit" || key == "Neck" || key == "Top" || key == "Navel" ||
                   key == "TorsoAround" || key == "ArmAround") {
            float v = (float)atof(value.c_str());
            body::Marks &m = out.body;
            (key == "ArmX" ? m.armX : key == "ArmLength" ? m.armLength : key == "Pit" ? m.pit : key == "Neck" ? m.neck : key == "Top" ? m.top
             : key == "Navel" ? m.navel : key == "TorsoAround" ? m.torsoAround : m.armAround) = v;
        } else if (key == "NeckEdge") {
            body::neck_edge_parse(value, out.body);
        } else if (key == "BodyTexel") {
            out.bodyTexel = (float)atof(value.c_str());
        } else if (key == "Body") {
            std::vector<std::string> words = split_words(value);
            if (words.size() < 2 || words.size() > 4)
                return false;
            auto map = [&](size_t i) { return words.size() > i && words[i] != "-" ? words[i] : std::string(); };
            out.bodies.push_back(StockingData::BodyMap{words[0], words[1], map(2), map(3)});
        } else if (key == "Foot") {
            out.foot = (float)atof(value.c_str());
        } else if (key == "Waist") {
            out.waist = (float)atof(value.c_str());
        } else if (key == "CrotchFront" || key == "CrotchBack") {
            float *at = key == "CrotchFront" ? out.crotch.front : out.crotch.back;
            if (sscanf(value.c_str(), "%f,%f", &at[0], &at[1]) != 2)
                return false;
        } else if (key == "CrotchSize" || key == "CrotchFrontSize" || key == "CrotchBackSize") {
            float v = (float)atof(value.c_str());
            if (!(v > 0))
                return false;
            (key == "CrotchSize" ? out.crotch.size : key == "CrotchFrontSize" ? out.crotch.frontSize : out.crotch.backSize) = v;
        } else if (key == "Texture") {
            std::vector<std::string> words = split_words(value);
            if (words.size() < 2 || words.size() > 5)
                return false;
            out.textures.push_back(PartTexture{words[0], words[1], 1});
            auto map = [&](size_t i) { return words.size() > i && words[i] != "-" ? words[i] : std::string(); };
            out.speculars.push_back(map(2)), out.normals.push_back(map(3)), out.crotches.push_back(map(4));
        }
    }
    return !out.textures.empty();
}

// ---- A costume's stockings ----
static const char *const kStockingSection = "Stockings";
enum class StockingLength { Tights, Thigh };
// the plain band: 0.4's look in true model units (0.4 read the bodies' heights at 0.65 of their size)
static const float kDenierMin = 5, kDenierMax = 200, kBandHeight = 3.9f, kEdge = 0.39f, kThighBelowHem = 12.3f;
static const float kScaleMin = 0.25f, kScaleMax = 4, kGlossMax = 2, kDepthMax = 1.5f;
// RE5's gloss values (a gloss map value times the material's Gloss) in RE6's specular maps: skin is 10-30 there, Ada's
// silk dress 60, silver 150; RE5's sheer nylon 79, satin 105, latex 240. ponytail: one scale for all, from those maps;
// each look's Gloss slider tunes it in game.
static const float kGlossScale = 0.55f, kPlainGloss = 100, kTrimGloss = 90;
constexpr float kStretchMax = 2, kStretchNew = 1; // StockingLook::stretch: the most, and a costume's first stockings
constexpr float kBodyHem = 0.2f, kBodyHemMax = 2.0f; // the body's edge band: default and most (model units)
constexpr float kBodyHemDensity = 0.5f;                 // and its opacity, 0..1 (RE5's)
struct StockingLook {
    bool on = false;
    float rgb[3] = {0.08f, 0.07f, 0.07f}; // the fabric's color, 0..1
    float denier = 20;
    float stretch = 0;             // sheerer the wider the leg, a little denser at the foot (stretched_denier); 0: even
    StockingLength length = StockingLength::Tights;
    float top = 0;                 // a thigh-high's top, a tights cut's base (model height); 0: kThighBelowHem under the Hem
    std::string material, pattern; // library names; empty: a plain fabric, no pattern
    bool motifSet = false;         // the pattern's and the cut's color is its own (else the fabric's)
    float motif[3] = {0.08f, 0.07f, 0.07f};
    std::string cut;               // a thigh-high's library cut; empty: the plain band
    float scale = 1;               // the pattern laid larger (> 1) or smaller
    float gloss = -1;              // the shine, 0..kGlossMax; below 0: the fabric's own (its Gloss, else 1)
    float angle = 0, strength = 1; // the pattern turned (degrees, -90..90) and its opacity scaled (0..2)
    float depth = 1;               // the pattern's relief and shading scaled, 0 (flat)..kDepthMax; a body's and gloves' pattern too
    bool partColors = false;      // the band, the straps and the pieces (clasps, bows) in parts[0..2], else in the motif's
    float parts[3][3] = {{0.08f, 0.07f, 0.07f}, {0.08f, 0.07f, 0.07f}, {0.08f, 0.07f, 0.07f}};
    std::map<std::string, float> cutValues; // the cut's numbers the look sets (kCutNumbers)
    bool footless = false;         // it stops just above the ankle with a hem (legs whose maps hold the feet)
    // over the body ([Body] data): 0 none, 1 sleeveless (cut at the armholes, armhole: how far out), 2 with sleeves
    // (sleeve: their length, a share of the arm, 1 to the wrist); a neckline (stocking_body.h) with its value and
    // extras; gloves on the hands (glove: their length up the arm, 0 at the wrist); the body's and the gloves' own looks
    int body = 0, neck = body::Crew;
    float armhole = 0, sleeve = 1, neckValue = 0, neckExtra[2] = {0, 0}, glove = 0;
    float hem = kBodyHem; // the band along the body's edges (neckline, armholes, sleeves), model units; 0 none
    float hemDensity = kBodyHemDensity; // its opacity; its thickness stays whatever this is
    bool hands = false, ownBody = false, ownGlove = false;
    body::Look bodyLook, gloveLook;
    bool debug = false;            // the Developer tab's stripes in place of the stocking
};
// A number of a cut (cuts.ini) a look may change (RE5 kCutNumbers): its plain name, the range, the default when the
// library has none, and the key whose presence in the cut's section makes it apply (empty: the number itself).
// Heights in model units; BandAt a tights cut's band above the top; the crotch openings' from the costume's openings.
struct CutNumber {
    const char *key, *label, *when;
    float low, high, fallback;
};
inline constexpr CutNumber kCutNumbers[] = {
    {"BandHeight", "band height", "Band", 1, 16, 0},         {"BandAt", "band position", "Tights", -30, 20, 0},
    {"Panty", "brief density", "", 0, 1, 0},                 {"PantyRibs", "brief ribs", "", 0, 200, 0},
    {"LineHeight", "girdle line height", "LineDensity", 0.5f, 8, 0}, {"LineDensity", "girdle line density", "", 0, 1, 0},
    {"Crotch", "opening size", "", 1, 15, 0},                {"CrotchHem", "opening hem", "Crotch", 0, 2, 0.6f},
    {"CrotchFrontUp", "front opening height", "Crotch", -10, 10, 0}, {"CrotchFrontOut", "front opening depth", "Crotch", -10, 10, 0},
    {"CrotchFrontScale", "front opening size", "Crotch", 0.5f, 2, 1}, {"CrotchBackUp", "back opening height", "Crotch", -10, 10, 0},
    {"CrotchBackOut", "back opening depth", "Crotch", -10, 10, 0}, {"CrotchBackScale", "back opening size", "Crotch", 0.5f, 2, 1},
    {"SeamAt", "seam position", "Seam", 0, 1, 0.75f},        {"SeamFrom", "seam start", "Seam", -40, 10, 0},
    {"SeamWidth", "seam width", "Seam", 0.1f, 3, 0.5f},      {"StrapWidth", "strap width", "Strap", 0.3f, 6, 1},
    {"StrapRepeat", "strap pattern length", "Strap", 2, 30, 1}, {"PieceWidth", "piece width", "Piece", 0.5f, 15, 1},
    {"PieceHeight", "piece height", "Piece", 0.5f, 15, 1},   {"PieceAt", "piece position", "Piece", 0, 1, 0.5f},
    {"PieceDrop", "piece drop", "Piece", -10, 15, 0},
};
inline const CutNumber *cut_number(const std::string &key) {
    for (const CutNumber &n : kCutNumbers)
        if (key == n.key)
            return &n;
    return nullptr;
}
// "Key:value,Key:value" in kCutNumbers' order, so one set of numbers is one cache name; false for an empty list, an
// unknown or repeated key or a value out of its range.
inline std::string cut_values_format(const std::map<std::string, float> &values) {
    std::string out;
    char text[48];
    for (const CutNumber &n : kCutNumbers)
        if (auto it = values.find(n.key); it != values.end()) {
            snprintf(text, sizeof text, "%s%s:%g", out.empty() ? "" : ",", n.key, std::round(it->second * 100) / 100);
            out += text;
        }
    return out;
}
inline bool cut_values_parse(const std::string &text, std::map<std::string, float> &out) {
    out.clear();
    for (size_t at = 0; at <= text.size();) {
        size_t end = text.find(',', at), colon = text.find(':', at);
        end = end == std::string::npos ? text.size() : end;
        if (colon == std::string::npos || colon >= end)
            return out.clear(), false;
        std::string key = text.substr(at, colon - at), value = text.substr(colon + 1, end - colon - 1);
        const CutNumber *n = cut_number(key);
        char *stop = nullptr;
        float v = strtof(value.c_str(), &stop);
        if (!n || value.empty() || *stop || v < n->low || v > n->high || out.count(key))
            return out.clear(), false;
        out[key] = v;
        at = end + 1;
    }
    return !out.empty();
}
inline float stocking_top(const StockingLook &l, float hem) { return l.top > 0 ? l.top : hem - kThighBelowHem; }
inline const float *stocking_motif(const StockingLook &l) { return l.motifSet ? l.motif : l.rgb; }

inline std::string lib_word(const std::string &name) { // "thigh high wide lace" <-> "thigh+high+wide+lace"
    std::string out = name;
    for (char &c : out)
        c = c == ' ' ? '+' : c;
    return out;
}
inline std::string lib_name(const std::string &word) {
    std::string out = word;
    for (char &c : out)
        c = c == '+' ? ' ' : c;
    return out;
}
inline std::string stocking_format(const StockingLook &l) {
    char text[96];
    snprintf(text, sizeof text, "%s %s %d %s", l.on ? "on" : "off", format_rgb255(l.rgb).c_str(), (int)(l.denier + 0.5f),
             l.length == StockingLength::Thigh ? "thigh" : "tights");
    std::string out = text;
    if (l.top > 0) { // a thigh-high's top, or a tights cut's
        snprintf(text, sizeof text, " %.1f", l.top);
        out += text;
    }
    if (!l.material.empty())
        out += " m=" + lib_word(l.material);
    if (!l.pattern.empty())
        out += " p=" + lib_word(l.pattern);
    if (l.motifSet)
        out += " c=" + format_rgb255(l.motif);
    if (!l.cut.empty())
        out += " cut=" + lib_word(l.cut);
    if (std::fabs(l.scale - 1) > 0.001f) {
        snprintf(text, sizeof text, " s=%.2f", l.scale);
        out += text;
    }
    if (l.gloss >= 0) {
        snprintf(text, sizeof text, " g=%.2f", l.gloss);
        out += text;
    }
    if (l.stretch > 0.001f) {
        snprintf(text, sizeof text, " sx=%.2f", l.stretch);
        out += text;
    }
    if (!l.pattern.empty() && std::fabs(l.angle) > 0.01f) {
        snprintf(text, sizeof text, " a=%.0f", l.angle);
        out += text;
    }
    if (!l.pattern.empty() && std::fabs(l.strength - 1) > 0.001f) {
        snprintf(text, sizeof text, " st=%.2f", l.strength);
        out += text;
    }
    if (std::fabs(l.depth - 1) > 0.001f) {
        snprintf(text, sizeof text, " dp=%.2f", l.depth);
        out += text;
    }
    if (!l.cut.empty() && l.partColors)
        out += " t=" + format_rgb255(l.parts[0]) + ";" + format_rgb255(l.parts[1]) + ";" + format_rgb255(l.parts[2]);
    if (!l.cut.empty() && !l.cutValues.empty())
        out += " cv=" + cut_values_format(l.cutValues);
    if (l.footless)
        out += " footless";
    if (l.body) {
        snprintf(text, sizeof text, " b=%d", l.body);
        out += text;
        if ((l.body == 1 && l.armhole != 0) || (l.body == 2 && l.sleeve < 1)) {
            snprintf(text, sizeof text, " L=%.2f", l.body == 1 ? l.armhole : l.sleeve);
            out += text;
        }
        if (l.neck != body::Crew) {
            const body::KindInfo &k = body::kKinds[l.neck];
            snprintf(text, sizeof text, " n=%s,%.2f", k.key, l.neckValue);
            out += text;
            for (int e = 0; e < k.extras; e++)
                snprintf(text, sizeof text, ",%.2f", l.neckExtra[e]), out += text;
        }
        if (std::fabs(l.hem - kBodyHem) > 0.001f) {
            snprintf(text, sizeof text, " hh=%.2f", l.hem);
            out += text;
        }
        if (std::fabs(l.hemDensity - kBodyHemDensity) > 0.001f) {
            snprintf(text, sizeof text, " hd=%.2f", l.hemDensity);
            out += text;
        }
        if (l.ownBody)
            out += " B=" + body::look_format(l.bodyLook);
    }
    if (l.hands) {
        out += " hands";
        if (l.glove > 0) {
            snprintf(text, sizeof text, " gl=%.2f", l.glove);
            out += text;
        }
        if (l.ownGlove)
            out += " G=" + body::look_format(l.gloveLook);
    }
    return out;
}
// False for anything that does not read; out is then the default look.
inline bool stocking_parse(const std::string &text, StockingLook &out) {
    out = StockingLook();
    std::vector<std::string> w = split_words(text);
    auto fail = [&] { return out = StockingLook(), false; };
    if (w.size() < 4 || (w[0] != "on" && w[0] != "off") || !parse_rgb255(w[1].c_str(), out.rgb))
        return fail();
    char *end = nullptr;
    float denier = strtof(w[2].c_str(), &end);
    if (*end || denier < kDenierMin || denier > kDenierMax || (w[3] != "tights" && w[3] != "thigh"))
        return fail();
    out.on = w[0] == "on", out.denier = denier;
    out.length = w[3] == "thigh" ? StockingLength::Thigh : StockingLength::Tights;
    size_t i = 4;
    if (i < w.size() && w[i].find('=') == std::string::npos && w[i] != "footless") {
        float top = strtof(w[i].c_str(), &end);
        if (*end || top <= 0 || top > 127)
            return fail();
        out.top = top, i++;
    }
    bool sized = false, necked = false;
    float lengthValue = 0;
    for (; i < w.size(); i++) {
        if (w[i] == "footless" && !out.footless) {
            out.footless = true;
            continue;
        }
        if (w[i] == "hands" && !out.hands) {
            out.hands = true;
            continue;
        }
        size_t eq = w[i].find('=');
        std::string key = eq == std::string::npos ? w[i] : w[i].substr(0, eq), value = eq == std::string::npos ? "" : w[i].substr(eq + 1);
        if (value.empty())
            return fail();
        if (key == "m" && out.material.empty())
            out.material = lib_name(value);
        else if (key == "p" && out.pattern.empty())
            out.pattern = lib_name(value);
        else if (key == "c" && !out.motifSet && parse_rgb255(value.c_str(), out.motif))
            out.motifSet = true;
        else if (key == "cut" && out.cut.empty())
            out.cut = lib_name(value);
        else if (key == "s" && (out.scale = strtof(value.c_str(), &end), !*end) && out.scale >= kScaleMin && out.scale <= kScaleMax)
            continue;
        else if (key == "g" && out.gloss < 0 && (out.gloss = strtof(value.c_str(), &end), !*end) && out.gloss >= 0 && out.gloss <= kGlossMax)
            continue;
        else if (key == "sx" && (out.stretch = strtof(value.c_str(), &end), !*end) && out.stretch >= 0 && out.stretch <= kStretchMax)
            continue;
        else if (key == "a" && (out.angle = strtof(value.c_str(), &end), !*end) && out.angle >= -90 && out.angle <= 90)
            continue;
        else if (key == "st" && (out.strength = strtof(value.c_str(), &end), !*end) && out.strength >= 0 && out.strength <= 2)
            continue;
        else if (key == "dp" && (out.depth = strtof(value.c_str(), &end), !*end) && out.depth >= 0 && out.depth <= kDepthMax)
            continue;
        else if (key == "t" && !out.partColors) {
            std::string v = value;
            size_t a = v.find(';'), b = a == std::string::npos ? a : v.find(';', a + 1);
            if (b == std::string::npos || !parse_rgb255(v.substr(0, a).c_str(), out.parts[0]) ||
                !parse_rgb255(v.substr(a + 1, b - a - 1).c_str(), out.parts[1]) || !parse_rgb255(v.substr(b + 1).c_str(), out.parts[2]))
                return fail();
            out.partColors = true;
        } else if (key == "cv" && out.cutValues.empty() && cut_values_parse(value, out.cutValues))
            continue;
        else if (key == "hh" && (out.hem = strtof(value.c_str(), &end), !*end) && out.hem >= 0 && out.hem <= kBodyHemMax)
            continue;
        else if (key == "hd" && (out.hemDensity = strtof(value.c_str(), &end), !*end) && out.hemDensity >= 0 && out.hemDensity <= 1)
            continue;
        else if (key == "b" && !out.body && (value == "1" || value == "2"))
            out.body = value[0] - '0';
        else if (key == "L" && !sized && (lengthValue = strtof(value.c_str(), &end), !*end))
            sized = true;
        else if (key == "n" && !necked) {
            std::vector<std::string> f;
            for (size_t at = 0;;) {
                size_t e = value.find(',', at);
                f.push_back(value.substr(at, e == std::string::npos ? std::string::npos : e - at));
                if (e == std::string::npos)
                    break;
                at = e + 1;
            }
            int kind = body::kind_of(f[0]);
            if (kind <= body::Crew || f.size() != 2 + (size_t)body::kKinds[kind].extras)
                return fail();
            const body::KindInfo &k = body::kKinds[kind];
            float v = strtof(f[1].c_str(), &end);
            if (*end || v < k.low || v > k.high)
                return fail();
            for (int e = 0; e < k.extras; e++) {
                out.neckExtra[e] = strtof(f[2 + e].c_str(), &end);
                if (*end || out.neckExtra[e] < k.extra[e].low || out.neckExtra[e] > k.extra[e].high)
                    return fail();
            }
            out.neck = kind, out.neckValue = v, necked = true;
        } else if (key == "gl" && out.glove == 0 && (out.glove = strtof(value.c_str(), &end), !*end) && out.glove > 0 && out.glove <= 1)
            continue;
        else if (key == "B" && !out.ownBody && body::look_parse(value, out.bodyLook))
            out.ownBody = true;
        else if (key == "G" && !out.ownGlove && body::look_parse(value, out.gloveLook))
            out.ownGlove = true;
        else
            return fail();
    }
    // L is the armhole (-0.5..6) of a sleeveless body, the sleeves' length (0.1..1) of one with sleeves; the
    // sleeveless necklines need a sleeveless body; g needs gloves, B a body, G gloves
    if (sized && (out.body == 1 ? lengthValue < -0.5f || lengthValue > 6 : out.body != 2 || lengthValue < 0.1f || lengthValue > 1))
        return fail();
    if (sized)
        (out.body == 1 ? out.armhole : out.sleeve) = lengthValue;
    if ((necked && (!out.body || (!body::kKinds[out.neck].sleeves && out.body != 1))) || (out.glove > 0 && !out.hands) ||
        (out.ownBody && !out.body) || (out.ownGlove && !out.hands))
        return fail();
    return true;
}

// ---- The arithmetic of a texel (RE5 stockings.h) ----
// Share of the stocking color over skin for one layer of fabric: about 0.36 at 20 denier, 0.59 at 40, 0.83 at 80.
inline float denier_opacity(float denier) { return 1 - std::exp(-(denier > 0 ? denier : 0) / 45.0f); }
// Opacity (0..1) for a density (0..1) of a map whose value 1 / gain is one layer of fabric: denser parts stack layers.
inline float layer_opacity(float denier, float gain, float density) {
    return 1 - std::pow(1 - denier_opacity(denier), density * gain);
}
// A leg's mean radius (model units) at heights from the foot to the hip: Ada EX1, Sherry EX1 and Monitor, Helena EX1's
// coordinate maps (2026-12-22); the foot and ankle, 3.2-4.1 there, taken wider: at full stretch they went black. ponytail: one table for the three, their legs are within 1 of it
static const int kLegRings = 12;
static const float kRingY[kLegRings] = {8, 16, 24, 30, 36, 44, 52, 62, 72, 82, 88, 92};
static const float kRingR[kLegRings] = {4.3f, 4.3f, 4.3f, 4.4f, 5.0f, 5.1f, 5.2f, 5.9f, 7.4f, 8.3f, 8.6f, 8.9f};
static const float kStretchEnd = 100; // over a body the torso's rings take over by here: the legs' maps end just above (100.8-104.4)
// Where the fabric is as set: between the ankle and the calf. The foot and ankle hardly stretch it, so they are a little
// denser and all above is sheerer. kPull: at stretch 1 the hips have half the denier.
static const float kRestR = 4.7f, kPull = 1.1f;
inline float ring_at(const float *ys, const float *rings, int n, float y) {
    int i = 0;
    while (i + 2 < n && y > ys[i + 1])
        i++;
    float t = std::clamp((y - ys[i]) / (ys[i + 1] - ys[i]), 0.0f, 1.0f);
    return rings[i] + (rings[i + 1] - rings[i]) * t;
}
inline float leg_ring(const float *rings, float y) { return ring_at(kRingY, rings, kLegRings, y); }
// The torso's mean radius from the hips to the bust (Sherry Monitor's body map, 2026-12-23; the others' are within 1 of
// it), even from there over the shoulders, and an arm's by the share of its length out to the wrist, the hand as the wrist.
static const int kTorsoRings = 9, kArmRings = 7;
static const float kTorsoY[kTorsoRings] = {100, 104, 108, 112, 116, 120, 124, 128, 132};
static const float kTorsoR[kTorsoRings] = {11.8f, 10.9f, 9.9f, 9.2f, 9.5f, 10.0f, 10.8f, 12.0f, 12.0f};
static const float kArmAt[kArmRings] = {0, 0.2f, 0.4f, 0.55f, 0.7f, 0.85f, 1}, kArmR[kArmRings] = {4.4f, 4.0f, 3.6f, 3.5f, 3.1f, 2.65f, 2.5f};
static const float kBodyPull = 0.7f; // a body is cut looser than the legs: it takes this share of their stretch (user, 2026-12-23)
static const float kArmRest = 2.7f, kArmJoin = 8; // as set just above the wrist; from the shoulder's ring to the arm's over this far out
// Their rings as a leg's of the same pull: the torso's go on from the hips', where the two meet.
inline float torso_ring(const float *rings, float y) { return kRingR[kLegRings - 1] / kTorsoR[0] * ring_at(kTorsoY, rings, kTorsoRings, y); }
inline float arm_ring(const float *torso, float along, float armLength) {
    float arm = kRestR / kArmRest * ring_at(kArmAt, kArmR, kArmRings, along / armLength), t = std::clamp(along / kArmJoin, 0.0f, 1.0f);
    float shoulder = torso_ring(torso, kTorsoY[kTorsoRings - 1]);
    return shoulder + (arm - shoulder) * t * t * (3 - 2 * t);
}
// The denier of a fabric pulled over the leg: the same yarn round a wider leg covers it less. `rings`: the radii of the
// leg worn (kRingR, grown by the body shape). The pull is even round a ring; only at the hips the texel's own distance
// from the axis counts too, by half (the buttocks stand out; lower down it left smudges at the knee).
inline float stretched_denier(float denier, float stretch, const float *rings, float y, float radius) {
    if (stretch <= 0)
        return denier;
    float ring = leg_ring(rings, y), base = leg_ring(kRingR, y), t = std::clamp((y - 76) / 8, 0.0f, 1.0f);
    float out = std::clamp(radius / base, 0.6f, 1.6f); // off the ring by more: another leg's or the crotch's
    return denier * std::pow(kRestR / (ring * std::pow(out, 0.5f * t)), kPull * stretch);
}
// The stretch a look's body takes: its own look's, or its share of the legs'.
inline float body_stretch(const StockingLook &l) { return l.ownBody && l.bodyLook.stretch >= 0 ? l.bodyLook.stretch : l.stretch * kBodyPull; }
inline float ramp(float from, float to, float v) { // 0 at from, 1 at to, linear between (either order)
    float t = (v - from) / (to - from);
    return t < 0 ? 0 : t > 1 ? 1 : t;
}

// ---- A look made ready: its library maps and numbers ----
struct StockingLayer { // a material or a pattern laid over the leg
    stocking_lib::Map8 opacity, height, gloss, anchorU, anchorV;
    float around = 1, repeat = 1, shade = 0, gain = 1, heightTop = 1, glossLevel = 1, relief = 0;
    float turnCos = 1, turnSin = 0, strength = 1; // the pattern turned in tile units, its opacity scaled
    bool ground = false, pathed = false, anchored = false;
    float path[4] = {0, 0, 1, 0}; // center turn, swing (turns), length of a swing, half width (turns)
    bool ready() const { return !opacity.v.empty(); }
};
struct StockingTrim {
    stocking_lib::Map8 opacity, height, gloss;
};
struct StockingJob {
    StockingLook look;
    float hem = 0;
    StockingLayer fabric, pattern; // not ready: a plain fabric, no pattern
    bool cut = false;              // a library cut (else the plain band of a thigh-high)
    StockingTrim band, strap, piece, seam;
    bool banded = false, bandFabric = false, garter = false, lonePiece = false, tights = false, seamed = false;
    float bandHeight = 0, bandAt = 0, repeats = 4, straps[2] = {0.42f, 0.08f}, strapWidth = 1, strapRepeat = 1, pieceWidth = 1, pieceHeight = 1;
    float pieceAt = 0.5f, pieceDrop = 0, cutShade = 0.35f, soft = 0.15f;
    float panty = 0, pantyRibs = 0, lineHeight = 0, lineDensity = 0, seamAt = 0.75f, seamFrom = 0, seamWidth = 0.5f;
    float opening = 0, openingHem = 0.6f; // a crotchless pantyhose's openings: their size and elastic
    CrotchShape crotch;                   // the costume's openings, moved and sized as the look's numbers say
    float foot = 0, hemHeight = 0.8f;     // a footless stocking's lower edge (0: it has its feet) and its hem's height
    float waist = 0;                      // tights end there, a soft edge (0: where the leg map ends); a body goes on above
    StockingTrim footHem;
    float glossLevel = 0.78f; // the look's gloss, or its fabric's (a plain fabric's: sheer nylon's)
    float thickness = 0.3f, roundness = 0.16f, cast = 0.45f; // how thick the trims are, over how much their edges round (model units), their shadow beside them
    float cutRelief = 0.12f, normalY = -1, texel = 0; // the trims' relief (model units), the normal maps' y sign, units a texel
    std::vector<float> rings{kRingR, kRingR + kLegRings};       // the worn leg's radii (stretched_denier)
    std::vector<float> torso{kTorsoR, kTorsoR + kTorsoRings}; // and torso's
    float zoneAround[2] = {1, 1}; // a body's repeats round its arms and its torso over the legs' (RE5 zoneAround)
};
// Reads a library file (a path below the library folder, '/' separated) into bytes; false when it cannot.
using LibReader = std::function<bool(const std::string &, std::vector<uint8_t> &)>;
inline bool lib_map(const LibReader &read, const std::string &path, stocking_lib::Map8 &out) {
    std::vector<uint8_t> file;
    return read(path, file) && stocking_lib::map8_read(file, out);
}
// A library material or pattern at the tile size for this texel size; false when it is not in the library or a file
// does not read.
// angle (degrees) turns it in tile units: 0 and +-90 wrap round the leg whole, other angles meet at the back of the leg.
inline bool stocking_layer(const stocking_lib::Ini &patterns, const LibReader &read, const std::string &name, float texel, float scale,
                           StockingLayer &out, float angle = 0) {
    using namespace stocking_lib;
    std::string tile = patterns.get(name, "Tile");
    out.around = patterns.num(name, "Around", 0), out.repeat = patterns.num(name, "Height", 0), out.shade = patterns.num(name, "Shade", 0);
    if (!patterns.has(name) || tile.empty() || out.around <= 0 || out.repeat <= 0)
        return false;
    if (scale != 1)
        out.around = std::max(1.0f, std::round(out.around / scale)), out.repeat *= scale;
    out.ground = patterns.num(name, "Ground", 0) != 0;
    out.turnCos = std::cos(angle * 3.14159265f / 180), out.turnSin = std::sin(angle * 3.14159265f / 180);
    if (angle == 90 || angle == -90)
        out.turnCos = 0, out.turnSin = angle > 0 ? 1.0f : -1.0f; // exactly, so the turned tile still wraps round whole
    out.pathed = sscanf(patterns.get(name, "Path").c_str(), "%f %f %f %f", &out.path[0], &out.path[1], &out.path[2], &out.path[3]) == 4 &&
                 out.path[2] > 0 && out.path[3] > 0;
    std::string at = "tiles/" + tile + "/", n = "_" + std::to_string(tile_size(out.repeat, texel, patterns.num("Patterns", "Oversample", 1.5f))) + ".z";
    if (!lib_map(read, at + "opacity" + n, out.opacity) || !lib_map(read, at + "height" + n, out.height) || !lib_map(read, at + "gloss" + n, out.gloss))
        return false;
    out.glossLevel = patterns.num(name, "Gloss", 1), out.relief = patterns.num(name, "Relief", 0);
    out.anchored = out.pathed && lib_map(read, at + "anchoru" + n, out.anchorU) && lib_map(read, at + "anchorv" + n, out.anchorV);
    out.gain = density_gain(out.opacity);
    uint8_t top = 1;
    for (uint8_t v : out.height.v)
        top = v > top ? v : top;
    out.heightTop = top / 255.0f;
    return true;
}
// The job of a look: its material, pattern and cut from the library. False (with a reason) when one of them is not
// there or does not read: the caller then paints nothing rather than another look.
inline bool stocking_job(const StockingLook &look, const StockingData &data, const stocking_lib::Ini &patterns, const stocking_lib::Ini &cuts,
                         const LibReader &read, StockingJob &out, std::string &why) {
    using namespace stocking_lib;
    out = StockingJob();
    out.look = look, out.hem = data.hem, out.texel = data.texel, out.normalY = patterns.num("Patterns", "NormalY", -1);
    out.crotch = data.crotch, out.waist = data.waist;
    if (look.debug)
        return true;
    float texel = data.texel;
    auto trim = [&](const std::string &name, StockingTrim &t) {
        std::string at = "trims/" + name + "/";
        return lib_map(read, at + "opacity.z", t.opacity) && lib_map(read, at + "height.z", t.height) && lib_map(read, at + "gloss.z", t.gloss);
    };
    out.repeats = cuts.num("Cuts", "BandRepeats", 4), out.cutShade = cuts.num("Cuts", "Shade", 0.35f), out.soft = cuts.num("Cuts", "Soft", 0.15f);
    out.thickness = std::max(cuts.num("Cuts", "Thickness", 0.3f), 0.0f), out.roundness = cuts.num("Cuts", "Round", 0.16f), out.cast = cuts.num("Cuts", "Cast", 0.45f);
    if (look.footless && data.foot > 0) { // the hem: the band's trim upside down, its edge at the stocking's lower edge
        out.foot = data.foot, out.hemHeight = cuts.num("Cuts", "HemHeight", 0.8f);
        if (!trim(cuts.get("Cuts", "Hem", "band-narrow"), out.footHem))
            return why = "hem", false;
    }
    if (!look.material.empty() && !stocking_layer(patterns, read, look.material, texel, 1, out.fabric))
        return why = "material " + look.material, false;
    if (!look.pattern.empty() && !stocking_layer(patterns, read, look.pattern, texel, look.scale, out.pattern, look.angle))
        return why = "pattern " + look.pattern, false;
    out.pattern.strength = look.strength;
    out.pattern.relief *= look.depth, out.pattern.shade = std::min(1.0f, out.pattern.shade * look.depth);
    out.glossLevel = look.gloss >= 0 ? look.gloss : out.fabric.ready() ? out.fabric.glossLevel : 0.78f;
    if (look.cut.empty())
        return true;
    const std::string &c = look.cut;
    auto num = [&](const char *key, float fallback) { // the look's number, else the library's
        auto it = look.cutValues.find(key);
        return it != look.cutValues.end() ? it->second : cuts.num(c, key, fallback);
    };
    if (!cut_supported(cuts, c) || cut_for_tights(cuts, c) != (look.length == StockingLength::Tights))
        return why = "cut " + c, false;
    out.cut = true, out.tights = cut_for_tights(cuts, c), out.banded = !cuts.get(c, "Band").empty();
    out.bandHeight = num("BandHeight", 0), out.bandFabric = cuts.get(c, "BandColor") == "fabric";
    out.bandAt = out.tights ? num("BandAt", 0) : 0; // a tights cut's band above the top; a thigh-high's band at the top
    if (out.banded && (out.bandHeight <= 0 || !trim(cuts.get(c, "Band"), out.band)))
        return why = "cut " + c, false;
    out.cutRelief = cuts.num("Cuts", "Relief", 0.12f);
    out.opening = num("Crotch", 0), out.openingHem = num("CrotchHem", 0.6f);
    out.crotch.front[0] += num("CrotchFrontOut", 0), out.crotch.front[1] += num("CrotchFrontUp", 0);
    out.crotch.back[0] += num("CrotchBackOut", 0), out.crotch.back[1] += num("CrotchBackUp", 0);
    out.crotch.frontSize *= num("CrotchFrontScale", 1), out.crotch.backSize *= num("CrotchBackScale", 1);
    sscanf(cuts.get("Cuts", "Straps", "0.42 0.08").c_str(), "%f %f", &out.straps[0], &out.straps[1]);
    out.garter = out.banded && !cuts.get(c, "Strap").empty(), out.lonePiece = !out.garter && !cuts.get(c, "Piece").empty();
    out.strapWidth = num("StrapWidth", 1), out.strapRepeat = num("StrapRepeat", 1);
    out.pieceWidth = num("PieceWidth", 1), out.pieceHeight = num("PieceHeight", 1);
    out.pieceAt = num("PieceAt", 0.5f), out.pieceDrop = num("PieceDrop", 0);
    out.panty = num("Panty", 0), out.pantyRibs = num("PantyRibs", 0), out.lineHeight = num("LineHeight", 0), out.lineDensity = num("LineDensity", 0);
    out.seamed = !cuts.get(c, "Seam").empty(), out.seamAt = num("SeamAt", 0.75f), out.seamFrom = num("SeamFrom", 0), out.seamWidth = num("SeamWidth", 0.5f);
    if ((out.garter && !trim(cuts.get(c, "Strap"), out.strap)) || ((out.garter || out.lonePiece) && !trim(cuts.get(c, "Piece"), out.piece)) ||
        (out.seamed && !trim(cuts.get(c, "Seam"), out.seam)))
        return why = "cut " + c, false;
    return true;
}

inline bool stocking_job(const StockingLook &look, float hem, float texel, const stocking_lib::Ini &patterns, const stocking_lib::Ini &cuts,
                         const LibReader &read, StockingJob &out, std::string &why) {
    StockingData data;
    data.hem = hem, data.texel = texel;
    return stocking_job(look, data, patterns, cuts, read, out, why);
}

// One layer's density (0..1) and shade at a place on the leg (RE5 make_pattern: b runs down the tile as the length runs
// down the leg; a path keeps the pattern to a winding line, a tile of separate shapes keeps or drops each whole shape).
// `scale`: the repeats round a body's arm or torso over the legs', each a whole number (RE5 make_pattern's arounds).
inline float layer_at(const StockingLayer &l, float turn, float length, float &shade, float &gloss, float &height, float scale = 1) {
    using stocking_lib::sample;
    float around = scale == 1 ? l.around : std::max(1.0f, std::round(l.around * scale));
    float a = turn * around, b = -length / l.repeat, u = a * l.turnCos - b * l.turnSin, v = a * l.turnSin + b * l.turnCos, m = 1;
    if (l.pathed) {
        float t = turn, len = length, soft = 0.3f;
        if (l.anchored) { // the shape's center: its tile offset turned back into the leg's coordinates
            float du = (stocking_lib::nearest(l.anchorU, u, v) - 128) / 1024.0f, dv = (stocking_lib::nearest(l.anchorV, u, v) - 128) / 1024.0f;
            t += (du * l.turnCos + dv * l.turnSin) / around, len -= (dv * l.turnCos - du * l.turnSin) * l.repeat, soft = 0.02f;
        }
        float off = t - l.path[0] - l.path[1] * std::sin(6.2831853f * len / l.path[2]);
        off -= std::round(off);
        m = std::clamp((l.path[3] - std::fabs(off)) / (l.path[3] * soft), 0.0f, 1.0f);
        if (m <= 0)
            return shade = 1, gloss = 0, height = 0, 0;
    }
    height = sample(l.height, u, v, true, true) * m;
    shade = 1 - l.shade * (1 - height / l.heightTop);
    gloss = sample(l.gloss, u, v, true, true) * m * 255;
    return std::min(1.0f, sample(l.opacity, u, v, true, true) * m * l.strength);
}
// A fully saturated color for a hue (any real number, one turn per unit; RE5 hue_color).
inline void hue_color(float hue, float out[3]) {
    hue = (hue - std::floor(hue)) * 6;
    for (int i = 0; i < 3; i++) {
        float n = std::fmod(5 - 2 * i + hue, 6.0f), m = n < 4 - n ? n : 4 - n;
        out[i] = 1 - std::clamp(m, 0.0f, 1.0f);
    }
}
// The color (0..255) and share (0..1) of the stocking at a place on the leg: RE5's texel_look over the fabric, the
// pattern and the cut (make_cut's band, garter straps and clasps, lone piece; trims in the pattern's color, a
// fabric-colored band in the fabric's). `specular` (may be null) gets its specular level (RE5 specular_row): the
// fabric's and the pattern's gloss maps, a trim's own, by the look's gloss.
// `relief` (may be null) gets the height of its surface over the skin (model units): the knit's, the pattern's and the
// trims' heights by their Relief.
// `place` (may be null: off the crotch map) is the texel's (|x|, y, z) from the crotch, for a crotchless one's openings.
// `trims` (may be null): only where a trim (band, strap, piece, seam, hem, elastic) is, 0..1 whatever its density; the
// rest is not worked out then (stocking_paint.h TrimRise).
// `zone` (a body's texel): 0 an arm or a hand, 1 the torso (their own repeats round); -1 a leg. `ring`: a body's texel's (torso_ring, arm_ring).
inline float stocking_texel(const StockingJob &j, float turn, float length, float radius, float color[3], float *specular = nullptr,
                            float *relief = nullptr, const float *place = nullptr, int zone = -1, float ring = kRestR, float *trims = nullptr) {
    if (trims)
        *trims = 0;
    const StockingLook &l = j.look;
    if (j.waist > 0 && l.body && l.length == StockingLength::Tights && length >= j.waist && !l.debug)
        return 0; // the body's from here: nothing of the legs' (their control top's tint left a bare strip)
    if (l.debug) { // hue round the leg (red at the back, cyan at the front), a darker stripe every 5 units of length
        float hue = turn * 6, k = (int)std::floor(length / 5) % 2 ? 0.55f : 1.0f;
        hue_color(hue / 6, color);
        for (int i = 0; i < 3; i++)
            color[i] *= 255 * k;
        if (specular)
            specular[0] = specular[1] = specular[2] = 0;
        if (relief)
            *relief = 0;
        return 0.9f;
    }
    float fs = 1, ps = 1, fg = kPlainGloss, pg = 0, fh = 0, ph = 0;
    float scale = zone < 0 ? 1 : j.zoneAround[zone];
    float fabricDensity = j.fabric.ready() && !trims ? layer_at(j.fabric, turn, length, fs, fg, fh, scale) : 1;
    float patternDensity = j.pattern.ready() && !trims ? layer_at(j.pattern, turn, length, ps, pg, ph, scale) : 0;
    float keep = 1, o = 0, fo = 0, ht = 0, gs = 0, os = 0, op = 0, fb = 0, gone = 0, there = 0, top = stocking_top(l, j.hem);
    auto edge = [&](float d) { return std::clamp(0.5f - d / j.soft, 0.0f, 1.0f); };
    if (l.length == StockingLength::Thigh && !j.cut) { // the plain band: a denser welt of the fabric under the top, the
                                                       // edges a little soft so they do not stair-step along the texels
        keep = ramp(top + kEdge, top - kEdge, length);
        fo = 0.92f * ramp(top - kBandHeight - kEdge, top - kBandHeight + kEdge, length) * keep;
        gs = kTrimGloss / 255 * fo, there = fo / 0.92f;
    } else if (j.cut) { // RE5 make_cut: "over", as the bake stacks trims; a fabric-colored one builds up fo instead of o
        float bandAt = top + j.bandAt;
        // part: 1 a garter strap, 2 a piece (clasp, bow), 0 the band, -1 none of them (a seam): their shares os, op, fb
        auto lay = [&](const StockingTrim &t, float u, float v, bool wu, bool wv, float mask, bool fabric, int part) {
            float a = stocking_lib::sample(t.opacity, u, v, wu, wv) * mask;
            ht = stocking_lib::sample(t.height, u, v, wu, wv) * a + ht * (1 - a);
            gs = stocking_lib::sample(t.gloss, u, v, wu, wv) * a + gs * (1 - a);
            (fabric ? fo : o) = a + (fabric ? fo : o) * (1 - a), (fabric ? o : fo) *= 1 - a;
            os *= 1 - a, op *= 1 - a, fb *= 1 - a, there = a + there * (1 - a);
            if (fabric && part == 0)
                fb += a;
            if (!fabric && part == 1)
                os += a;
            if (!fabric && part == 2)
                op += a;
        };
        auto around = [&](float at) { // distance (model units) round the leg from the line at turn `at`
            float d = turn - at + 0.5f;
            d -= std::floor(d);
            return (d - 0.5f) * 2 * 3.14159265f * radius;
        };
        if (j.panty > 0 && length > bandAt - j.soft) { // the control top: denser, knit in ribs, a plain gloss
            float rib = j.pantyRibs > 0 ? 0.82f + 0.18f * std::cos(6.2831853f * turn * j.pantyRibs) : 1;
            float a = j.panty * rib * edge(bandAt - length);
            fo = a + fo * (1 - a), gs = 0.35f * a + gs * (1 - a), ht = std::max(ht, 0.25f * (1 - rib) / 0.36f * a), fb *= 1 - a;
        }
        if (j.opening > 0 && place) { // the crotch opening, bare skin, edged by an elastic in the fabric's color
            float d = crotch_distance(place[0], place[1], place[2], j.crotch);
            float a = 0.9f * edge(j.opening - d) * edge(d - j.opening - j.openingHem);
            gone = edge(d - j.opening);
            fo *= 1 - gone, gs *= 1 - gone, ht *= 1 - gone, fb *= 1 - gone;
            fo = a + fo * (1 - a), gs = 0.35f * a + gs * (1 - a), ht = std::max(ht, 0.4f * a), there = std::max(there * (1 - gone), a / 0.9f);
        }
        if (j.lineDensity > 0 && length > bandAt - j.lineHeight - j.soft && length < bandAt + j.soft) { // a plain girdle line
            float a = j.lineDensity * edge(bandAt - j.lineHeight - length) * edge(length - bandAt);
            fo = a + fo * (1 - a), gs = 0.30f * a + gs * (1 - a), fb *= 1 - a, there = std::max(there, a / j.lineDensity);
        }
        if (!j.tights)
            keep = j.banded ? edge(length - (bandAt - j.bandHeight)) : 1;
        if (j.banded)
            lay(j.band, turn * j.repeats, (bandAt - length) / j.bandHeight, true, false, 1, j.bandFabric, 0);
        float seamFrom = top + j.seamFrom;
        if (j.seamed && length > seamFrom)
            lay(j.seam, 0.5f + around(j.seamAt) / j.seamWidth, length / j.seamWidth / 8, false, true, edge(seamFrom - length), true, -1);
        if (j.lonePiece)
            lay(j.piece, 0.5f + around(j.pieceAt) / j.pieceWidth, 0.5f - (length - (bandAt - j.pieceDrop)) / j.pieceHeight, false, false, 1, false, 2);
        if (j.garter)
            for (float s : j.straps) {
                float across = around(s);
                lay(j.strap, 0.5f + across / j.strapWidth, length / j.strapRepeat, false, true, edge(bandAt - 1 - length), false, 1);
                lay(j.piece, 0.5f + across / j.pieceWidth, 0.5f - (length - (bandAt - 1)) / j.pieceHeight, false, false, 1, false, 2);
            }
        keep *= 1 - gone;
    }
    if (j.waist > 0 && l.length == StockingLength::Tights && !l.body) // with a body: cut above, where the body's starts
        keep *= edge(length - j.waist);
    if (j.foot > 0) { // footless: it stops at the line with a hem, the band's trim upside down in the fabric's color
        float h = length - j.foot;
        keep *= std::clamp(0.5f + h / j.soft, 0.0f, 1.0f);
        float within = std::clamp(0.5f + h / j.soft, 0.0f, 1.0f) * std::clamp(0.5f - (h - j.hemHeight) / j.soft, 0.0f, 1.0f);
        if (within > 0) {
            float u = turn * j.repeats, v = h / j.hemHeight;
            float a = stocking_lib::sample(j.footHem.opacity, u, v, true, false) * within;
            ht = stocking_lib::sample(j.footHem.height, u, v, true, false) * a + ht * (1 - a);
            gs = stocking_lib::sample(j.footHem.gloss, u, v, true, false) * a + gs * (1 - a);
            fo = std::max(fo, a), fb *= 1 - a, there = std::max(there, a);
        }
    }
    if (trims)
        return *trims = there;
    // over a body the fabric goes on above the legs: pulled as the torso is (body_stretch) by the hips' top, in the body's own denier
    // when it is the same cloth, so the two meet in one density
    float legs = zone >= 0 ? 0 : l.body ? ramp(kStretchEnd, kStretchEnd - 8, length) : 1;
    float denier = stretched_denier(l.denier, l.stretch * legs, j.rings.data(), length, radius);
    if (const float body = zone >= 0 ? l.stretch : body_stretch(l); legs < 1 && body > 0)
        denier *= std::pow(kRestR / (zone >= 0 ? ring : torso_ring(j.torso.data(), length)), kPull * body * (1 - legs));
    if (zone < 0 && legs < 1 && l.ownBody && l.bodyLook.material == l.material && l.bodyLook.pattern == l.pattern)
        denier *= std::pow(l.bodyLook.denier / l.denier, 1 - legs);
    float af = layer_opacity(denier, j.fabric.ready() ? j.fabric.gain : 1, fabricDensity * keep);
    float ap = j.pattern.ready() ? (j.pattern.ground ? layer_opacity(denier, j.pattern.gain, patternDensity * keep) : patternDensity * keep) : 0;
    float a = 1 - (1 - af) * (1 - ap), ks = 1 - j.cutShade * (o + fo > 0 ? (o + 0.3f * fo) / (o + fo) : 1) * (1 - ht);
    const float *motif = stocking_motif(l);
    float strapShare = o > 0 ? os / o : 0, pieceShare = o > 0 ? op / o : 0, bandShare = l.partColors && fo > 0 ? fb / fo : 0;
    for (int i = 0; i < 3; i++) {
        float fabric = l.rgb[i] * 255, pattern = motif[i] * 255;
        float c = a > 0 ? (fabric * fs * af * (1 - ap) + pattern * ps * ap) / a : fabric;
        float part = l.partColors ? 255 * (l.parts[0][i] * (1 - strapShare - pieceShare) + l.parts[1][i] * strapShare + l.parts[2][i] * pieceShare)
                                   : pattern;
        c = c * (1 - o) + part * ks * o; // a trim in its parts' colors (else the pattern's)
        float band = fabric * (1 - bandShare) + l.parts[0][i] * 255 * bandShare;
        color[i] = c * (1 - fo) + band * (j.cut ? ks : 1) * fo; // a fabric-colored band (the band's color with part colors)
    }
    if (specular) { // gray, as all of RE6's specular maps are (RE5 tinted it with the stocking's hue)
        float share = ap * (1 - o) * (1 - fo), trim = o > fo ? o : fo;
        float g = ((fg * (1 - share) + pg * share) * (1 - trim) + gs * 255 * trim) * j.glossLevel * kGlossScale;
        specular[0] = specular[1] = specular[2] = std::min(255.0f, g);
    }
    if (relief)
        *relief = (j.fabric.relief * fh + j.pattern.relief * ph) * keep + j.cutRelief * ht * std::max(o, fo);
    a = 1 - (1 - a) * (1 - fo);
    return a > o ? a : o;
}

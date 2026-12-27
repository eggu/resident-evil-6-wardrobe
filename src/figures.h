// Figures (the Special Features figure viewer) wearing another costume of the same character (RE5 Wardrobe's Costumes
// tab). BH6.exe 1.0.6, figure loader 0x58ce30: the table at 0x172f0b8 (rows of u16 figure, kind, a, b; 0x270f ends
// it; read by that loader only) names what each figure loads through the game's own loader 0x58a350, which takes
// kind << 24 | a << 8 | b. Kind 1 is a player costume (a: character, b: costume byte), opened as the uPl... archives
// the game plays with, so a costume's mod, outfit and colors already show on its figure. Then the figure archive
// nativePC\arc\DX9\figNN.arc and its scheduler data\fig\figNN\fig_main (SDL) name the models it draws by path: a
// resource reference is the type hash (u32) and a NUL-terminated path.
// A figure wears costume j instead of k: the row's costume byte becomes j, and fig_main's model and material paths of
// k's archives become j's, by role (body, head, accessory head, left and right hand: the same length, plNNNN), so the
// SDL keeps its layout. A material named with a texture set's state (pl0420_0) needs j's material of that state. Every
// other path the SDL names under the character's folder must be in j's archives or the figure archive itself (fig68
// carries EX1's hands for its EX2 body). Kind 11 rows stay as they are: they bring the
// shipped costume's archives with the event face the figure names (data\event\face\pl0100\cs_pl0100). Pure: tests/test_figures.cpp.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "arc.h"
#include "costumes.h"

namespace figures {

static const uint32_t kMrlType = 0x2749c8a8, kSdlType = 0x4c0db839;
static const uint16_t kTableEnd = 0x270f, kPlayer = 1;
struct Row {
    uint16_t figure, kind, a, b;
};
// The rows of the table (at most `max`), up to its end mark.
inline std::vector<Row> rows_of(const uint16_t *table, size_t max) {
    std::vector<Row> out;
    for (size_t i = 0; i < max && table[i * 4] < kTableEnd; i++)
        out.push_back(Row{table[i * 4], table[i * 4 + 1], table[i * 4 + 2], table[i * 4 + 3]});
    return out;
}

struct Ref {
    size_t at; // the path's first byte in the SDL
    uint32_t type;
    std::string path;
};
// The model and material references of an SDL whose path starts with `prefix` ("data\chara\pl\pl0100\").
inline std::vector<Ref> refs_of(const std::vector<uint8_t> &sdl, const std::string &prefix) {
    std::vector<Ref> out;
    for (size_t i = 4; i + prefix.size() < sdl.size(); i++) {
        if (memcmp(sdl.data() + i, prefix.data(), prefix.size()))
            continue;
        uint32_t type;
        memcpy(&type, sdl.data() + i - 4, 4);
        size_t end = i;
        while (end < sdl.size() && sdl[end])
            end++;
        if ((type == kModelType || type == kMrlType) && end < sdl.size())
            out.push_back(Ref{i, type, std::string((const char *)sdl.data() + i, end - i)});
        i = end;
    }
    return out;
}

static const int kRoles = 5; // body, head, accessory head, left hand, right hand: the archives' order (parts.h)
// The paths to write for a figure of costume `from` worn as `to`: from's model paths by role (empty: none) mapped to
// to's. `have`: lower-case "type|path" of every model and real (not stub) material in to's archives and the figure
// archive. False with the reason in `why` when a reference cannot be met.
inline bool plan_paths(const std::vector<Ref> &refs, const std::string (&from)[kRoles], const std::string (&to)[kRoles],
                       const std::set<std::string> &have, std::map<std::string, std::string> &out, std::string &why) {
    out.clear();
    auto key = [](uint32_t type, const std::string &path) { return std::to_string(type) + "|" + lower(path); };
    for (const Ref &r : refs) {
        std::string want = r.path;
        for (int k = 0; k < kRoles; k++) {
            const std::string &f = from[k];
            if (f.empty() || lower(r.path).compare(0, f.size(), lower(f)))
                continue;
            std::string tail = r.path.substr(f.size()); // "" or a state "_0"
            if (!tail.empty() && !(tail.size() == 2 && tail[0] == '_' && tail[1] >= '0' && tail[1] <= '9'))
                continue;
            if (to[k].size() != f.size())
                return why = "the costume has no " + std::string(k == 0 ? "body" : "part") + " model of that kind", false;
            want = to[k] + tail;
            break;
        }
        if (!have.count(key(r.type, want))) // a body's own MRL may be a stub: the game takes the texture set's then
            return why = "the costume lacks " + want + (r.type == kMrlType ? " (material)" : ""), false;
        if (want != r.path)
            out[r.path] = want;
    }
    return true;
}
// fig_main with the paths replaced in place (same length); false when one is not.
inline bool rewrite(std::vector<uint8_t> &sdl, const std::vector<Ref> &refs, const std::map<std::string, std::string> &paths) {
    for (const Ref &r : refs) {
        auto it = paths.find(r.path);
        if (it == paths.end())
            continue;
        if (it->second.size() != r.path.size())
            return false;
        memcpy(sdl.data() + r.at, it->second.data(), r.path.size());
    }
    return true;
}

// ---- The viewer's idle spin (figures.cpp viewer_switch) ----
static const float kGameDelay = 10, kDelayMax = 60, kSpeedMin = 0.25f, kSpeedMax = 4; // seconds; times the game's 0.3 degrees a frame
// A number of the INI kept in its range; `usual` for none or one that is no number.
inline float setting(const std::string &text, float low, float high, float usual) {
    char *end = nullptr;
    const float v = strtof(text.c_str(), &end);
    return end == text.c_str() || !std::isfinite(v) ? usual : v < low ? low : v > high ? high : v;
}
struct Spin {
    float turn = 0, step = 0, timer = 0; // as the last frame left them; step: how far the game itself turned the figure
};
// One frame of the viewer: its angle (degrees) and idle timer (seconds left), made as chosen. The game sets the timer
// to exactly 10 when a figure opens or the player turns it, and adds the same step a frame once it has run out.
inline void spin_frame(Spin &s, float &turn, float &timer, bool on, float speed, float delay) {
    if (!on)
        timer = kGameDelay;
    const bool counted = s.timer > kGameDelay && s.timer < kGameDelay + 0.5f; // a longer delay passing 10 by itself
    const bool turned = timer == kGameDelay && !counted;
    if (on && (turned || timer > delay))
        timer = delay;
    float step = turn - s.turn;
    step += step < -180 ? 360 : 0; // the game keeps the angle below 360
    if (turned || timer > 0 || step <= 0 || step > 45)
        step = 0;
    if (step > 0 && std::fabs(step - s.step) < 0.001f) // the same as before: the spin, not a turn by hand running out
        turn += step * (speed - 1);
    s = Spin{turn, step, timer};
}

} // namespace figures

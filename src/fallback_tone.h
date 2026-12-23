// The game's fallback pixel shader (a draw with no shader permutation gets its fallback technique: root.arc's ps_3_0
// 33acd23d, 736 bytes: the albedo times the HDR factor c1.x, sRGB-encoded, no light) shows a missing permutation as a
// full-bright glow; it reads like a development marker. Pure part (tests/test_fallback_tone.cpp): the same shader with
// the albedo scaled by a fixed brightness instead of c1.x. Same length: both reads of c1.xxxx become c4.zzzz, and
// c4.z (an unused 0 of `def c4`) holds the brightness.
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

inline uint32_t tone_fnv(const uint8_t *p, size_t n) { // the hash the draw records name shaders by
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++)
        h = (h ^ p[i]) * 16777619u;
    return h;
}
static const uint32_t kFallbackPs = 0x33acd23d;

// The patched shader, or empty when `code` is not that shader's layout (2 reads of c1.xxxx and a `def c4`).
inline std::vector<uint8_t> toned_fallback(const std::vector<uint8_t> &code, float brightness) {
    std::vector<uint8_t> out = code;
    if (out.size() < 8 || out.size() % 4)
        return {};
    auto word = [&](size_t i) {
        uint32_t v;
        memcpy(&v, &out[i * 4], 4);
        return v;
    };
    auto set = [&](size_t i, uint32_t v) { memcpy(&out[i * 4], &v, 4); };
    auto reg_type = [](uint32_t t) { return ((t >> 28) & 7) | (((t >> 11) & 3) << 3); };
    size_t n = out.size() / 4, i = 1, reads = 0;
    bool def = false;
    while (i < n) {
        uint32_t tok = word(i);
        if (tok == 0x0000ffff)
            break;
        uint32_t op = tok & 0xffff;
        if (op == 0xfffe) { // comment (the constant table)
            i += 1 + ((tok >> 16) & 0x7fff);
            continue;
        }
        size_t len = (tok >> 24) & 0xf;
        if (i + len >= n)
            return {};
        if (op == 0x51) { // def c#, x, y, z, w
            uint32_t dst = word(i + 1);
            if (reg_type(dst) == 2 && (dst & 0x7ff) == 4) {
                uint32_t z;
                memcpy(&z, &brightness, 4);
                set(i + 4, z), def = true;
            }
        } else if (op != 0x1f) { // not dcl: sources after the destination
            for (size_t k = 2; k <= len; k++) {
                uint32_t t = word(i + k);
                if (reg_type(t) == 2 && (t & 0x7ff) == 1 && ((t >> 16) & 0xff) == 0x00) { // c1.xxxx (-c1.x in the mad)
                    set(i + k, (t & ~0x00ff07ffu) | 4u | (0xaau << 16)); // c4.zzzz, its modifier kept
                    reads++;
                }
            }
        }
        i += 1 + len;
    }
    return def && reads == 2 ? out : std::vector<uint8_t>();
}

// RE6 shader keys (pure; tests/test_shader_key.cpp). A draw's shader is looked up by a key hashed from words: the
// vertex format, the pass and the technique, then option words (an option's id and value). 0x10f82a0 is the hash, a
// 32-bit FNV-1 over each word xor 0x14da14da, byte by byte; 0x10f8620 compares this low half only.
#pragma once
#include <cstddef>
#include <cstdint>

inline uint32_t shader_key(const uint32_t *words, size_t count, uint32_t seed) {
    uint32_t h = seed;
    for (size_t i = 0; i < count; i++) {
        uint32_t x = words[i] ^ 0x14da14da;
        for (int b = 0; b < 4; b++)
            h = (h * 0x1000193u) ^ ((x >> (8 * b)) & 0xff);
    }
    return h;
}

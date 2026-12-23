// Host test of src/shader_key.h: the game's hash written out register by register (0x10f82a0), and two keys the game
// logged with their words (2-2, 2026-11-28).
#include "../src/shader_key.h"
#include <cassert>
#include <cstdio>
#include <vector>

static uint32_t reference(const uint32_t *w, size_t n, uint32_t eax) {
    for (size_t i = 0; i < n; i++) {
        uint32_t ecx = w[i] ^ 0x14da14da;
        eax *= 0x1000193;
        uint32_t ebx = (ecx & 0xff) ^ eax;
        ebx *= 0x1000193;
        ebx ^= (ecx >> 8) & 0xff;
        ebx *= 0x1000193;
        eax = ((ecx >> 16) & 0xff) ^ ebx;
        eax *= 0x1000193;
        eax ^= ecx >> 24;
    }
    return eax;
}

int main() {
    const uint32_t words[] = {0x5fb0e000, 0x62b2d001, 0x108cf002, 0x8b800000, 0x12345000, 0xabcde000};
    for (size_t n = 0; n <= 6; n++)
        assert(shader_key(words, n, 0x811c9dc5) == reference(words, n, 0x811c9dc5));
    std::vector<uint32_t> body = {0x64593000, 6, 0x79ffd000, 0x21d7b000, 0xe06ea000, 0x37aae000, 0x52b11000, 0x039c0000,
                                  0x4934a000, 0x8ab01000, 0x45ef7000, 0x5d44b000, 0x9eb75000, 0xb2a90000, 0x94ec7000, 0x22660003,
                                  0x75a53003, 0x835c4000, 0x5dc9f000, 0x7cfee000, 0xe340b000, 0xcd06f000, 0x57c1c000, 0xae5e8000,
                                  0x920d5000, 0x5dbdd000, 0x31c2c000, 0x9d17c000, 0xe82bd000, 0x33d83000, 0x0ed1b005};
    assert(shader_key(body.data(), body.size(), 0x811c9dc5) == 0xfd12a9ac); // the shirt body's first miss
    std::vector<uint32_t> piece = body;
    piece[0] = 0x14d40000;
    assert(shader_key(piece.data(), piece.size(), 0x811c9dc5) == 0xf9192977); // the same words in the piece's format
    puts("test_shader_key: ok");
}

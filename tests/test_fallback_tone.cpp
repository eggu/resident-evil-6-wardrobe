// Host test of src/fallback_tone.h on a made ps_3_0 stream with the fallback shader's layout: a def c4 with a free z,
// mad r1, r0, -c1.x, r1.y and mul r0, r0, c1.x (the two reads of the HDR factor).
#include "../src/fallback_tone.h"
#include <cassert>
#include <cstdio>

int main() {
    const uint32_t words[] = {
        0xffff0300,                                                 // ps_3_0
        0x0000fffe, 0x00000000,                                     // a comment
        0x05000051, 0xa00f0004, 0x3f870a3d, 0xbd6147ae, 0x00000000, 0x00000000, // def c4
        0x0200001f, 0x80000005, 0x90030000,                         // dcl texcoord v0.xy
        0x04000004, 0x80070001, 0x80e40000, 0xa1000001, 0x80550001, // mad r1.xyz, r0, -c1.x, r1.y
        0x03000005, 0x80070000, 0x80e40000, 0xa0000001,             // mul r0.xyz, r0, c1.x
        0x0000ffff};
    std::vector<uint8_t> code((const uint8_t *)words, (const uint8_t *)words + sizeof words);
    std::vector<uint8_t> t = toned_fallback(code, 0.5f);
    assert(t.size() == code.size());
    uint32_t w[sizeof words / 4];
    memcpy(w, t.data(), t.size());
    float z;
    memcpy(&z, &w[7], 4);
    assert(z == 0.5f && w[15] == 0xa1aa0004 && w[20] == 0xa0aa0004); // -c4.z and c4.z
    for (size_t i = 0; i < sizeof words / 4; i++)
        if (i != 7 && i != 15 && i != 20)
            assert(w[i] == words[i]);
    std::vector<uint8_t> other = code;
    other[4 * 20] = 0x02; // the mul reads c2: not the fallback layout
    assert(toned_fallback(other, 0.5f).empty());
    puts("test_fallback_tone: ok");
}

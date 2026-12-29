// The names of the shortcut keys in the INI ([Keys]) and the panel, and back (no Windows calls; tests/test_keys.cpp).
#pragma once
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace keys {
inline constexpr unsigned kF1 = 0x70, kF24 = 0x87, kShift = 0x10, kControl = 0x11, kAlt = 0x12, kEscape = 0x1b, kIme = 0xe5, kPacket = 0xe7; // Windows' virtual keys
struct Sign {
    char sign;
    unsigned key;
};
inline constexpr Sign kSigns[] = {{'-', 0xbd}, {'=', 0xbb}, {'[', 0xdb}, {']', 0xdd}, {',', 0xbc}, {'.', 0xbe}};
// F1-F24, a letter, a digit, one of the signs or 0x and a virtual key's number; 0: none of them.
inline unsigned parse(const char *name) {
    if ((name[0] == 'F' || name[0] == 'f') && name[1]) {
        const int n = atoi(name + 1);
        if (n >= 1 && n <= 24)
            return kF1 + n - 1;
    }
    for (const Sign &s : kSigns)
        if (name[0] == s.sign && !name[1])
            return s.key;
    if (name[0] && !name[1] && isalnum((unsigned char)name[0]))
        return (unsigned)toupper((unsigned char)name[0]);
    if (name[0] == '0' && (name[1] == 'x' || name[1] == 'X')) {
        char *end;
        const unsigned long v = strtoul(name, &end, 16);
        if (!*end && v > 0 && v < 0xff)
            return (unsigned)v;
    }
    return 0;
}
inline std::string name(unsigned key) { // parse reads it back
    char text[8];
    if (key >= kF1 && key <= kF24)
        return snprintf(text, sizeof text, "F%u", key - kF1 + 1), text;
    for (const Sign &s : kSigns)
        if (key == s.key)
            return std::string(1, s.sign);
    if ((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z'))
        return std::string(1, (char)key);
    return snprintf(text, sizeof text, "0x%02X", key), text;
}
// Whether a key pressed for a shortcut can be one: no mouse button, no key held to change another, not Esc (it cancels),
// none of the numbers that stand for a key an IME or a program typed.
inline bool bindable(unsigned key) {
    return key > 0x06 && key < 0xff && key != kShift && key != kControl && key != kAlt && key != kEscape && key != kIme && key != kPacket && (key < 0xa0 || key > 0xa5) && key != 0x5b && key != 0x5c;
}
} // namespace keys

// Host checks of src/keys.h: every key a shortcut can be is written so that it is read back, and what is none.
#undef NDEBUG
#include <cassert>
#include "../src/keys.h"

int main() {
    for (unsigned key = 1; key < 0x100; key++)
        if (keys::bindable(key))
            assert(keys::parse(keys::name(key).c_str()) == key);
    assert(keys::name(0x77) == "F8" && keys::name(0xbd) == "-" && keys::name(0xbb) == "=" && keys::name('K') == "K" && keys::name(0x21) == "0x21");
    assert(keys::parse("f8") == 0x77 && keys::parse("F") == 'F' && keys::parse("F25") == 0 && keys::parse("k") == 'K' && keys::parse("off") == 0 && keys::parse("") == 0);
    for (unsigned key : {0u, 0x01u, 0x02u, 0x10u, 0x11u, 0x12u, 0x1bu, 0x5bu, 0xa0u, 0xe5u, 0xe7u, 0xffu}) // none, the mouse, Shift, Ctrl, Alt, Esc, Windows, left Shift, an IME's, a program's
        assert(!keys::bindable(key));
    printf("keys ok\n");
}

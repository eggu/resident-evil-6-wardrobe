// The game's fallback pixel shader drawn dimmer (fallback_tone.h): IDirect3DDevice9::SetPixelShader (vtable 107) is
// chained at the first Present; each pixel shader the game sets is looked at once (its code's hash), and the fallback
// one is replaced by the toned copy, made on the same device. Every other shader passes as it is.
#include <d3d9.h>
#include <mutex>
#include <unordered_map>
#include "wardrobe.h"
#include "fallback_tone.h"

typedef HRESULT(WINAPI *SetPsFn)(IDirect3DDevice9 *, IDirect3DPixelShader9 *);
static SetPsFn originalSetPs;
static std::mutex lock;
// What is known of each shader the game sets: not the fallback (empty code), or the fallback with its code and the
// toned copy made at `bright` percent ([Cutscene] Brightness; a change remakes it). ponytail: a freed fallback
// shader's address reused by another shader would be swapped too; key by code if that ever shows.
struct Seen {
    std::vector<uint8_t> code;
    IDirect3DPixelShader9 *copy = nullptr;
    int bright = -1;
};
static std::unordered_map<IDirect3DPixelShader9 *, Seen> seen;
static unsigned toned = 0;

static Seen look(IDirect3DPixelShader9 *ps) {
    Seen s;
    UINT size = 0;
    if (FAILED(ps->GetFunction(nullptr, &size)) || size != 736)
        return s;
    std::vector<uint8_t> code(size);
    if (SUCCEEDED(ps->GetFunction(code.data(), &size)) && tone_fnv(code.data(), size) == kFallbackPs) {
        s.code = code;
        log_line("Fallback shader found");
    }
    return s;
}
static IDirect3DPixelShader9 *toned_copy(IDirect3DDevice9 *device, Seen &s) {
    int bright = tone_brightness();
    if (s.bright == bright)
        return s.copy;
    s.copy = nullptr, s.bright = bright; // ponytail: the old copy is kept (it may still be set; 1 KB per slider change)
    std::vector<uint8_t> patched = toned_fallback(s.code, bright / 100.0f);
    if (patched.empty() || FAILED(device->CreatePixelShader((const DWORD *)patched.data(), &s.copy)) || !s.copy) {
        s.copy = nullptr;
        log_line("Fallback shader: the toned copy could not be made; the game's is used");
    } else
        toned++;
    return s.copy;
}
static HRESULT WINAPI set_ps(IDirect3DDevice9 *device, IDirect3DPixelShader9 *ps) {
    if (ps) {
        std::lock_guard<std::mutex> guard(lock);
        auto it = seen.find(ps);
        if (it == seen.end())
            it = seen.emplace(ps, look(ps)).first;
        if (!it->second.code.empty() && tone_enabled())
            if (IDirect3DPixelShader9 *copy = toned_copy(device, it->second))
                ps = copy;
    }
    return originalSetPs(device, ps);
}
std::string fallback_tone_status() { return !tone_enabled() ? "fallback shader as the game draws it" : toned ? "fallback shader toned" : "fallback shader not seen yet"; }
// Called at the first Present.
void install_fallback_tone(IDirect3DDevice9 *device) {
    void **slot = &(*(void ***)device)[107];
    DWORD old, tmp;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_EXECUTE_READWRITE, &old))
        return log_line("Fallback shader: SetPixelShader not chained");
    originalSetPs = (SetPsFn)*slot;
    bool ok = InterlockedCompareExchangePointer(slot, (void *)set_ps, (void *)originalSetPs) == (void *)originalSetPs;
    VirtualProtect(slot, sizeof(void *), old, &tmp);
    log_line(ok ? "Fallback shader: SetPixelShader chained" : "Fallback shader: SetPixelShader not chained");
}

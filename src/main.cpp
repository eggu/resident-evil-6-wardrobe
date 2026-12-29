// RE6 Wardrobe: story costumes, costume mods and part colors for Resident Evil 6 Steam (BH6.exe, 2013 build). This file holds the
// settings, input capture while the panel is open and the D3D9 Present/Reset chain (same structure as the other RE6 mods).
#include "wardrobe.h"
#include "keys.h"
#include "resolve.h"
#include "scene_cloth.h"
#include <d3d9.h>
#include <dinput.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include "MinHook.h"
#include "imgui.h"
#include "imgui_impl_dx9.h"
#include "imgui_impl_win32.h"
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

const char *const kVersion = "RE6 Wardrobe 1.2.0";
static const unsigned kRendererDevice = 0x100;

static CRITICAL_SECTION settingsLock, guiLock;
static std::atomic<uint8_t> storyChoice[kCharacters];
static std::map<int, std::string> modChoice; // settingsLock
typedef std::vector<std::pair<std::string, std::string>> IniRows;
static std::map<std::string, IniRows> sections; // settingsLock: [Parts ...], [Tint ...], [Panel], [Preset]
static IniRows legacyParts;
static std::atomic<bool> deborahOutfit{true}; // [Story] DeborahOutfit
static std::atomic<bool> toneEnabled{true}; // [Cutscene] ToneFallback: the fallback shader drawn toned (fallback_tone.cpp)
static std::atomic<int> toneBrightness{35}; // [Cutscene] Brightness: its albedo scale in percent
static std::atomic<bool> shadersApprox{true}; // [Shaders] Approximate (no panel row: on unless the INI turns it off)
static wchar_t iniPath[MAX_PATH + 32], logPath[MAX_PATH + 32];
static char panelKeyName[32] = "F8";
static wchar_t folder[MAX_PATH];
static unsigned panelKey = VK_F8;
static struct FigureKey { // the figure viewer: the mod before or after the one worn
    const char *setting;
    int step;
    char name[32];
    unsigned key; // 0: off
} figureKeys[] = {{"PreviousModKey", -1, "-", VK_OEM_MINUS}, {"NextModKey", 1, "=", VK_OEM_PLUS}};
static LONG panel = 0;
static volatile LONG binding = kKeyNone, pressedKey = 0; // Settings tab: the shortcut waiting for its new key; the key pressed (window proc)
static bool bindingTaken;
static HWND gameWindow;
static WNDPROC oldWndProc;
static bool guiReady = false, guiAttempted = false, inputReady = false;

void log_line(const char *line) {
    static std::mutex writing; // two at once would write over each other
    std::lock_guard<std::mutex> hold(writing);
    FILE *f = _wfopen(logPath, L"ab");
    if (f) {
        fprintf(f, "[%lu] %s\n", GetTickCount(), line);
        fclose(f);
    }
}
const char *panel_key_name() { return panelKeyName; }
const char *figure_key_name(int step) { return figureKeys[step > 0].name; }
bool tone_enabled() { return toneEnabled; }
void set_tone_enabled(bool on) { toneEnabled = on; }
int tone_brightness() { return toneBrightness; }
void set_tone_brightness(int percent) { toneBrightness = percent < 5 ? 5 : percent > 200 ? 200 : percent; }
static int clothAtCuts; // [Cutscene] ClothAtCuts: read once, at the start
int cloth_at_cuts() { return clothAtCuts; }
bool shaders_approx() { return shadersApprox; }
std::wstring game_folder() { return folder; }
uint8_t saved_story_choice(int c) { return c >= 0 && c < kCharacters ? storyChoice[c].load() : kGameDefault; }
// The choice the game uses: none until every stage has full shader packages (shader_pack.h), else costumes from other
// stages draw black or with missing parts.
bool deborah_outfit() { return deborahOutfit; }
void set_deborah_outfit(bool on) {
    deborahOutfit = on;
    parts_changed(); // the files with her in them, made or left out
}
uint8_t chosen_costume(int c) { return story_shaders_ready() ? saved_story_choice(c) : kGameDefault; }
uint8_t story_choice(int c) { return carrying_deborah(c) ? kGameDefault : chosen_costume(c); }
void set_story_choice(int c, uint8_t costume) {
    if (c >= 0 && c < kCharacters && storyChoice[c].exchange(costume) != costume)
        parts_changed(); // a cutscene face's hair follows the costume worn (cutscene_hair)
}
std::map<int, std::string> mod_choices() {
    EnterCriticalSection(&settingsLock);
    std::map<int, std::string> out = modChoice;
    LeaveCriticalSection(&settingsLock);
    return out;
}
std::map<int, std::string> mod_selection() { return worn_selection(mod_choices(), mod_draws()); }
// ---- Sections kept for parts.cpp and the panel (RE5 Wardrobe's GetPrivateProfile* rows) ----
IniRows ini_rows(const std::string &section) {
    EnterCriticalSection(&settingsLock);
    auto it = sections.find(section);
    IniRows out = it == sections.end() ? IniRows() : it->second;
    LeaveCriticalSection(&settingsLock);
    return out;
}
std::string ini_get(const std::string &section, const std::string &key) {
    for (const auto &r : ini_rows(section))
        if (r.first == key)
            return r.second;
    return {};
}
void ini_put(const std::string &section, const std::string &key, const std::string *value) {
    EnterCriticalSection(&settingsLock);
    IniRows &rows = sections[section];
    auto it = std::find_if(rows.begin(), rows.end(), [&](const std::pair<std::string, std::string> &r) { return r.first == key; });
    if (it != rows.end() && value)
        it->second = *value;
    else if (it != rows.end())
        rows.erase(it);
    else if (value)
        rows.emplace_back(key, *value);
    if (rows.empty())
        sections.erase(section);
    LeaveCriticalSection(&settingsLock);
}
void ini_replace(const std::string &section, const IniRows &rows) {
    EnterCriticalSection(&settingsLock);
    if (rows.empty())
        sections.erase(section);
    else
        sections[section] = rows;
    LeaveCriticalSection(&settingsLock);
}
void keep_legacy_parts(const IniRows &rows) { // lines whose costume has no part data yet stay for a later start
    EnterCriticalSection(&settingsLock);
    legacyParts.insert(legacyParts.end(), rows.begin(), rows.end());
    LeaveCriticalSection(&settingsLock);
}
IniRows take_legacy_parts() {
    EnterCriticalSection(&settingsLock);
    IniRows out;
    out.swap(legacyParts);
    LeaveCriticalSection(&settingsLock);
    return out;
}
void set_mod_selection(int c, uint8_t costume, const std::string &variant) {
    EnterCriticalSection(&settingsLock);
    if (variant.empty())
        modChoice.erase(c << 8 | costume);
    else
        modChoice[c << 8 | costume] = variant;
    LeaveCriticalSection(&settingsLock);
}

// ---- Memory access ----
// ponytail: no region cache; only a few reads per player load and per panel frame.
static uintptr_t imageStart, imageEnd;
bool readable(const void *p, size_t n) {
    uintptr_t start = (uintptr_t)p, end = start + n;
    if (start < 0x10000 || end < start)
        return false;
    if (start >= imageStart && end <= imageEnd)
        return true;
    // Only probe ranges outside the game image; boundary checks keep their page query.
    if (imageEnd && (start >= imageEnd || end <= imageStart))
        return !IsBadReadPtr(p, n);
    MEMORY_BASIC_INFORMATION m;
    if (!VirtualQuery(p, &m, sizeof m) || m.State != MEM_COMMIT || (m.Protect & (PAGE_NOACCESS | PAGE_GUARD)))
        return false;
    return end <= (uintptr_t)m.BaseAddress + m.RegionSize;
}
static void find_image() {
    BYTE *base = (BYTE *)GetModuleHandle(nullptr);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    imageStart = (uintptr_t)base;
    imageEnd = imageStart + nt->OptionalHeader.SizeOfImage;
}

// ---- INI (UTF-8, so mod folder names in any language survive) ----
static std::string trim(std::string s) {
    while (!s.empty() && isspace((unsigned char)s.back()))
        s.pop_back();
    size_t i = 0;
    while (i < s.size() && isspace((unsigned char)s[i]))
        i++;
    return s.substr(i);
}
static int character_by_key(const std::string &key) {
    for (int c = 0; c < kCharacters; c++)
        if (lower(key) == lower(kCharacterInfo[c].key))
            return c;
    return -1;
}
static void load_settings() {
    for (auto &c : storyChoice)
        c = kGameDefault;
    FILE *f = _wfopen(iniPath, L"rb");
    if (!f)
        return log_line("No INI yet; using defaults");
    char buffer[4096];
    std::string section, original;
    while (fgets(buffer, sizeof buffer, f)) {
        std::string line = trim(buffer);
        if (line.compare(0, 3, "\xef\xbb\xbf") == 0)
            line = line.substr(3);
        if (line.empty() || line[0] == ';')
            continue;
        if (line[0] == '[') {
            section = lower(line);
            original = line.size() > 2 && line.back() == ']' ? line.substr(1, line.size() - 2) : line;
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        if (section == "[keys]" && lower(key) == "panelkey") {
            if (unsigned parsed = keys::parse(value.c_str())) {
                panelKey = parsed;
                snprintf(panelKeyName, sizeof panelKeyName, "%s", value.c_str());
            } else
                log_line("PanelKey not understood; using F8");
        } else if (section == "[keys]") {
            for (FigureKey &k : figureKeys)
                if (lower(key) == lower(k.setting)) {
                    const bool off = lower(value) == "off";
                    const unsigned parsed = off ? 0 : keys::parse(value.c_str());
                    if (off || parsed)
                        k.key = parsed, snprintf(k.name, sizeof k.name, "%s", value.c_str());
                    else
                        log_line((std::string(k.setting) + " not understood; using " + k.name).c_str());
                }
        } else if (section == "[story]" && lower(key) == "method") {
            // 0.3.2 test builds wrote Method=class|archive; only the class switch remains
        } else if (section == "[story]" && lower(key) == "deborahoutfit") {
            deborahOutfit = atoi(value.c_str()) != 0;
        } else if (section == "[story]") {
            int c = character_by_key(key);
            if (c >= 0)
                storyChoice[c] = parse_choice(c, value);
        } else if (section == "[mods]" && !value.empty()) {
            size_t dot = key.find('.');
            int c = dot == std::string::npos ? -1 : character_by_key(key.substr(0, dot));
            uint8_t costume = c < 0 ? kGameDefault : parse_choice(c, key.substr(dot + 1));
            if (costume != kGameDefault)
                set_mod_selection(c, costume, value);
        } else if (section == "[parts]") { // 0.2.0: Character.Costume.Part=r,g,b, moved by parts.cpp
            legacyParts.emplace_back(key, value);
        } else if (kept_section(original)) {
            sections[original].emplace_back(key, value);
        } else if (section == "[cutscene]" && lower(key) == "tonefallback") {
            toneEnabled = atoi(value.c_str()) != 0;
        } else if (section == "[cutscene]" && lower(key) == "brightness") {
            set_tone_brightness(atoi(value.c_str()));
        } else if (section == "[cutscene]" && lower(key) == "clothatcuts") {
            for (const auto &s : scene_cloth::kSettlings)
                if (lower(value) == lower(s.name))
                    clothAtCuts = (int)(&s - scene_cloth::kSettlings);
        } else if (section == "[shaders]" && lower(key) == "approximate") {
            shadersApprox = atoi(value.c_str()) != 0;
        } else if (section == "[cache]" && lower(key) == "limitmb") {
            set_cache_limit_mb(atoi(value.c_str()));
        }
    }
    fclose(f);
}
void save_settings() {
    std::map<int, std::string> mods = mod_choices(); // "(shuffle)" kept, not the mod drawn
    FILE *f = _wfopen(iniPath, L"wb");
    if (!f)
        return log_line("Could not write the INI");
    fprintf(f, "[Keys]\r\n; Opens the panel: F1-F24 or a single letter/digit (also in the panel: Settings, Shortcuts)\r\nPanelKey=%s\r\n"
               "; In the figure viewer, the previous and the next mod: the same keys, one of - = [ ] , . or off\r\nPreviousModKey=%s\r\nNextModKey=%s\r\n"
               "[Story]\r\n; Campaign costume per character: Game (the game's choice) or a costume name\r\n", panelKeyName, figureKeys[0].name, figureKeys[1].name);
    for (int c = 0; c < kCharacters; c++)
        fprintf(f, "%s=%s\r\n", kCharacterInfo[c].key, format_choice(c, storyChoice[c]).c_str());
    fprintf(f, "; 1: Helena keeps her chosen costume while she carries Deborah (Leon 2-6)\r\nDeborahOutfit=%d\r\n", deborahOutfit.load() ? 1 : 0);
    fprintf(f, "[Mods]\r\n; Character.Costume=mod folder below Wardrobe\\_mods\r\n");
    for (const auto &m : mods)
        fprintf(f, "%s.%s=%s\r\n", kCharacterInfo[m.first >> 8].key, format_choice(m.first >> 8, m.first & 0xff).c_str(), m.second.c_str());
    EnterCriticalSection(&settingsLock);
    std::map<std::string, IniRows> kept = sections;
    IniRows legacy = legacyParts; // not moved yet (part data not read): kept as they were
    LeaveCriticalSection(&settingsLock);
    if (!legacy.empty())
        fprintf(f, "[Parts]\r\n");
    for (const auto &r : legacy)
        fprintf(f, "%s=%s\r\n", r.first.c_str(), r.second.c_str());
    for (const auto &sec : kept) {
        fprintf(f, "[%s]\r\n", sec.first.c_str());
        for (const auto &r : sec.second)
            fprintf(f, "%s=%s\r\n", r.first.c_str(), r.second.c_str());
    }
    fprintf(f, "[Cutscene]\r\n; 1: a surface the game has no shader for draws toned instead of full bright\r\nToneFallback=%d\r\n"
               "; its brightness in percent (5-200)\r\nBrightness=%d\r\n"
               "; how the cloth of outfits and costume mods falls into place when the camera cuts: Spread (over three frames), Less (least work, but hair and cloth can be seen falling), Once (in one frame, the most work)\r\nClothAtCuts=%s\r\n",
            toneEnabled.load() ? 1 : 0, toneBrightness.load(), scene_cloth::kSettlings[clothAtCuts].name);
    fprintf(f, "[Shaders]\r\n; 1: story costumes without the Ultimate Shader Pack, drawn with approximate shaders\r\nApproximate=%d\r\n", shadersApprox.load() ? 1 : 0);
    fprintf(f, "[Cache]\r\n; Size limit of Wardrobe\\_cache in MB (0: no limit)\r\nLimitMB=%d\r\n", cache_limit_mb());
    fclose(f);
}

// ---- Input capture while the panel is open ----
static bool capturing() { return panel && gameWindow && GetForegroundWindow() == gameWindow; }
// ---- A shortcut's new key (render thread) ----
void start_binding(int shortcut) {
    bindingTaken = false;
    InterlockedExchange(&pressedKey, 0);
    InterlockedExchange(&binding, shortcut);
}
int binding_key() { return binding; }
bool binding_key_taken() { return bindingTaken; }
static unsigned &key_of(int shortcut) { return shortcut == kKeyPanel ? panelKey : figureKeys[shortcut - kKeyPrevious].key; }
static void bind_key(unsigned key) {
    const int shortcut = binding;
    if (key != keys::kEscape) {
        if (!keys::bindable(key))
            return;
        for (int k = 0; k < kKeyCount; k++)
            if (k != shortcut && key_of(k) == key)
                return void(bindingTaken = true);
        key_of(shortcut) = key;
        snprintf(shortcut == kKeyPanel ? panelKeyName : figureKeys[shortcut - kKeyPrevious].name, sizeof panelKeyName, "%s", keys::name(key).c_str());
        save_settings();
    }
    start_binding(kKeyNone);
}
void turn_off_key(int shortcut) {
    if (shortcut == kKeyPanel)
        return; // the panel would not open again
    key_of(shortcut) = 0;
    snprintf(figureKeys[shortcut - kKeyPrevious].name, sizeof figureKeys[0].name, "off");
    save_settings();
}
typedef HRESULT(WINAPI *StateFn)(IDirectInputDevice8A *, DWORD, LPVOID);
typedef HRESULT(WINAPI *DataFn)(IDirectInputDevice8A *, DWORD, LPDIDEVICEOBJECTDATA, LPDWORD, DWORD);
static StateFn originalState[2];
static DataFn originalData[2];
// The keyboard and the mouse are the panel's alone while the mouse is over it or it has the focus; a click outside it
// gives them back to the game and the other mods. Set after each panel frame.
static volatile LONG panelHolds = 1;
static bool held_back() { return capturing() && (panelHolds || binding != kKeyNone); }
// The game and the other mods also ask for keys and mouse buttons directly: they get "not pressed". Wardrobe's own
// calls (the panel key, ImGui) get the real state.
extern "C" IMAGE_DOS_HEADER __ImageBase;
static SHORT(WINAPI *originalAsyncKey)(int);
static SHORT WINAPI async_key(int key) {
    static const uintptr_t base = (uintptr_t)&__ImageBase, size = ((IMAGE_NT_HEADERS *)(base + __ImageBase.e_lfanew))->OptionalHeader.SizeOfImage;
    bool own = (uintptr_t)__builtin_return_address(0) - base < size;
    return !own && held_back() ? 0 : originalAsyncKey(key);
}
static void install_async_key() {
    void *target = (void *)GetProcAddress(GetModuleHandleA("user32.dll"), "GetAsyncKeyState");
    if (!target || MH_CreateHook(target, (void *)async_key, (void **)&originalAsyncKey) != MH_OK || MH_EnableHook(target) != MH_OK)
        log_line("Key state hook failed; other mods' hotkeys still work over the panel");
}
template <int I> static HRESULT WINAPI input_state(IDirectInputDevice8A *d, DWORD size, LPVOID data) {
    HRESULT hr = originalState[I](d, size, data);
    if (SUCCEEDED(hr) && held_back() && data)
        memset(data, 0, size);
    return hr;
}
template <int I>
static HRESULT WINAPI input_data(IDirectInputDevice8A *d, DWORD size, LPDIDEVICEOBJECTDATA data, LPDWORD count, DWORD flags) {
    HRESULT hr = originalData[I](d, size, data, count, flags);
    if (SUCCEEDED(hr) && held_back() && count)
        *count = 0;
    return hr;
}
// Another mod (RE6 Partner AI) may hook the same DirectInput methods; MinHook chains them, a failure only disables
// the panel's input capture.
static bool install_input() {
    IDirectInput8A *di = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandle(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A, (void **)&di, nullptr)))
        return false;
    void *seenState = nullptr, *seenData = nullptr;
    bool okay = true;
    for (int i = 0; i < 2 && okay; i++) {
        IDirectInputDevice8A *device = nullptr;
        if (FAILED(di->CreateDevice(i ? GUID_SysMouse : GUID_SysKeyboard, &device, nullptr))) {
            okay = false;
            break;
        }
        void **v = *(void ***)device;
        if (v[9] != seenState) {
            okay = MH_CreateHook(v[9], i ? (void *)input_state<1> : (void *)input_state<0>, (void **)&originalState[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenState = v[9]);
        }
        if (okay && v[10] != seenData) {
            okay = MH_CreateHook(v[10], i ? (void *)input_data<1> : (void *)input_data<0>, (void **)&originalData[i]) == MH_OK;
            if (okay)
                MH_QueueEnableHook(seenData = v[10]);
        }
        device->Release();
    }
    di->Release();
    if (okay)
        okay = MH_ApplyQueued() == MH_OK;
    log_line(okay ? "DirectInput keyboard and mouse capture ready" : "DirectInput capture unavailable; settings panel unavailable");
    return okay;
}
static LRESULT CALLBACK window_proc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    if (binding != kKeyNone && capturing() && (msg == WM_KEYDOWN || (msg == WM_SYSKEYDOWN && wp == VK_F10))) {
        // while an IME (Hangul) takes the letters, wp says only that it did: the scan code has the key
        InterlockedExchange(&pressedKey, wp == VK_PROCESSKEY ? (LONG)MapVirtualKeyA((lp >> 16) & 0xff, MAPVK_VSC_TO_VK) : (LONG)wp);
        return 0;
    }
    if (inputReady && guiReady && (msg == WM_KEYUP || msg == WM_KEYDOWN) && wp == panelKey)
        return 0;
    if (capturing()) {
        EnterCriticalSection(&guiLock);
        ImGui_ImplWin32_WndProcHandler(window, msg, wp, lp);
        LeaveCriticalSection(&guiLock);
        if (panelHolds && ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST) || msg == WM_INPUT))
            return 0;
    }
    // the window proc can run before SetWindowLongPtr returned and set oldWndProc
    return oldWndProc ? CallWindowProc(oldWndProc, window, msg, wp, lp) : DefWindowProc(window, msg, wp, lp);
}
static void poll_keys() {
    static bool down = false, held[2];
    if (binding != kKeyNone) {
        if (const LONG key = InterlockedExchange(&pressedKey, 0))
            bind_key((unsigned)key);
        down = held[0] = held[1] = true; // held now: no press of the new key
        return;
    }
    bool now = !!(GetAsyncKeyState(panelKey) & 0x8000);
    if (now && !down && GetForegroundWindow() == gameWindow) {
        InterlockedExchange(&panel, !panel);
        log_line(panel ? "Settings panel opened" : "Settings panel closed");
    }
    down = now;
    for (int i = 0; i < 2; i++) {
        const bool pressed = figureKeys[i].key && (GetAsyncKeyState(figureKeys[i].key) & 0x8000);
        if (pressed && !held[i] && GetForegroundWindow() == gameWindow && !(panel && ImGui::GetIO().WantTextInput) && figure_viewer_active())
            step_figure_mod(figureKeys[i].step);
        held[i] = pressed;
    }
}

// ---- Fonts: the default font plus Hangul for mod folder names and the Korean panel ----
static bool koreanFont;
bool korean_font_ready() { return koreanFont; }
static const char *const kKoFonts[] = {"malgun.ttf", "NanumGothic.ttf", "gulim.ttc"};
static void load_fonts() {
    ImGuiIO &io = ImGui::GetIO();
    io.Fonts->AddFontDefault();
    char windows[MAX_PATH], path[MAX_PATH + 32];
    if (!GetWindowsDirectoryA(windows, sizeof windows))
        return;
    for (const char *name : kKoFonts) {
        snprintf(path, sizeof path, "%s\\Fonts\\%s", windows, name);
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES)
            continue;
        ImFontConfig config;
        config.MergeMode = true;
        config.OversampleH = 1;
        if (io.Fonts->AddFontFromFileTTF(path, 15, &config, io.Fonts->GetGlyphRangesKorean())) {
            koreanFont = true;
            return;
        }
    }
}

// ---- D3D9 overlay ----
typedef HRESULT(WINAPI *PresentFn)(IDirect3DDevice9 *, const RECT *, const RECT *, HWND, const RGNDATA *);
typedef HRESULT(WINAPI *ResetFn)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
static PresentFn originalPresent;
static ResetFn originalReset;
static void init_gui(IDirect3DDevice9 *device) {
    guiAttempted = true;
    D3DDEVICE_CREATION_PARAMETERS p{};
    if (FAILED(device->GetCreationParameters(&p)))
        return;
    gameWindow = p.hFocusWindow;
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;
    ImGui::StyleColorsDark();
    load_fonts();
    if (ImGui_ImplWin32_Init(gameWindow) && ImGui_ImplDX9_Init(device)) {
        SetLastError(0);
        oldWndProc = (WNDPROC)SetWindowLongPtr(gameWindow, GWLP_WNDPROC, (LONG_PTR)window_proc);
        guiReady = oldWndProc != nullptr;
        log_line(guiReady ? "ImGui D3D9 overlay ready" : "Window procedure hook failed");
    }
}
static void draw_frame(IDirect3DDevice9 *device) {
    // ImGui runs on a clean FPU; the game's x87/SSE state is restored before returning.
    alignas(16) static unsigned char fpu[512];
    __asm__ volatile("fxsave %0\n\tfninit" : "=m"(fpu));
    ImGui_ImplDX9_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
    if (panel)
        draw_panel();
    if (note_showing())
        draw_note();
    ImGui::Render();
    IDirect3DSurface9 *back = nullptr, *target = nullptr, *depth = nullptr;
    IDirect3DStateBlock9 *state = nullptr;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back)) && SUCCEEDED(device->CreateStateBlock(D3DSBT_ALL, &state))) {
        state->Capture();
        device->GetRenderTarget(0, &target);
        device->GetDepthStencilSurface(&depth);
        device->SetRenderTarget(0, back);
        device->SetDepthStencilSurface(nullptr);
        if (SUCCEEDED(device->BeginScene())) {
            ImGui_ImplDX9_RenderDrawData(ImGui::GetDrawData());
            device->EndScene();
        }
        if (target) {
            device->SetRenderTarget(0, target);
            target->Release();
        }
        device->SetDepthStencilSurface(depth);
        if (depth)
            depth->Release();
        state->Apply();
    }
    if (state)
        state->Release();
    if (back)
        back->Release();
    __asm__ volatile("fxrstor %0" ::"m"(fpu));
}
static HRESULT WINAPI present(IDirect3DDevice9 *device, const RECT *src, const RECT *dst, HWND window, const RGNDATA *dirty) {
    static bool toneChained = false;
    if (!toneChained)
        toneChained = true, install_fallback_tone(device);
    EnterCriticalSection(&guiLock);
    if (!guiAttempted)
        init_gui(device);
    if (guiReady) {
        if (inputReady)
            poll_keys();
        ImGui::GetIO().MouseDrawCursor = capturing();
        keep_costume_models();
        null_texture_log();
        if (panel || note_showing())
            draw_frame(device);
        // closed: held back from the first frame it opens
        InterlockedExchange(&panelHolds, !capturing() || ImGui::GetIO().WantCaptureMouse || ImGui::IsWindowFocused(ImGuiFocusedFlags_AnyWindow));
    }
    live_frame(device); // painted textures into the loaded ones, one per frame
    presets_frame();    // a shuffled preset draws again when the costume is loaded
    mods_frame();       // a shuffled mod is drawn for the next load once a load is over
    wet_frame();        // how wet each costume is, after a change of what is worn
    LeaveCriticalSection(&guiLock);
    return originalPresent(device, src, dst, window, dirty);
}
static HRESULT WINAPI reset(IDirect3DDevice9 *device, D3DPRESENT_PARAMETERS *p) {
    EnterCriticalSection(&guiLock);
    if (guiReady)
        ImGui_ImplDX9_InvalidateDeviceObjects();
    live_reset(); // retired textures of the default pool must go before the device resets
    HRESULT hr = originalReset(device, p);
    if (guiReady && SUCCEEDED(hr))
        ImGui_ImplDX9_CreateDeviceObjects();
    LeaveCriticalSection(&guiLock);
    return hr;
}
static bool replace_slot(void **slot, void *expected, void *next) {
    DWORD old, tmp;
    if (!VirtualProtect(slot, sizeof(void *), PAGE_READWRITE, &old))
        return false;
    bool okay = InterlockedCompareExchangePointer(slot, next, expected) == expected;
    VirtualProtect(slot, sizeof(void *), old, &tmp);
    return okay;
}
static IDirect3DDevice9 *game_device() {
    BYTE *renderer = *(BYTE **)exe.renderer;
    if (!renderer || !readable(renderer + kRendererDevice, 4))
        return nullptr;
    IDirect3DDevice9 *device = *(IDirect3DDevice9 **)(renderer + kRendererDevice);
    return device && readable(device, 4) && readable(*(void **)device, 119 * 4) ? device : nullptr;
}
static void install_gui() {
    unsigned conflicts = 0;
    for (unsigned i = 0; i < 2400; i++, Sleep(50)) {
        IDirect3DDevice9 *device = game_device();
        if (!device)
            continue;
        void **v = *(void ***)device;
        if (v[16] == (void *)reset || v[17] == (void *)present) // a half chain left by a try: never chain to itself
            return log_line("D3D9 chain conflict (half chained); overlay disabled");
        originalPresent = (PresentFn)v[17];
        originalReset = (ResetFn)v[16];
        if (replace_slot(&v[16], (void *)originalReset, (void *)reset) && replace_slot(&v[17], (void *)originalPresent, (void *)present))
            return log_line("D3D9 Present/Reset chained");
        if (v[16] == (void *)reset)
            replace_slot(&v[16], (void *)reset, (void *)originalReset);
        // Another module may be chaining the same slots right now: read them again for a while (2026-11-28, 0.11.1:
        // one try at start-up lost the panel).
        if (++conflicts < 40)
            continue;
        char line[128];
        snprintf(line, sizeof line, "D3D9 chain conflict (Reset %p, Present %p); overlay disabled", v[16], v[17]);
        return log_line(line);
    }
    log_line("D3D9 device unavailable; overlay disabled");
}

static DWORD WINAPI install(void *) {
    FILE *f = _wfopen(logPath, L"wb");
    if (f)
        fclose(f);
    log_line(kVersion);
    find_image();
    load_settings();
    exe = resolve_game((const uint8_t *)imageStart, (uint32_t)imageStart);
    char build[64];
    snprintf(build, sizeof build, "Game build %08x", (unsigned)exe.timestamp);
    log_line(build);
    if (!exe.ok(Group::Core))
        return log_line(("Unsupported game version; disabled. Not found: " + exe.missing[(int)Group::Core]).c_str()), 0;
    if (MH_Initialize() != MH_OK) // each ASI links its own MinHook copy
        return log_line("MinHook initialization failed"), 0;
    figures_start(); // before the parts worker's first pass
    install_file_hooks();
    scan_mods();
    parts_start();
    install_game_hooks();
    install_figure_viewer_hooks();
    install_scene_cloth();
    install_tied_cloth();
    install_wet();
    // Rows made from other materials may sample a texture this one lacks: the binding skips it instead of crashing.
    if (install_shader_rows())
        log_line(install_null_texture_guard() ? "Null texture guard on" : "Null texture guard: code differs; off");
    inputReady = install_input();
    install_async_key();
    install_gui();
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH)
        return TRUE;
    DisableThreadLibraryCalls(instance);
    InitializeCriticalSection(&settingsLock);
    InitializeCriticalSection(&guiLock);
    GetModuleFileNameW(instance, folder, MAX_PATH);
    wchar_t *slash = wcsrchr(folder, L'\\');
    if (!slash)
        return FALSE;
    slash[1] = 0;
    swprintf(iniPath, MAX_PATH + 32, L"%lsRE6.Wardrobe.ini", folder);
    swprintf(logPath, MAX_PATH + 32, L"%lsRE6.Wardrobe.log", folder);
    HANDLE thread = CreateThread(nullptr, 0, install, nullptr, 0, nullptr);
    if (thread)
        CloseHandle(thread);
    return TRUE;
}

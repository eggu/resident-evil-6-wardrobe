// The cache's lists (src/linked.cpp) on Windows itself: a 32-bit program that reads composed archives as the game does.
// Usage: linked_win.exe <empty folder> <archive> <another archive>. Not part of build.py: it needs Windows or Wine
// (tools/linked_check.sh).
#include <cassert>
#include <cstdio>
#include "../src/archive_files.h"
#include "MinHook.h"
#undef assert
#define assert(x) ((x) ? (void)0 : (printf("FAILED line %d: %s (error %lu)\n", __LINE__, #x, GetLastError()), fflush(stdout), ExitProcess(1)))

static std::wstring folder;
std::wstring game_folder() { return folder; }
std::wstring cache_folder() { return folder + L"_cache"; }
std::string utf8(const std::wstring &w) {
    std::string s(WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], (int)s.size(), nullptr, nullptr);
    return s;
}
void log_line(const char *text) { printf("log: %s\n", text); }
HANDLE open_unhooked(const std::wstring &path, bool write, bool existing) {
    if (!write)
        return CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    return CreateFileW(path.c_str(), existing ? FILE_WRITE_ATTRIBUTES : GENERIC_WRITE, FILE_SHARE_READ, nullptr, existing ? OPEN_EXISTING : CREATE_ALWAYS, 0, nullptr);
}
typedef std::vector<uint8_t> Bytes;
static Bytes whole(const std::wstring &path) {
    File f(open_unhooked(path, false));
    uint64_t n = 0;
    Bytes b;
    assert(f.ok() && f.size(n) && f.read(0, (size_t)n, b));
    return b;
}
static std::vector<ArcEntry> table(const Bytes &b) { return arc_entries(b.data(), b.size(), b.size()); }
// `from` with some entries new, written to `to`.
static void compose(const std::wstring &from, const std::map<size_t, ArcReplacement> &fresh, const std::wstring &to) {
    File in(open_unhooked(from, false), from);
    ArcWriter out(to);
    assert(arc_rebuild(table(whole(from)), fresh, [&](size_t at, size_t n, Bytes &b) { return out.copy(in, at, n, b); },
                       [&](const uint8_t *p, size_t n) { return out.write(p, n); }) &&
           out.finish());
}
// The game's open (mods.cpp open_target).
static HANDLE serve(const std::wstring &path, DWORD flags) {
    std::shared_ptr<Linked> list;
    if (!linked_open(path, list))
        return INVALID_HANDLE_VALUE;
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, flags, nullptr);
    assert(h != INVALID_HANDLE_VALUE && (!list || linked_serve(h, list)));
    return h;
}
static VOID CALLBACK done(DWORD, DWORD, LPOVERLAPPED ov) { ov->hEvent = nullptr; } // BH6.exe 0xe666b0
static Bytes game_overlapped(HANDLE h, DWORD chunk) {                               // 0xe666c0: aligned pieces, SleepEx
    DWORD size = GetFileSize(h, nullptr);
    Bytes out((size_t)(size + 2047) & ~(size_t)2047);
    OVERLAPPED ov{};
    for (DWORD at = 0; at < size; at += chunk) {
        ov.Offset = at, ov.hEvent = (HANDLE)1;
        assert(ReadFileEx(h, out.data() + at, std::min<DWORD>(chunk, (DWORD)out.size() - at), &ov, done) && ov.hEvent); // not before the wait
        assert(SleepEx(5000, TRUE) == WAIT_IO_COMPLETION && !ov.hEvent);
    }
    out.resize(size);
    return out;
}
static Bytes game_plain(HANDLE h) {
    DWORD size = SetFilePointer(h, 0, nullptr, FILE_END), got = 0;
    assert(SetFilePointer(h, 0, nullptr, FILE_BEGIN) == 0);
    Bytes out(size + 100);
    size_t at = 0;
    while (at < size) {
        assert(ReadFile(h, out.data() + at, 77777, &got, nullptr) || at + 77777 > out.size());
        assert(got), at += got;
        if (at + 77777 > out.size())
            out.resize(at + 77777);
    }
    assert(ReadFile(h, out.data(), 10, &got, nullptr) ? !got : false); // at the end: nothing, no error
    assert(SetFilePointer(h, -10, nullptr, FILE_CURRENT) == size - 10);
    assert(SetFilePointer(h, 8, nullptr, FILE_BEGIN) == 8 && ReadFile(h, out.data() + 8, 100, &got, nullptr) && got == 100);
    assert(SetFilePointer(h, 0, nullptr, FILE_BEGIN) == 0 && ReadFile(h, out.data(), 10, &got, nullptr) && got == 10);
    out.resize(size);
    return out;
}
struct Job {
    std::wstring path;
    const Bytes *expected;
};
static DWORD WINAPI reader(void *p) {
    Job &j = *(Job *)p;
    for (int i = 0; i < 12; i++) {
        HANDLE h = serve(j.path, i & 1 ? 0x80 : 0x40000080);
        assert(h != INVALID_HANDLE_VALUE);
        assert((i & 1 ? game_plain(h) : game_overlapped(h, 2048 << (i % 7))) == *j.expected);
        CloseHandle(h);
    }
    return 0;
}
static uint64_t disk() {
    WIN32_FIND_DATAW d;
    uint64_t n = 0;
    HANDLE f = FindFirstFileW((cache_folder() + L"\\*").c_str(), &d);
    do
        n += d.nFileSizeLow;
    while (FindNextFileW(f, &d));
    FindClose(f);
    return n;
}
int wmain(int argc, wchar_t **argv) {
    assert(argc == 4);
    folder = std::wstring(argv[1]) + L"\\";
    CreateDirectoryW(cache_folder().c_str(), nullptr);
    const std::wstring c = cache_folder() + L"\\", a = folder + L"a.arc", b = folder + L"b.arc";
    assert(CopyFileW(argv[2], a.c_str(), FALSE) && CopyFileW(argv[3], b.c_str(), FALSE));
    const Bytes model(300000, 7), paint = zlib_stored(Bytes(3000000, 9).data(), 3000000), note(50, 3);
    const size_t count = table(whole(a)).size();
    const std::map<size_t, ArcReplacement> first = {{0, {zlib_stored(model.data(), model.size()), model.size()}}, {count / 2, {zlib_stored(note.data(), note.size()), note.size()}}},
                                           second = {{1, {paint, 3000000}}}, other = {{2, {paint, 3000000}}};
    // written whole, as before: no hooks yet
    compose(a, first, c + L"whole1.arc"), compose(c + L"whole1.arc", second, c + L"whole2.arc"), compose(b, other, c + L"whole3.arc");
    assert(cache_ready(c + L"whole1.arc"));
    const Bytes w1 = whole(c + L"whole1.arc"), w2 = whole(c + L"whole2.arc"), w3 = whole(c + L"whole3.arc");
    const uint64_t before = disk();
    for (const wchar_t *n : {L"whole1.arc", L"whole2.arc"})
        DeleteFileW((c + n).c_str());
    assert(MH_Initialize() == MH_OK && install_linked_hooks());
    assert(!cache_ready(c + L"whole3.arc")); // an older version's: made again
    std::shared_ptr<Linked> none;
    assert(linked_open(c + L"whole3.arc", none) && !none && DeleteFileW((c + L"whole3.arc").c_str()));
    compose(a, first, c + L"1.arc"), compose(c + L"1.arc", second, c + L"2.arc"), compose(b, other, c + L"3.arc");
    printf("three archives: %.1f MB whole, %.1f MB now\n", before / 1e6, disk() / 1e6);
    assert(cache_ready(c + L"1.arc") && cache_ready(c + L"2.arc") && cache_ready(c + L"3.arc"));
    assert(whole(c + L"1.arc") == w1 && whole(c + L"2.arc") == w2 && whole(c + L"3.arc") == w3);
    assert(cache_needs(c + L"1.arc").size() == 1 && cache_needs(c + L"2.arc").size() == 2 && cache_needs(c + L"3.arc").size() == 1);
    assert(DeleteFileW((c + L"1.arc").c_str()) && whole(c + L"2.arc") == w2); // the second does not lean on the first
    const DWORD start = GetTickCount();
    Job jobs[4] = {{c + L"2.arc", &w2}, {c + L"3.arc", &w3}, {c + L"2.arc", &w2}, {a, nullptr}};
    const Bytes plain = whole(a);
    jobs[3].expected = &plain;
    HANDLE threads[4];
    for (int i = 0; i < 4; i++)
        threads[i] = CreateThread(nullptr, 0, reader, &jobs[i], 0, nullptr);
    assert(WaitForMultipleObjects(4, threads, TRUE, 120000) == WAIT_OBJECT_0);
    printf("read by four threads, %lu ms\n", GetTickCount() - start);
    // a handle's value given to another file after the close reads that file
    HANDLE h = serve(c + L"2.arc", 0x40000080);
    CloseHandle(h);
    for (int i = 0; i < 100; i++) {
        HANDLE next = CreateFileW(a.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(GetFileSize(next, nullptr) == plain.size()), CloseHandle(next);
    }
    // speed against the whole file, 64 KB at a time as a load would
    for (int turn = 0; turn < 2; turn++) {
        LARGE_INTEGER t0, t1, f;
        QueryPerformanceFrequency(&f), QueryPerformanceCounter(&t0);
        for (int i = 0; i < 10; i++)
            h = serve(turn ? c + L"2.arc" : a, 0x40000080), game_overlapped(h, 65536), CloseHandle(h);
        QueryPerformanceCounter(&t1);
        printf("%s: %.1f ms a load\n", turn ? "list" : "whole file", (t1.QuadPart - t0.QuadPart) * 100.0 / f.QuadPart);
    }
    // its files cannot be replaced while it is open; changed after, it is neither served nor taken as made
    h = serve(c + L"2.arc", 0x40000080);
    assert(CreateFileW(a.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr) == INVALID_HANDLE_VALUE);
    CloseHandle(h);
    HANDLE edit = CreateFileW(a.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    FILETIME t{1, 30000000};
    assert(edit != INVALID_HANDLE_VALUE && SetFileTime(edit, nullptr, nullptr, &t)), CloseHandle(edit);
    assert(!cache_ready(c + L"2.arc") && serve(c + L"2.arc", 0x80) == INVALID_HANDLE_VALUE && cache_ready(c + L"3.arc"));
    puts("linked_win: ok");
    return 0;
}

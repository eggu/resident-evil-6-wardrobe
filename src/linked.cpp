// Composed archives kept as lists (arc_link.h) on the game side. The parts worker writes one with ArcWriter; the game
// opens the list's file (mods.cpp open_target) and its reads of that handle are answered here from the files the list
// names: ReadFile, ReadFileEx (how it reads archives: 2048-aligned, waiting in SleepEx for the completion routine),
// SetFilePointer and GetFileSize. The files are open while the handle is, so nothing replaces them during a load. A list
// whose files changed or are gone is not served, and is composed again (cache_ready).
#include <atomic>
#include <memory>
#include <mutex>
#include "archive_files.h"
#include "arc_link.h"
#include "MinHook.h"

typedef BOOL(WINAPI *ReadFileFn)(HANDLE, LPVOID, DWORD, LPDWORD, LPOVERLAPPED);
typedef BOOL(WINAPI *ReadFileExFn)(HANDLE, LPVOID, DWORD, LPOVERLAPPED, LPOVERLAPPED_COMPLETION_ROUTINE);
typedef DWORD(WINAPI *SetFilePointerFn)(HANDLE, LONG, PLONG, DWORD);
typedef DWORD(WINAPI *GetFileSizeFn)(HANDLE, LPDWORD);
typedef BOOL(WINAPI *CloseHandleFn)(HANDLE);
static ReadFileFn originalReadFile = ReadFile;
static ReadFileExFn originalReadFileEx;
static SetFilePointerFn originalSetFilePointer;
static GetFileSizeFn originalGetFileSize;
static CloseHandleFn originalCloseHandle = CloseHandle;
static bool linking; // the reads are hooked: without them archives are written whole, and no list is served

static std::wstring from_utf8(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    std::wstring w(n > 0 ? n : 0, L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
static bool read_at(HANDLE h, uint64_t at, size_t n, uint8_t *out) {
    LARGE_INTEGER pos;
    pos.QuadPart = (LONGLONG)at;
    DWORD got = 0;
    return SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) && (!n || (originalReadFile(h, out, (DWORD)n, &got, nullptr) && got == n));
}
static bool stamp(HANDLE h, arclink::Source &s) {
    LARGE_INTEGER size;
    FILETIME t;
    if (!GetFileSizeEx(h, &size) || !GetFileTime(h, nullptr, nullptr, &t))
        return false;
    return s.size = (uint64_t)size.QuadPart, s.time = (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime, true;
}
static bool as_linked(const arclink::Source &was, const arclink::Source &now) { return was.size == now.size && (!was.time || was.time == now.time); }

// A list with its files open.
struct Linked {
    arclink::Index index;
    std::vector<HANDLE> files;
    std::mutex reading;
    uint64_t pos = 0; // the game's file pointer
    ~Linked() {
        for (HANDLE h : files)
            originalCloseHandle(h);
    }
    bool open() {
        for (const arclink::Source &s : index.sources) {
            HANDLE h = open_unhooked(from_utf8(s.path), false);
            arclink::Source now;
            if (h == INVALID_HANDLE_VALUE)
                return false;
            files.push_back(h);
            if (!stamp(h, now) || !as_linked(s, now))
                return false;
        }
        return true;
    }
    bool read(uint64_t at, size_t n, uint8_t *out) {
        std::lock_guard<std::mutex> hold(reading);
        return index.read(at, n, out, [&](size_t source, uint64_t from, size_t len, uint8_t *to) { return read_at(files[source], from, len, to); });
    }
};
// The list in an open file. false: it holds none (a whole archive, or any other file).
static bool list_of(HANDLE h, arclink::Index &index) {
    uint8_t magic[8];
    LARGE_INTEGER size;
    if (!GetFileSizeEx(h, &size) || size.QuadPart < 8 || size.QuadPart > 64 << 20 || !read_at(h, 0, 8, magic) || memcmp(magic, arclink::kMagic, 8))
        return false;
    std::vector<uint8_t> bytes((size_t)size.QuadPart);
    if (!read_at(h, 0, bytes.size(), bytes.data()) || !index.parse(bytes))
        index = arclink::Index(); // damaged: no archive (its size is 0)
    return true;
}

// ---- The worker's side ----
File::~File() {
    linked.reset();
    if (h != INVALID_HANDLE_VALUE)
        CloseHandle(h);
}
void File::look() {
    if (looked)
        return;
    looked = true;
    auto l = std::make_shared<Linked>();
    if (list_of(h, l->index))
        linked = l, broken = !l->index.total || !l->open();
}
bool File::read(size_t at, size_t n, std::vector<uint8_t> &out) {
    look();
    out.resize(n);
    return !broken && (linked ? linked->read(at, n, out.data()) : read_at(h, at, n, out.data()));
}
bool File::size(uint64_t &out) {
    look();
    LARGE_INTEGER s;
    if (broken || (!linked && !GetFileSizeEx(h, &s)))
        return false;
    return out = linked ? linked->index.total : (uint64_t)s.QuadPart, true;
}
bool File::write(const uint8_t *p, size_t n) {
    DWORD put = 0;
    return !n || (WriteFile(h, p, (DWORD)n, &put, nullptr) && put == n);
}
bool File::locate(uint64_t at, size_t n, arclink::Source &from, uint64_t &where) {
    look();
    if (broken)
        return false;
    if (linked) {
        const arclink::Extent *e = linked->index.find(at);
        if (!e || !e->source || at - e->at + n > e->size)
            return false;
        return from = linked->index.sources[e->source - 1], where = e->from + (at - e->at), true;
    }
    if (path.empty() || !stamp(h, from))
        return false;
    return from.path = utf8(path), where = at, at + n <= from.size;
}
static bool put_file(const std::wstring &path, const uint8_t *p, size_t n) {
    const std::wstring tmp = path + L".tmp";
    bool okay;
    {
        File out(open_unhooked(tmp, true));
        okay = out.ok() && out.write(p, n);
    }
    if (okay && MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    return DeleteFileW(tmp.c_str()), false;
}
bool blob_there(const std::string &file, size_t n) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    return GetFileAttributesExW(from_utf8(file).c_str(), GetFileExInfoStandard, &d) && !d.nFileSizeHigh && d.nFileSizeLow == n;
}
static bool put_blob(const uint8_t *p, size_t n, std::string &file) {
    const std::wstring path = cache_folder() + L"\\" + wide(arclink::blob_name(p, n));
    file = utf8(path);
    static std::mutex putting; // figure_pass has a thread of its own, and the same data has the same name
    std::lock_guard<std::mutex> hold(putting);
    return blob_there(file, n) || put_file(path, p, n);
}
bool keep_blob(const std::vector<uint8_t> &data, std::string &file) {
    if (linking && data.size() >= arclink::kBlob && put_blob(data.data(), data.size(), file))
        return true;
    return file.clear(), false;
}
ArcWriter::ArcWriter(const std::wstring &path) : target(path), list(new arclink::Index) {
    if (!linking)
        whole.reset(new File(open_unhooked(target + L".tmp", true)));
}
ArcWriter::~ArcWriter() {
    if (whole)
        whole.reset(), DeleteFileW((target + L".tmp").c_str()); // not finished
}
bool ArcWriter::copy(File &in, size_t at, size_t n, std::vector<uint8_t> &out) {
    length = 0;
    if (whole || n < arclink::kLink || !in.locate(at, n, source, from))
        return in.read(at, n, out);
    return out.clear(), length = n, true;
}
bool ArcWriter::write(const uint8_t *p, size_t n) {
    if (whole)
        return whole->ok() && whole->write(p, n);
    if (length)
        return list->add_link(source, from, length), length = 0, true;
    if (n < arclink::kBlob)
        return list->add_own(p, n), true;
    std::string file;
    return put_blob(p, n, file) && link(file, n);
}
bool ArcWriter::link(const std::string &file, size_t n) { return list->add_link(arclink::Source{file, n, 0}, 0, n), !whole; }
bool ArcWriter::finish() {
    if (!whole) {
        const std::vector<uint8_t> bytes = list->bytes();
        return put_file(target, bytes.data(), bytes.size());
    }
    const bool okay = whole->ok();
    whole.reset();
    const std::wstring tmp = target + L".tmp";
    if (okay && MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    return DeleteFileW(tmp.c_str()), false;
}
bool cache_ready(const std::wstring &path) {
    HANDLE h = open_unhooked(path, false);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    arclink::Index index;
    const bool list = list_of(h, index);
    originalCloseHandle(h);
    if (list != linking || (list && !index.total)) // a whole archive of an older version is made a list
        return false;
    for (const arclink::Source &s : index.sources) {
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!GetFileAttributesExW(from_utf8(s.path).c_str(), GetFileExInfoStandard, &d) ||
            !as_linked(s, arclink::Source{"", (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow,
                                          (uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime}))
            return false;
    }
    return true;
}
std::vector<std::string> cache_needs(const std::wstring &path) {
    std::vector<std::string> out;
    HANDLE h = open_unhooked(path, false);
    if (h == INVALID_HANDLE_VALUE)
        return out;
    arclink::Index index;
    if (list_of(h, index))
        for (const arclink::Source &s : index.sources)
            if (!s.time)
                out.push_back(s.path);
    originalCloseHandle(h);
    return out;
}

// ---- The game's side ----
static const int kServed = 64;
static std::atomic<int> servedCount{0}; // 0: the hooks pass at once
static std::mutex servedLock;
static struct {
    HANDLE h = nullptr;
    std::shared_ptr<Linked> list;
} servedLists[kServed];
static std::shared_ptr<Linked> served_list(HANDLE h, bool forget = false) {
    if (!servedCount.load(std::memory_order_acquire) || !h || h == INVALID_HANDLE_VALUE)
        return nullptr;
    std::lock_guard<std::mutex> hold(servedLock);
    for (auto &s : servedLists)
        if (s.h == h) {
            std::shared_ptr<Linked> list = s.list;
            if (forget)
                s.h = nullptr, s.list.reset(), servedCount--;
            return list;
        }
    return nullptr;
}
bool linked_open(const std::wstring &path, std::shared_ptr<Linked> &out) {
    HANDLE h = open_unhooked(path, false);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    auto l = std::make_shared<Linked>();
    const bool list = list_of(h, l->index);
    originalCloseHandle(h);
    if (!list)
        return true;
    if (!linking || !l->index.total || !l->open())
        return false;
    return out = l, true;
}
bool linked_serve(HANDLE h, const std::shared_ptr<Linked> &list) {
    std::lock_guard<std::mutex> hold(servedLock);
    for (auto &s : servedLists)
        if (!s.h)
            return s.h = h, s.list = list, servedCount++, true;
    return false;
}
static BOOL WINAPI read_file(HANDLE h, LPVOID out, DWORD n, LPDWORD got, LPOVERLAPPED ov) {
    auto list = ov ? nullptr : served_list(h);
    if (!list)
        return originalReadFile(h, out, n, got, ov);
    const uint64_t left = list->index.total - std::min(list->pos, list->index.total);
    n = (DWORD)std::min<uint64_t>(n, left);
    const bool okay = list->read(list->pos, n, (uint8_t *)out);
    if (got)
        *got = okay ? n : 0;
    if (!okay)
        return log_line("Cache: an archive's file could not be read"), SetLastError(ERROR_READ_FAULT), FALSE;
    return list->pos += n, TRUE;
}
// The completion routine runs in the caller's thread when it waits (SleepEx), as for a real read.
struct Completion {
    LPOVERLAPPED_COMPLETION_ROUTINE routine;
    LPOVERLAPPED ov;
    DWORD error, n;
};
static VOID CALLBACK complete(ULONG_PTR p) {
    const Completion c = *(Completion *)p;
    delete (Completion *)p;
    c.routine(c.error, c.n, c.ov);
}
static BOOL WINAPI read_file_ex(HANDLE h, LPVOID out, DWORD n, LPOVERLAPPED ov, LPOVERLAPPED_COMPLETION_ROUTINE routine) {
    auto list = ov && routine ? served_list(h) : nullptr;
    if (!list)
        return originalReadFileEx(h, out, n, ov, routine);
    const uint64_t at = (uint64_t)ov->OffsetHigh << 32 | ov->Offset, total = list->index.total;
    DWORD error = at < total ? 0 : ERROR_HANDLE_EOF;
    n = error ? 0 : (DWORD)std::min<uint64_t>(n, total - at);
    if (n && !list->read(at, n, (uint8_t *)out))
        log_line("Cache: an archive's file could not be read"), error = ERROR_READ_FAULT, n = 0;
    ov->Internal = 0, ov->InternalHigh = n;
    Completion *c = new Completion{routine, ov, error, n};
    if (!QueueUserAPC(complete, GetCurrentThread(), (ULONG_PTR)c))
        return delete c, FALSE;
    return SetLastError(0), TRUE;
}
static DWORD WINAPI set_file_pointer(HANDLE h, LONG move, PLONG high, DWORD how) {
    auto list = served_list(h);
    if (!list)
        return originalSetFilePointer(h, move, high, how);
    const int64_t by = high ? (int64_t)((uint64_t)(uint32_t)*high << 32 | (uint32_t)move) : move;
    const int64_t to = (how == FILE_BEGIN ? 0 : how == FILE_CURRENT ? (int64_t)list->pos : (int64_t)list->index.total) + by;
    if (to < 0)
        return SetLastError(ERROR_NEGATIVE_SEEK), INVALID_SET_FILE_POINTER;
    list->pos = (uint64_t)to;
    if (high)
        *high = (LONG)(to >> 32);
    return SetLastError(0), (DWORD)to;
}
static DWORD WINAPI get_file_size(HANDLE h, LPDWORD high) {
    auto list = served_list(h);
    if (!list)
        return originalGetFileSize(h, high);
    if (high)
        *high = (DWORD)(list->index.total >> 32);
    return SetLastError(0), (DWORD)list->index.total;
}
static BOOL WINAPI close_handle(HANDLE h) {
    served_list(h, true); // before the value can be given to another file
    return originalCloseHandle(h);
}
bool install_linked_hooks() {
    HMODULE k = GetModuleHandleA("kernel32.dll");
    const struct {
        const char *name;
        void *mine, **original;
    } hooks[] = {{"ReadFile", (void *)read_file, (void **)&originalReadFile},
                 {"ReadFileEx", (void *)read_file_ex, (void **)&originalReadFileEx},
                 {"SetFilePointer", (void *)set_file_pointer, (void **)&originalSetFilePointer},
                 {"GetFileSize", (void *)get_file_size, (void **)&originalGetFileSize},
                 {"CloseHandle", (void *)close_handle, (void **)&originalCloseHandle}};
    bool okay = true;
    void *at[5] = {};
    for (int i = 0; okay && i < 5; i++) {
        void *original = nullptr;
        at[i] = (void *)GetProcAddress(k, hooks[i].name);
        okay = at[i] && MH_CreateHook(at[i], hooks[i].mine, &original) == MH_OK;
        if (okay)
            *hooks[i].original = original;
    }
    for (int i = 0; okay && i < 5; i++)
        okay = MH_EnableHook(at[i]) == MH_OK;
    linking = okay; // hooks on without a list served only pass on
    log_line(okay ? "Cache: costumes are read from the game's and the mods' own files" : "Cache: file hooks failed; costumes are kept whole");
    return okay;
}

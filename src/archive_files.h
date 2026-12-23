// Archive files for parts.cpp and cache.cpp (game side): reads and writes go through the original CreateFile, past
// the redirect, so the worker never sees its own copies.
#pragma once
#include <set>
#include "wardrobe.h"

struct File {
    HANDLE h;
    explicit File(HANDLE handle) : h(handle) {}
    ~File() {
        if (h != INVALID_HANDLE_VALUE)
            CloseHandle(h);
    }
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    bool read(size_t at, size_t n, std::vector<uint8_t> &out) {
        out.resize(n);
        LARGE_INTEGER pos;
        pos.QuadPart = (LONGLONG)at;
        DWORD got = 0;
        return SetFilePointerEx(h, pos, nullptr, FILE_BEGIN) && (!n || (ReadFile(h, out.data(), (DWORD)n, &got, nullptr) && got == n));
    }
    bool write(const uint8_t *p, size_t n) {
        DWORD put = 0;
        return !n || (WriteFile(h, p, (DWORD)n, &put, nullptr) && put == n);
    }
};
inline std::wstring wide(const std::string &s) { return std::wstring(s.begin(), s.end()); } // archive names are ASCII
// The file an archive is composed from: the selected mod's, else the game's (nativePC, then nativePC_dlc).
std::wstring source_of(const std::string &file, const std::map<std::string, std::wstring> &redirects, std::wstring &variant);
// The entry table of an archive (its head only).
bool read_table(File &f, std::vector<ArcEntry> &entries, uint64_t &size);
// The textures in an archive's entry table, or none.
std::vector<std::string> archive_textures(const std::wstring &path);
std::wstring cache_folder();
// Writes the painted copy of `source` to `target` (through a .tmp file); false with the reason in `why`.
bool compose(const std::wstring &source, const std::vector<ArcEntry> &entries, const std::map<size_t, TexturePaint> &plan,
             const std::wstring &target, std::string &why);
// One texture entry of `in`, painted: from the cache when it was painted so before, else painted and kept there.
bool painted_texture(File &in, const ArcEntry &e, const TexturePaint &paint, std::vector<uint8_t> &tex);
void touch(const std::wstring &path);
std::string file_identity(const std::wstring &path); // path, size and write time (a cache file: no time); empty: unreadable
void evict(const std::set<std::wstring> &inUse, uint64_t limit); // least recently used over the limit, never one in use

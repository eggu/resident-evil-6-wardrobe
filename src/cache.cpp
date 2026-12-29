// Composed archives in Wardrobe\_cache (RE5 Wardrobe's cache.cpp, in the parts worker's thread): the painted copy of an
// archive is written through a .tmp file and renamed; the least recently used copies over [Cache] LimitMB are deleted
// (a copy is "used" when it is published again: touch). A copy being served or used in the last two minutes stays.
#include <set>
#include "archive_files.h"
#include "cache_evict.h"

static const uint64_t kMinute = 600000000ULL; // FILETIME units
std::wstring cache_folder() { return game_folder() + L"Wardrobe\\_cache"; }
// The file an archive is composed from: the selected mod's, else the game's (nativePC, then nativePC_dlc).
std::wstring source_of(const std::string &file, const std::map<std::string, std::wstring> &redirects, std::wstring &variant) {
    auto hit = redirects.find(file);
    variant = hit == redirects.end() ? std::wstring() : hit->second;
    if (!variant.empty())
        return variant;
    for (const wchar_t *folder : {L"nativePC\\arc\\DX9\\", L"nativePC_dlc\\arc\\DX9\\"}) {
        std::wstring path = game_folder() + folder + wide(file);
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
            return path;
    }
    return {};
}
// The entry table of an archive (its head only).
bool read_table(File &f, std::vector<ArcEntry> &entries, uint64_t &size) {
    std::vector<uint8_t> head;
    if (!f.size(size) || !f.read(0, 8, head) || memcmp(head.data(), "ARC\0", 4))
        return false;
    size_t count = head[6] | (head[7] << 8);
    if (!f.read(0, 8 + count * 80, head))
        return false;
    entries = arc_entries(head.data(), head.size(), (size_t)size);
    return !entries.empty();
}

std::vector<std::string> archive_textures(const std::wstring &path) {
    std::vector<std::string> out;
    File f(path.empty() ? INVALID_HANDLE_VALUE : open_unhooked(path, false));
    std::vector<ArcEntry> entries;
    uint64_t size;
    if (f.ok() && read_table(f, entries, size))
        for (const ArcEntry &e : entries)
            if (e.type == kTexType)
                out.push_back(e.path);
    return out;
}
static uint64_t now_filetime() {
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    return (uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime;
}
void touch(const std::wstring &path) {
    File f(open_unhooked(path, true, true));
    FILETIME t;
    GetSystemTimeAsFileTime(&t);
    if (f.ok())
        SetFileTime(f.h, nullptr, nullptr, &t);
}
std::string file_identity(const std::wstring &path) {
    File f(open_unhooked(path, false));
    LARGE_INTEGER size{};
    FILETIME written{};
    if (!f.ok() || !GetFileSizeEx(f.h, &size) || !GetFileTime(f.h, nullptr, nullptr, &written))
        return {};
    if (path.compare(0, cache_folder().size(), cache_folder()) == 0) // named after all that went into it; its time is its last use (touch)
        return utf8(path) + "|" + std::to_string(size.QuadPart);
    return utf8(path) + "|" + std::to_string(size.QuadPart) + "|" + std::to_string(written.dwHighDateTime) + "." +
           std::to_string(written.dwLowDateTime);
}
// A painted texture kept in the cache (tex.<hash>.bin, the unpacked TEX): by the source texture's own bytes and the
// paint, not by the archive it came from, so an archive composed again (another figure for the same outfit) takes
// it instead of painting it again.
static std::wstring painted_texture_path(const std::vector<uint8_t> &packed, const std::string &paint) {
    uint32_t h = 2166136261u, g = 0x811c9dc5u ^ 0x5bd1e995u;
    for (uint8_t c : packed)
        h = (h ^ c) * 16777619u;
    for (unsigned char c : "t7|" + paint) // t7: even sleeves, dark cloth without steps
        g = (g ^ c) * 16777619u;
    char name[48];
    snprintf(name, sizeof name, "tex.%08x%08x.%u.bin", h, g, (unsigned)packed.size());
    return cache_folder() + L"\\" + wide(name);
}
static bool read_kept(const std::wstring &path, std::vector<uint8_t> &out) {
    {
        File f(open_unhooked(path, false));
        LARGE_INTEGER size{};
        if (!f.ok() || !GetFileSizeEx(f.h, &size) || size.QuadPart <= 0 || !f.read(0, (size_t)size.QuadPart, out))
            return false;
    }
    touch(path); // used: the eviction keeps it (a handle open for reading cannot set the time)
    return true;
}
static void keep_painted(const std::wstring &path, const std::vector<uint8_t> &tex) {
    std::wstring tmp = path + L".tmp";
    bool okay;
    {
        File out(open_unhooked(tmp, true));
        okay = out.ok() && out.write(tex.data(), tex.size());
    }
    if (!okay || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        DeleteFileW(tmp.c_str());
}
bool painted_texture(File &in, const ArcEntry &e, const TexturePaint &paint, std::vector<uint8_t> &tex) {
    std::vector<uint8_t> packed;
    if (!in.read(e.offset, e.packed, packed))
        return false;
    std::wstring kept = painted_texture_path(packed, paint.key);
    if (read_kept(kept, tex))
        return true;
    if (!zlib_inflate(packed.data(), packed.size(), e.size, tex) || !paint_texture(tex, paint))
        return false;
    keep_painted(kept, tex);
    return true;
}
static ArcReplacement replacement(const std::vector<uint8_t> &data) {
    ArcReplacement out{zlib_stored(data.data(), data.size()), data.size()};
    if (keep_blob(out.packed, out.file))
        out.length = out.packed.size(), out.packed = {};
    return out;
}
// Writes the recolored copy of `source` to `target` (through a .tmp file); false with the reason in `why`.
bool compose(const std::wstring &source, const std::vector<ArcEntry> &entries, const std::map<size_t, TexturePaint> &plan,
                    const std::wstring &target, std::string &why) {
    File in(open_unhooked(source, false), source);
    std::map<size_t, ArcReplacement> replaced;
    std::vector<uint8_t> packed;
    if (!in.ok())
        return why = "a texture could not be read", false;
    std::vector<uint8_t> tex;
    for (const auto &p : plan) { // each painted texture once: a new body shape (outfit, figure) keeps its textures
        const ArcEntry &e = entries[p.first];
        if (p.second.remakes_model()) { // a model with parts' meshes hidden or moved: small, made each time
            auto unpack = [&](const ArcEntry &x, std::vector<uint8_t> &o) { return in.read(x.offset, x.packed, packed) && zlib_inflate(packed.data(), packed.size(), x.size, o); };
            if (!make_entry(entries, p.first, p.second, unpack, tex))
                return why = "the model could not be read", false;
            replaced[p.first] = replacement(tex);
            continue;
        }
        // The body, its texture sets and the hands hold the same map: one painted before, by where its packed bytes lie and the paint.
        static std::map<std::string, ArcReplacement> before; // the worker's; files, no data
        arclink::Source from;
        uint64_t at = 0;
        const std::string key = in.locate(e.offset, e.packed, from, at) ? from.path + "|" + std::to_string(from.size) + "|" + std::to_string(from.time) + "|" +
                                                                             std::to_string(at) + "|" + std::to_string(e.packed) + "|" + p.second.key : "";
        const auto hit = before.find(key);
        if (hit != before.end() && blob_there(hit->second.file, hit->second.length)) {
            replaced[p.first] = hit->second;
            continue;
        }
        if (!painted_texture(in, e, p.second, tex))
            return why = "a texture could not be read", false;
        const ArcReplacement &made = replaced[p.first] = replacement(tex);
        if (before.size() > 500)
            before.clear();
        if (!key.empty() && !made.file.empty())
            before[key] = made;
    }
    ArcWriter out(target);
    if (!arc_rebuild(entries, replaced, [&](size_t at, size_t n, std::vector<uint8_t> &b) { return out.copy(in, at, n, b); },
                     [&](const uint8_t *p, size_t n) { return out.write(p, n); }, [&](const std::string &file, size_t n) { return out.link(file, n); }) ||
        !out.finish())
        return why = "the cache file could not be written (disk full?)", false;
    return true;
}
static volatile LONG usedMb = -1, chosenMb = 0; // the folder's size at the last pass, and what the choices need of it
int cache_used_mb() { return (int)usedMb; }
int cache_chosen_mb() { return (int)chosenMb; }
// Never deletes a file being served or used in the last two minutes (archive_files.h).
bool evict(const std::set<std::wstring> &inUse, uint64_t limit, const std::set<std::string> &shuffled) {
    std::vector<CacheFile> files;
    std::map<std::string, std::wstring> paths;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((cache_folder() + L"\\*").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE)
        return false;
    uint64_t now = now_filetime();
    bool again = false;
    std::map<std::string, uint64_t> data; // the files of new data (arc_link.h): kept while an archive needs them
    do {
        if (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        std::wstring path = cache_folder() + L"\\" + d.cFileName;
        uint64_t used = (uint64_t)d.ftLastWriteTime.dwHighDateTime << 32 | d.ftLastWriteTime.dwLowDateTime;
        std::string name = utf8(path);
        paths[name] = path;
        if (cache_stale_tmp(lower(name), used, now, 10 * kMinute)) {
            DeleteFileW(path.c_str());
            continue;
        }
        const uint64_t size = (uint64_t)d.nFileSizeHigh << 32 | d.nFileSizeLow;
        if (arclink::is_blob(utf8(d.cFileName)) && !ends_with_nocase(name, ".tmp")) {
            data[name] = size;
            continue;
        }
        const bool fresh = !inUse.count(path) && used + 2 * kMinute > now;
        again = again || fresh;
        bool busy = inUse.count(path) || fresh || ends_with_nocase(name, ".tmp");
        files.push_back(CacheFile{name, size, used, busy});
    } while (FindNextFileW(h, &d));
    FindClose(h);
    unsigned deleted = 0;
    std::set<std::string> gone;
    auto remove = [&](const std::vector<std::string> &names) {
        for (const std::string &name : names)
            if (DeleteFileW(paths[name].c_str()))
                deleted++, gone.insert(name);
    };
    remove(cache_old_versions(files, [&](const std::string &path) {
        const std::string group = lower(cache_group(path));
        return shuffled.count(group.substr(0, group.find('.'))) ? "" : group;
    }));
    files.erase(std::remove_if(files.begin(), files.end(), [&](const CacheFile &f) { return gone.count(f.name) > 0; }), files.end());
    static std::map<std::string, std::vector<std::string>> known; // read once per archive as it is: "<name>|<size>"
    std::map<std::string, std::vector<std::string>> needs, seen;
    for (const CacheFile &f : files)
        if (ends_with_nocase(f.name, ".arc")) {
            const std::string key = f.name + "|" + std::to_string(f.size);
            auto k = known.find(key);
            needs[f.name] = seen[key] = k != known.end() ? k->second : cache_needs(paths[f.name]);
        }
    known.swap(seen);
    cache_share(files, needs, data);
    remove(cache_evict(files, limit));
    for (const CacheFile &f : files)
        if (!gone.count(f.name))
            for (const std::string &name : needs[f.name])
                data.erase(name);
    for (const auto &d : data) // no archive left needs it (this thread alone writes them, before their archive)
        if (!DeleteFileW(paths[d.first].c_str()))
            again = true;
    uint64_t left = 0, chosen = 0;
    for (const CacheFile &f : files) {
        left += gone.count(f.name) ? 0 : f.size;
        chosen += inUse.count(paths[f.name]) ? f.size : 0;
    }
    InterlockedExchange(&chosenMb, (LONG)((chosen + (1 << 20) - 1) >> 20));
    InterlockedExchange(&usedMb, (LONG)((left + (1 << 20) - 1) >> 20));
    if (deleted) {
        char line[64];
        snprintf(line, sizeof line, "Cache: %u old files deleted", deleted);
        log_line(line);
    }
    return again;
}

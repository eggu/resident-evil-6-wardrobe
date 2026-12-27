// Wardrobe\_cache size cap ([Cache] LimitMB in RE6.Wardrobe.ini): the files to delete, least recently used first, until
// the total is within the limit. A file being served is never deleted. Pure code from RE5 Wardrobe; tests/test_parts.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

struct CacheFile {
    std::string name;
    uint64_t size = 0, lastUse = 0; // lastUse: the file's last-write time, set to "now" whenever it is served
    bool inUse = false;
};
static const uint64_t kCacheClearAll = 1; // as a limit: every file not in use goes ("Clear cache")
// The names to delete: oldest use first (ties by name), skipping files in use, until the total is at most `limit`
// bytes. A limit of 0 is no limit.
inline std::vector<std::string> cache_evict(std::vector<CacheFile> files, uint64_t limit) {
    std::vector<std::string> out;
    uint64_t total = 0;
    for (const CacheFile &f : files)
        total += f.size;
    if (!limit || total <= limit)
        return out;
    std::sort(files.begin(), files.end(), [](const CacheFile &a, const CacheFile &b) { return a.lastUse != b.lastUse ? a.lastUse < b.lastUse : a.name < b.name; });
    for (const CacheFile &f : files) {
        if (total <= limit)
            break;
        if (f.inUse)
            continue;
        out.push_back(f.name);
        total -= f.size;
    }
    return out;
}
// The files of new data the archives share (arc_link.h, "data.*"): each counts in the size of the archive used last of
// those in need of it (`needs`: archive -> data files), so that evicting the oldest archives frees what they alone need.
inline void cache_share(std::vector<CacheFile> &files, const std::map<std::string, std::vector<std::string>> &needs, const std::map<std::string, uint64_t> &data) {
    std::vector<CacheFile *> order;
    for (CacheFile &f : files)
        order.push_back(&f);
    std::sort(order.begin(), order.end(), [](const CacheFile *a, const CacheFile *b) {
        return a->inUse != b->inUse ? a->inUse : a->lastUse != b->lastUse ? a->lastUse > b->lastUse : a->name > b->name;
    });
    std::set<std::string> counted;
    for (CacheFile *f : order)
        if (auto n = needs.find(f->name); n != needs.end())
            for (const std::string &d : n->second)
                if (auto size = data.find(d); size != data.end() && counted.insert(d).second)
                    f->size += size->second;
}
// The older versions to delete: of the files of one group (one archive under changed settings: a body shape, stockings,
// lights) those in use stay and as many of the last used before them, two in all at least: the look before comes back
// at once. `group(name)`: empty for a file that is no version of another.
template <class Group> std::vector<std::string> cache_old_versions(std::vector<CacheFile> files, Group group) {
    std::map<std::string, size_t> used, spare;
    for (const CacheFile &f : files)
        used[group(f.name)] += f.inUse;
    std::sort(files.begin(), files.end(), [](const CacheFile &a, const CacheFile &b) { return a.lastUse != b.lastUse ? a.lastUse > b.lastUse : a.name < b.name; });
    std::vector<std::string> out;
    for (const CacheFile &f : files) {
        const std::string g = group(f.name);
        if (!g.empty() && !f.inUse && ++spare[g] > (used[g] ? used[g] : 2))
            out.push_back(f.name);
    }
    return out;
}
inline bool cache_hex(const std::string &s, size_t at, size_t n) {
    return at + n <= s.size() && s.find_first_not_of("0123456789abcdef", at) >= at + n;
}
// "<archive>[.<kind>].<hash>.arc" without its hash; a painted texture "tex.<source><paint>.<size>.bin" without its paint.
inline std::string cache_group(const std::string &path) {
    const std::string name = path.substr(path.find_last_of("\\/") + 1);
    const size_t n = name.size();
    if (n > 13 && name.compare(n - 4, 4, ".arc") == 0 && name[n - 13] == '.' && cache_hex(name, n - 12, 8))
        return name.substr(0, n - 12);
    if (name.compare(0, 4, "tex.") == 0 && cache_hex(name, 4, 16))
        return name.substr(0, 12) + name.substr(20);
    return "";
}
// A leftover from a write that never finished (a crash): a *.tmp file not written for `ageLimit` (the same clock as lastUse).
inline bool cache_stale_tmp(const std::string &name, uint64_t lastUse, uint64_t now, uint64_t ageLimit) {
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".tmp") == 0 && now > lastUse && now - lastUse >= ageLimit;
}

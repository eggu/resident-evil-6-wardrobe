// Archive files for the parts worker (game side): reads and writes go through the original CreateFile, past
// the redirect, so the worker never sees its own copies.
#pragma once
#include <memory>
#include <set>
#include "arc_link.h"
#include "wardrobe.h"

struct Linked; // linked.cpp
// An open file. An archive of the cache reads as the whole archive though it is a list of other files' pieces
// (arc_link.h). `path`: where a plain archive lies, for ArcWriter to link to it; empty: it is copied.
struct File {
    HANDLE h;
    explicit File(HANDLE handle, const std::wstring &path = {}) : h(handle), path(path) {}
    ~File();
    File(const File &) = delete;
    File &operator=(const File &) = delete;
    bool ok() const { return h != INVALID_HANDLE_VALUE; }
    bool read(size_t at, size_t n, std::vector<uint8_t> &out);
    bool size(uint64_t &out);
    bool write(const uint8_t *p, size_t n);
    bool locate(uint64_t at, size_t n, arclink::Source &from, uint64_t &where); // the game's or mod's file holding the piece

  private:
    void look();
    std::wstring path;
    std::shared_ptr<Linked> linked;
    bool looked = false, broken = false;
};
// A composed archive written into the cache, for arc_rebuild and write_plan: copy() is their read, followed at once by
// the write of what it read. Nothing is at `target` until finish().
class ArcWriter {
  public:
    explicit ArcWriter(const std::wstring &target);
    ~ArcWriter();
    bool copy(File &in, size_t at, size_t n, std::vector<uint8_t> &out);
    bool write(const uint8_t *p, size_t n);
    bool link(const std::string &file, size_t n); // keep_blob's, instead of its data
    bool finish();

  private:
    std::wstring target;
    std::unique_ptr<arclink::Index> list;
    std::unique_ptr<File> whole; // without the read hooks
    arclink::Source source;
    uint64_t from = 0;
    size_t length = 0; // of the piece copy() left to link
};
// New packed data in a file of its own, which archives then link: `file` its path. False: archives take the data itself.
bool keep_blob(const std::vector<uint8_t> &data, std::string &file);
bool blob_there(const std::string &file, size_t n);
// Whether a composed archive is there and the files it is read from are as they were.
bool cache_ready(const std::wstring &path);
std::vector<std::string> cache_needs(const std::wstring &path); // the cache's files of new data an archive is read from
bool linked_open(const std::wstring &path, std::shared_ptr<Linked> &out); // false: not to be served; `out` empty: a whole file
bool linked_serve(HANDLE h, const std::shared_ptr<Linked> &list);         // the game's reads of `h` are the archive's
bool install_linked_hooks();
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
// Older versions of a file but the last (not of `shuffled` archives, lower-case stems), then the least recently used over
// the limit; never one in use. True: files used just now were left, to be looked at again in two minutes.
bool evict(const std::set<std::wstring> &inUse, uint64_t limit, const std::set<std::string> &shuffled);

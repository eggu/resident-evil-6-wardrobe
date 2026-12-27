// A story costume under a cutscene's own lights can have no shader permutation at all: the game then draws it with its
// fallback technique, flat and unlit (2-2: Sherry Extra 2's shirt body glows white in the cabin shots). How the game
// looks a draw's shader up (0x10fb2f0):
//   1. the draw's words are hashed (0x10f82a0) and looked up in the loaded packages (0x10f8620);
//   2. on a miss the words are rebuilt with the generic light words (920d5000 5dbdd000 31c2c000 -> 91801000 31c2c000
//      31c2c000) and the 64-bit key is looked up again (0x10f8710); most misses end here (2-2: 63c25fb3 -> 9c61560a);
//      a draw with no light of its own (one lit by the light buffer of a dark stage) is not looked up again;
//   3. only then the fallback technique (argument 6) is taken.
// Here a step-2 miss is answered with a made row when the loaded packages have its parts: the same words in another
// vertex format (the donor: 2-2's shirt piece, d4d934b6) and a pair of rows that differ only in that format (2-2:
// c56e33f1 / 9c61560a, the words without 75a53003). A loaded row holds pointers; the fields where the pair differ
// (vertex shader and its sampler table: [4], [6]) are taken into a copy of the donor when the donor's equal the pair's
// first row. Nothing else is changed, so the material's textures and the cut's lights stay what the game set up.
#include <algorithm>
#include <array>
#include <atomic>
#include <map>
#include <mutex>
#include <set>
#include <vector>
#include "wardrobe.h"
#include "resolve.h"
#include "shader_key.h"
#include "shader_join.h"
#include "MinHook.h"

static const unsigned kSlots = 0xa3104, kSlotCount = 6, kRowWords = 9;
typedef uint32_t(THISCALL *HashFn)(void *, const uint32_t *, uint32_t, uint32_t);
typedef void *(THISCALL *FindFn)(void *, uint32_t);
typedef void *(THISCALL *Find64Fn)(void *, uint32_t, uint32_t);
static HashFn originalHash;
static std::atomic<void *> findSelf{nullptr}; // the shader table find64 was called on: the hashes probed are its own
static void probe_swaps(void *self, const uint32_t *words, size_t count, uint32_t key, uint32_t seed);
static Find64Fn originalFind64;
static FindFn find_shader; // not hooked: the loaded packages' lookup by the low half
static const size_t kMaxWords = 256;
static thread_local uint32_t lastWords[kMaxWords]; // plain thread-locals (no destructor in the DLL)
static thread_local size_t lastCount = 0;
static thread_local uint32_t lastKey = 0, lastSeed = 0;
// The getter hashes the draw's words again for its first 64-bit lookup: a repeat. Its second one (rewritten light words)
// is not; light words are only left out there, after the game's own rewrite failed (the shot would draw the fallback).
static thread_local bool repeated = false;
static std::atomic<bool> hashMatches{true};
static std::atomic<unsigned> made{0}, notMade{0};
static std::atomic<uint32_t> servedLo{0}, servedHi{0}; // the last made row the game was given (null_texture_log)

static void learn_format(uint32_t w);
// The keys this thread had probed lately, by their low bits: most hashes repeat an earlier frame's, and need no lock.
// Good for the packages (slots) and the generation (refresh: everything forgotten) they were probed in.
static std::atomic<unsigned> generation{0};
struct Recent {
    unsigned generation;
    uintptr_t slots[kSlotCount];
    uint32_t keys[1024];
};
static thread_local Recent recentKeys;
static bool probed_lately(const void *self, uint32_t key) { // else noted as probed: the caller does it now
    Recent &r = recentKeys;
    const void *slots = (const BYTE *)self + kSlots;
    const unsigned now = generation.load();
    if (r.generation != now || memcmp(r.slots, slots, sizeof r.slots)) {
        memset(r.keys, 0, sizeof r.keys);
        memcpy(r.slots, slots, sizeof r.slots), r.generation = now;
    }
    uint32_t &kept = r.keys[key % 1024];
    if (key && kept == key)
        return true;
    kept = key;
    return false;
}
static uint32_t THISCALL key_hash(void *self, const uint32_t *words, uint32_t bytes, uint32_t seed) {
    uint32_t key = originalHash(self, words, bytes, seed);
    static std::atomic<unsigned> checks{0};
    if (words && bytes / 4 <= kMaxWords) { // the builder's own stack array (0x10fa3f0)
        repeated = key == lastKey;
        memcpy(lastWords, words, bytes), lastCount = bytes / 4, lastKey = key, lastSeed = seed;
        if (lastCount)
            learn_format(words[0]);
        if (lastCount >= 4 && !repeated && self == findSelf.load() && hashMatches && !probed_lately(self, key))
            probe_swaps(self, words, lastCount, key, seed);
        if (hashMatches && checks.load() < 4096 && checks++ < 4096 && shader_key(words, bytes / 4, seed) != key) {
            hashMatches = false;
            log_line("Shader rows off: the game's key hash differs from shader_key.h");
        }
    }
    return key;
}

// Vertex format words (a key's first word) the donors are looked for in: every one the game hashes, learned as it runs
// (a few dozen; a fixed array, written by any thread, read under no lock: a word is stored before the count grows).
static const unsigned kMaxFormats = 128;
static std::atomic<uint32_t> formatWords[kMaxFormats];
static std::atomic<unsigned> formatCount{0};
static void learn_format(uint32_t w) {
    static thread_local uint32_t last = 0; // most hashes repeat the last format
    if (w == last)
        return;
    last = w;
    unsigned n = formatCount.load();
    for (unsigned i = 0; i < n; i++)
        if (formatWords[i].load() == w)
            return;
    static std::mutex learnLock;
    std::lock_guard<std::mutex> guard(learnLock);
    n = formatCount.load();
    for (unsigned i = 0; i < n; i++)
        if (formatWords[i].load() == w)
            return;
    if (n < kMaxFormats)
        formatWords[n].store(w), formatCount.store(n + 1);
}
static std::mutex lock;
struct Answer {
    const uint32_t *row;  // made, or null
    uint32_t format;      // the words' first
    unsigned formats;     // how many formats were known then: a new one may bring a donor and its pairs
    bool less = false;    // cloth without its swing or its maps: looked at again as a null one, a better row may come
    bool newSwap = false; // null or less, and a swap into its format was learned since: looked at again, without the pairs
};
static std::map<std::pair<uint32_t, uint32_t>, Answer> answers; // lock: by (lo, hi)
static uintptr_t answeredSlots[kSlotCount];           // lock
static std::set<uint32_t> logged;                     // lock
static std::set<uint32_t> probed;                     // lock: keys probe_swaps looked at
static bool slots_changed(const void *self);
static void refresh(const void *self);
// Misses after the light rewrite not answered yet (lock): their words and how many hits there were then; looked at
// again as the shot's other lookups add hits.
static std::map<std::pair<uint32_t, uint32_t>, std::pair<std::vector<uint32_t>, size_t>> waiting;

// Light words: the cut's lights, the generic ones of the rewrite and the shadow-receiving pair (2-2 logs, 2026-11-28).
static const uint32_t kLightWords[] = {0x91801000, 0x31c2c000, 0x920d5000, 0xe1043000, 0xc8a67000, 0xbbaf1000, 0x5dbdd000, 0x741f9000,
                                       0x2eb4b000, 0xfa80b000, 0x225b6000, 0x587a2000, 0xaefc8000, 0x950a6000, 0x45fbb000};
static bool light_word(uint32_t w) {
    for (uint32_t l : kLightWords)
        if (l == w)
            return true;
    return false;
}
// Rows the loaded packages answered (lock; probe_swaps): their format, pass and other words but the lights, sorted.
struct Hit {
    uint32_t format, pass;
    std::vector<uint32_t> rest;
    const uint32_t *row;
};
static std::vector<Hit> hits;
static std::vector<uint32_t> rest_of(const uint32_t *words, size_t count) {
    std::vector<uint32_t> rest;
    for (size_t i = 2; i < count; i++)
        if (!light_word(words[i]))
            rest.push_back(words[i]);
    std::sort(rest.begin(), rest.end());
    return rest;
}
static size_t difference(const std::vector<uint32_t> &a, const std::vector<uint32_t> &b) { // both sorted
    size_t i = 0, j = 0, d = 0;
    while (i < a.size() || j < b.size())
        if (j == b.size() || (i < a.size() && a[i] < b[j]))
            i++, d++;
        else if (i == a.size() || b[j] < a[i])
            j++, d++;
        else
            i++, j++;
    return d;
}
// Last: the loaded row nearest to the words in the same pass (fewest words differing, lights aside), with its own
// lights (the cut's); a row in another format only through a learned swap (below). 2-2: the Extra costumes' skin has
// f242a000 where the loaded skin has five other words; no row of that skin exists in the cut's packages. The draw is
// lit as the nearest material is.
static const size_t kMaxDifference = 8;
static const uint32_t *with_swap(const uint32_t *donor, uint32_t from, uint32_t to);
static const uint32_t *nearest_hit(const std::vector<uint32_t> &words, std::string &how) {
    std::vector<uint32_t> rest = rest_of(words.data(), words.size());
    std::vector<std::pair<size_t, const Hit *>> nearby; // (difference * 2 + another format, hit): nearest first
    for (const Hit &h : hits)
        if (h.pass == words[1]) {
            size_t d = difference(rest, h.rest);
            if (d <= kMaxDifference)
                nearby.push_back({d * 2 + (h.format != words[0]), &h});
        }
    std::sort(nearby.begin(), nearby.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (const auto &n : nearby) {
        const Hit &h = *n.second;
        const uint32_t *row = h.format == words[0] ? h.row : with_swap(h.row, h.format, words[0]);
        if (!row)
            continue; // no learned swap for that row's shaders: the next nearest
        char text[96];
        snprintf(text, sizeof text, "nearest loaded row in format %08x, %u word(s) differing", h.format, (unsigned)(n.first / 2));
        how = text;
        return row;
    }
    return nullptr;
}
static const uint32_t *loaded(void *self, const std::vector<uint32_t> &words) {
    const uint32_t *row = (const uint32_t *)find_shader(self, shader_key(words.data(), words.size(), lastSeed));
    return row && readable(row, kRowWords * 4) ? row : nullptr;
}
// The row of the words in another format with words i and j left out (kAll: none). On the stack: a miss tries thousands.
static const size_t kAll = ~(size_t)0;
static const uint32_t *loaded_as(void *self, uint32_t format, const std::vector<uint32_t> &words, size_t i = kAll, size_t j = kAll) {
    uint32_t kept[kMaxWords];
    kept[0] = format;
    size_t n = 1;
    for (size_t k = 1; k < words.size() && n < kMaxWords; k++)
        if (k != i && k != j)
            kept[n++] = words[k];
    const uint32_t *row = (const uint32_t *)find_shader(self, shader_key(kept, n, lastSeed));
    return row && readable(row, kRowWords * 4) ? row : nullptr;
}
// A row for `words` from a donor in another format and a format pair (see the top); null when the packages lack one.
// The donor's row with the fields where a format pair differ taken from the pair's row in the draw's format, when the
// donor's fields equal the pair's other row; null when not.
// Swaps learned from pairs (lock): in format `from`, the fields holding `was` hold `is` in format `to` (the vertex
// shader for that layout). A donor with no pair of its own takes a learned swap whose `was` it holds.
struct Swap {
    uint32_t from, to, n, fields[3], was[3], is[3];
};
static std::vector<Swap> swaps;
static void learn_swap(uint32_t from, uint32_t to, const uint32_t *pa, const uint32_t *pb) {
    Swap w{from, to, 0, {}, {}, {}};
    for (unsigned i = 0; i < kRowWords && w.n <= 3; i++)
        if (pa[i] != pb[i]) {
            if (w.n < 3)
                w.fields[w.n] = i, w.was[w.n] = pa[i], w.is[w.n] = pb[i];
            w.n++;
        }
    if (!w.n || w.n > 3)
        return;
    for (const Swap &k : swaps)
        if (k.from == from && k.to == to && !memcmp(k.fields, w.fields, sizeof w.fields) && !memcmp(k.was, w.was, sizeof w.was))
            return;
    if (swaps.size() < 4096) {
        swaps.push_back(w);
        for (auto &a : answers) // misses answered null or with less are looked at again: a swap serves the words of its own format only
            a.second.newSwap = a.second.newSwap || ((!a.second.row || a.second.less) && a.second.format == to);
    }
}
// Swaps learned from the game's own lookups too: words found in their format and in another one (each key once).
static void probe_swaps(void *self, const uint32_t *words, size_t count, uint32_t key, uint32_t seed) {
    std::lock_guard<std::mutex> guard(lock);
    refresh(self);
    if (probed.size() > 200000 || !probed.insert(key).second)
        return;
    const uint32_t *row = (const uint32_t *)find_shader(self, key);
    if (!row || !readable(row, kRowWords * 4))
        return;
    if (hits.size() < 50000)
        hits.push_back({words[0], words[1], rest_of(words, count), row});
    std::vector<uint32_t> other(words, words + count);
    unsigned formats = formatCount.load();
    for (unsigned f = 0; f < formats; f++) {
        if ((other[0] = formatWords[f].load()) == words[0])
            continue;
        const uint32_t *r = (const uint32_t *)find_shader(self, shader_key(other.data(), count, seed));
        if (r && readable(r, kRowWords * 4))
            learn_swap(other[0], words[0], r, row);
    }
}
static const uint32_t *with_swap(const uint32_t *donor, uint32_t from, uint32_t to) {
    for (const Swap &w : swaps) {
        if (w.from != from || w.to != to)
            continue;
        bool holds = true;
        for (unsigned i = 0; i < w.n; i++)
            holds = holds && donor[w.fields[i]] == w.was[i];
        if (!holds)
            continue;
        uint32_t *row = new uint32_t[16]; // kept, as below
        memcpy(row, donor, kRowWords * 4);
        for (unsigned i = 0; i < w.n; i++)
            row[w.fields[i]] = w.is[i];
        return row;
    }
    return nullptr;
}
static const uint32_t *with_pair(const uint32_t *donor, const uint32_t *pa, const uint32_t *pb, unsigned &taken) {
    unsigned fields[kRowWords], n = 0;
    for (unsigned i = 0; i < kRowWords; i++)
        if (pa[i] != pb[i])
            fields[n++] = i;
    if (!n || n > 3)
        return nullptr;
    for (unsigned i = 0; i < n; i++)
        if (donor[fields[i]] != pa[fields[i]])
            return nullptr;
    uint32_t *row = new uint32_t[16]; // kept: the game may hold it for as long as the packages stay
    memcpy(row, donor, kRowWords * 4);
    for (unsigned i = 0; i < n; i++)
        row[fields[i]] = pb[fields[i]];
    taken = n;
    return row;
}
// A row for `words` from a donor in another format and a format pair (see the top); null when the packages lack one.
// The pair is the words with up to two words left out, in both formats (only when `pairs`); without one, a learned swap.
static const uint32_t *make_row(void *self, const std::vector<uint32_t> &words, std::string &how, bool pairs = true) {
    unsigned formats = formatCount.load();
    for (unsigned f = 0; f < formats; f++) {
        uint32_t other = formatWords[f].load();
        if (other == words[0])
            continue;
        const uint32_t *donor = loaded_as(self, other, words);
        if (!donor)
            continue;
        for (size_t i = 4; pairs && i < words.size(); i++)
            for (size_t j = i; j < words.size(); j++) { // j == i: one word left out
                const uint32_t *pa = loaded_as(self, other, words, i, j), *pb = pa ? loaded_as(self, words[0], words, i, j) : nullptr;
                unsigned taken = 0;
                const uint32_t *row = pb ? with_pair(donor, pa, pb, taken) : nullptr;
                if (pb)
                    learn_swap(other, words[0], pa, pb);
                if (!row)
                    continue;
                char text[160];
                if (j != i)
                    snprintf(text, sizeof text, "donor in format %08x, pair without %08x and %08x, %u field(s) taken", other, words[i], words[j], taken);
                else
                    snprintf(text, sizeof text, "donor in format %08x, pair without %08x, %u field(s) taken", other, words[i], taken);
                how = text;
                return row;
            }
        if (const uint32_t *row = with_swap(donor, other, words[0])) {
            char text[96];
            snprintf(text, sizeof text, "donor in format %08x, learned swap", other);
            how = text;
            return row;
        }
    }
    return nullptr;
}
// The same words with light words left out, fewest first and the last ones first (2-2: the shadow pair 950a6000
// 45fbb000): a loaded row, else one made as above. The draw then lacks those lights (or its shadow) but is lit.
static const uint32_t *without_lights(void *self, const std::vector<uint32_t> &words, std::string &how, bool pairs) {
    std::vector<size_t> lights; // last first, at most 8
    for (size_t i = words.size(); i-- > 4 && lights.size() < 8;)
        if (light_word(words[i]))
            lights.push_back(i);
    for (size_t n = 1; n <= lights.size(); n++)
        for (unsigned mask = 0; mask < (1u << lights.size()); mask++) {
            if ((unsigned)__builtin_popcount(mask) != n)
                continue;
            std::vector<uint32_t> kept;
            std::string dropped;
            for (size_t i = 0; i < words.size(); i++) {
                bool drop = false;
                for (size_t b = 0; b < lights.size(); b++)
                    drop = drop || ((mask >> b & 1) && lights[b] == i);
                if (!drop)
                    kept.push_back(words[i]);
                else {
                    char part[12];
                    snprintf(part, sizeof part, " %08x", words[i]);
                    dropped += part;
                }
            }
            if (const uint32_t *row = loaded(self, kept)) {
                how = "light words left out:" + dropped;
                return row;
            }
            std::string made;
            if (n > 2) // made rows only with one or two light words left out (each try walks every format and pair)
                continue;
            if (const uint32_t *row = make_row(self, kept, made, pairs)) {
                how = "light words left out:" + dropped + "; " + made;
                return row;
            }
        }
    return nullptr;
}
// Last: any one or two words left out (2-2: 039c0000, ff5be000, ca5fa000), a loaded row or a donor with a learned swap
// (no pair search: too many tries). The draw lacks that feature (a map, a layer) but is lit.
static const uint32_t *without_words(void *self, const std::vector<uint32_t> &words, std::string &how) {
    for (size_t i = 2; i < words.size(); i++)
        for (size_t j = i; j < words.size(); j++) {
            std::vector<uint32_t> kept = words;
            if (j != i)
                kept.erase(kept.begin() + j);
            kept.erase(kept.begin() + i);
            char text[64];
            snprintf(text, sizeof text, j != i ? "left out %08x %08x" : "left out %08x", words[i], words[j]);
            if (const uint32_t *row = loaded(self, kept))
                return how = text, row;
            std::string made;
            if (const uint32_t *row = make_row(self, kept, made, false))
                return how = std::string(text) + "; " + made, row;
        }
    return nullptr;
}
// Cloth. A package has rows only for what its own costumes are: cloth that swings or keeps still, whose material names a weave, a ball (a picture
// of the light by where cloth faces), both or neither, each in some formats. Ours is often another of these, and had the flat fallback. But the two
// shaders of a row do not depend on each other: the vertex shader's side is the same whatever maps the material names, the pixel shader's whatever
// the format and the swing. So a row is joined from any two that fit (equal to the packages' own wherever they have it).
// A dark stage draws cloth twice: into a buffer of the light (PS_DeferredLighting_GBufferPass), then lit by that buffer (225b6000). Cloth needs its
// row in both: missing from the first, it takes the light of what is behind it (S0101: white cuffs that glowed as the floor behind them).
static bool lists_of(const uint32_t *row, RowLists &out) {
    const uint32_t *entries = (const uint32_t *)(uintptr_t)row[1], *resources = (const uint32_t *)(uintptr_t)row[7];
    const unsigned v = entry_count(row[2]), p = entry_count(row[3]);
    if (!row[8] || row[8] > 256 || !readable(entries, (v + p) * 4) || !readable(resources, row[8] * 4))
        return false;
    out = RowLists{{entries, entries + v}, {entries + v, entries + v + p}, {resources, resources + row[8]}, row[2], row[3]};
    return true;
}
static uint32_t kept_list(const std::vector<uint32_t> &a, const std::vector<uint32_t> &b = {}) { // kept, as the made rows
    uint32_t *list = new uint32_t[a.size() + b.size()];
    std::copy(b.begin(), b.end(), std::copy(a.begin(), a.end(), list));
    return (uint32_t)(uintptr_t)list;
}
// A row for cloth: of its own swing, or kept still; with its own maps, else with none. `less`: it lacks one of them.
static const uint32_t *cloth_row(void *self, const std::vector<uint32_t> &words, bool still, std::string &how, bool pairs, bool &less) {
    ClothKind own;
    if (!cloth_kind(words, own) || (still && !own.swing))
        return nullptr;
    const unsigned swing = still ? 0 : own.swing;
    const std::string stiff = still ? ", without its swing" : "";
    std::string made;
    const uint32_t *vertex = nullptr;
    unsigned maps = 0; // of the vertex shader's row
    for (unsigned m = 0; m < 4 && !vertex; m++)
        vertex = loaded(self, cloth_words(words, {swing, m})), maps = m;
    if (!vertex && (still || own.maps)) // else it is the words themselves: find64 makes that row next
        vertex = make_row(self, cloth_words(words, {swing, maps = 0}), made, pairs), made = "; vertex side: " + made;
    RowLists a, b, both;
    if (!vertex || !lists_of(vertex, a))
        return nullptr;
    for (unsigned wanted : {own.maps, 0u}) {
        const std::string left = stiff + (wanted != own.maps ? ", without its maps" : "") + made;
        less = still || wanted != own.maps;
        if (wanted == maps)
            return how = "cloth" + left, vertex;
        for (unsigned f = 0, formats = formatCount.load() + 2; f < formats; f++) // its own, the one most cloth that swings is in, those learned
            for (unsigned i = 0; i < 12; i++) { // each way to swing, by the mesh's own skinning and by the others
                const unsigned s = i % 3;
                const uint32_t format = f == 0 ? words[0] : f == 1 ? 0x64593000 : formatWords[f - 2].load();
                const std::vector<uint32_t> same = cloth_words(words, {s, wanted});
                const uint32_t *pixel = loaded_as(self, format, i < 3 ? same : skinned(same, kSkinnings[i / 3 - 1]));
                if (!pixel || pixel[0] != vertex[0] || !lists_of(pixel, b) || !join_lists(a, b, both))
                    continue;
                uint32_t *row = new uint32_t[16]; // kept, as above
                memcpy(row, vertex, kRowWords * 4);
                row[1] = kept_list(both.vertex, both.pixel), row[3] = pixel[3], row[5] = pixel[5];
                row[7] = kept_list(both.resources), row[8] = (uint32_t)both.resources.size();
                char text[96];
                snprintf(text, sizeof text, "joined with the pixel shader of %s cloth in format %08x", s ? "swinging" : "still", format);
                return how = text + left, row;
            }
    }
    return nullptr;
}
static void refresh(const void *self) { // lock held: other packages, all over again (swaps hold the unloaded ones' shaders)
    if (slots_changed(self))
        answers.clear(), swaps.clear(), probed.clear(), hits.clear(), waiting.clear(), generation++;
}
static bool slots_changed(const void *self) { // lock held
    const uintptr_t *slots = (const uintptr_t *)((const BYTE *)self + kSlots);
    if (!memcmp(slots, answeredSlots, sizeof answeredSlots))
        return false;
    memcpy(answeredSlots, slots, sizeof answeredSlots);
    return true;
}
static void *THISCALL find64(void *self, uint32_t lo, uint32_t hi) {
    void *found = originalFind64(self, lo, hi);
    findSelf = self;
    if (found || lo != lastKey || lastCount < 4 || !hashMatches)
        return found;
    std::lock_guard<std::mutex> guard(lock);
    refresh(self);
    auto hit = answers.find({lo, hi});
    // The pair search is the long one, and its answer stays the same for the same packages and formats.
    const bool pairs = hit == answers.end() || hit->second.formats != formatCount.load();
    if (hit == answers.end() || ((!hit->second.row || hit->second.less) && (pairs || hit->second.newSwap))) {
        std::vector<uint32_t> words(lastWords, lastWords + lastCount);
        std::string how;
        bool less = false;
        const uint32_t *row = cloth_row(self, words, false, how, pairs, less);
        if (!row)
            less = false, row = make_row(self, words, how, pairs);
        if (!row)
            row = cloth_row(self, words, true, how, pairs, less);
        if (!row && !repeated)
            row = without_lights(self, words, how, pairs);
        if (!row && !repeated)
            row = without_words(self, words, how);
        if (!row && !repeated)
            row = nearest_hit(words, how);
        if (!row && !repeated)
            waiting[{lo, hi}] = {words, hits.size()};
        (row ? made : notMade)++;
        if ((row || developer_mode()) && logged.size() < 1000 && logged.insert(lo).second) {
            char line[256];
            if (row)
                snprintf(line, sizeof line, "Shader row made for %08x:%08x (%s)", lo, hi, how.c_str());
            else
                snprintf(line, sizeof line, "Shader row not made for %08x:%08x (%s):", lo, hi, repeated ? "first 64-bit lookup" : "after the light rewrite");
            std::string text = line;
            if (!row)
                for (uint32_t w : words) {
                    char part[12];
                    snprintf(part, sizeof part, " %08x", w);
                    text += part;
                }
            log_line(text.c_str());
        }
        hit = answers.insert_or_assign(std::make_pair(lo, hi), Answer{row, words[0], formatCount.load(), row && less}).first;
    } else if (!hit->second.row) {
        auto w = waiting.find({lo, hi});
        if (w != waiting.end() && hits.size() >= w->second.second + 16) {
            std::string how;
            w->second.second = hits.size();
            if (const uint32_t *row = nearest_hit(w->second.first, how)) {
                char line[160];
                snprintf(line, sizeof line, "Shader row made for %08x:%08x (%s, looked at again)", lo, hi, how.c_str());
                log_line(line);
                made++, hit->second.row = row, waiting.erase(w);
            }
        }
    }
    if (hit->second.row)
        servedLo = lo, servedHi = hi;
    return (void *)hit->second.row;
}
// A permutation made for another mesh can name a sampler (a detail map) this draw's material lacks: the
// texture binding loop (0xf36960) then reads its null texture object at 0xf369eb and crashes (0.6.1, 0.7.0). Both
// reads of that object are guarded: a null one leaves the slot as it is and goes on with the next sampler (0xf36a64).
// The vertex texture loop (0xf36490, samplers 0x101+) has the same read at 0xf3651f (0.12.2). A null object skips
// its SetTexture (0xf36536); the cache already holds null, so the cleanup loop after it unbinds the slot.
// The texture size constants loop after them (0xf36cc7, entry kinds 7 and 3) reads the same object at 0xf36d18 and
// 0xf36d68 (crash 2026-12-16, bh6+0xB36D68). A null one skips that constant: on to 0xf36ded, where the loop goes on
// after its SetPixelShaderConstant call (ecx reloaded from [esp+0x18], esp as in the loop).
static void put_jump_from(uint8_t *bytes, uintptr_t at, uintptr_t to) { // E9 rel32, for code placed at `at`
    bytes[0] = 0xe9;
    int32_t rel = (int32_t)(to - (at + 5));
    memcpy(bytes + 1, &rel, 4);
}
static bool patch_code(uintptr_t at, const std::vector<uint8_t> &bytes) {
    DWORD old;
    if (!VirtualProtect((void *)at, bytes.size(), PAGE_EXECUTE_READWRITE, &old))
        return false;
    memcpy((void *)at, bytes.data(), bytes.size());
    VirtualProtect((void *)at, bytes.size(), old, &old);
    FlushInstructionCache(GetCurrentProcess(), (void *)at, bytes.size());
    return true;
}
// The two guards live in this DLL's own code (0.7.1 put them in VirtualAlloc'd memory and the game crashed at
// start under Wine). They jump back through memory, so no register but the ones the replaced instructions set changes.
extern "C" { // where each guard goes on (the exe's own code, found at start)
uint32_t wardrobe_bind_back, wardrobe_state_back, wardrobe_bind_next, wardrobe_vertex_back, wardrobe_vertex_next, wardrobe_size7_back, wardrobe_size3_back, wardrobe_size_next;
// What the guards skipped: times and the last sampler slot (the size guards: entry index), per guard in the order below.
volatile uint32_t wardrobe_null_count[5], wardrobe_null_slot[5], wardrobe_size_entry;
}
extern "C" void wardrobe_bind_guard();
extern "C" void wardrobe_state_guard();
extern "C" void wardrobe_vertex_bind_guard();
extern "C" void wardrobe_size7_guard();
extern "C" void wardrobe_size3_guard();
asm(".text\n"
    ".globl _wardrobe_bind_guard\n"
    "_wardrobe_bind_guard:\n"   // at 0xf369eb, eax = the texture object
    "  test %eax, %eax\n"
    "  jz 1f\n"
    "  mov 0x34(%eax), %edx\n"  // the replaced mov edx,[eax+0x34]; mov ecx,[ebp+0]
    "  mov 0(%ebp), %ecx\n"
    "  jmp *_wardrobe_bind_back\n"
    "1:\n"
    "  mov %edi, _wardrobe_null_slot+0\n"
    "  incl _wardrobe_null_count+0\n"
    "  jmp *_wardrobe_bind_next\n"
    ".globl _wardrobe_state_guard\n"
    "_wardrobe_state_guard:\n"  // at 0xf36a00, edx = the texture object
    "  test %edx, %edx\n"
    "  jz 2f\n"
    "  mov 0x20(%esp), %ecx\n"  // the replaced mov ecx,[esp+0x20]; cmp byte [ecx+0x95],0 (its flags reach the je)
    "  cmpb $0, 0x95(%ecx)\n"
    "  jmp *_wardrobe_state_back\n"
    "2:\n"
    "  mov %edi, _wardrobe_null_slot+4\n"
    "  incl _wardrobe_null_count+4\n"
    "  jmp *_wardrobe_bind_next\n"
    ".globl _wardrobe_vertex_bind_guard\n"
    "_wardrobe_vertex_bind_guard:\n" // at 0xf3651f, eax = the texture object
    "  test %eax, %eax\n"
    "  jz 3f\n"
    "  mov 0x34(%eax), %edx\n"
    "  mov 0(%ebp), %ecx\n"
    "  jmp *_wardrobe_vertex_back\n"
    "3:\n"
    "  mov %ebx, _wardrobe_null_slot+8\n"
    "  incl _wardrobe_null_count+8\n"
    "  jmp *_wardrobe_vertex_next\n"
    ".globl _wardrobe_size7_guard\n"
    "_wardrobe_size7_guard:\n"  // at 0xf36d14, eax = the entry's index
    "  mov %eax, _wardrobe_size_entry\n"
    "  mov 0xc(%edi,%eax,4), %eax\n" // the replaced mov eax,[edi+eax*4+0xc]; movzx ecx,word [eax+0x20]
    "  test %eax, %eax\n"
    "  jz 4f\n"
    "  movzwl 0x20(%eax), %ecx\n"
    "  jmp *_wardrobe_size7_back\n"
    "4:\n"
    "  push _wardrobe_size_entry\n" // eax is null by now
    "  pop _wardrobe_null_slot+12\n"
    "  incl _wardrobe_null_count+12\n"
    "  jmp *_wardrobe_size_next\n"
    ".globl _wardrobe_size3_guard\n"
    "_wardrobe_size3_guard:\n"  // at 0xf36d64, the same for kind 3
    "  mov %eax, _wardrobe_size_entry\n"
    "  mov 0xc(%edi,%eax,4), %eax\n"
    "  test %eax, %eax\n"
    "  jz 5f\n"
    "  movzwl 0x20(%eax), %ecx\n"
    "  jmp *_wardrobe_size3_back\n"
    "5:\n"
    "  push _wardrobe_size_entry\n" // eax is null by now
    "  pop _wardrobe_null_slot+16\n"
    "  incl _wardrobe_null_count+16\n"
    "  jmp *_wardrobe_size_next\n");
bool install_null_texture_guard() { // before the game draws
    if (!exe.ok(Group::NullGuard))
        return false;
    const struct {
        uint32_t site;
        size_t replaced; // bytes of whole instructions
        void (*guard)();
        uint32_t *back;
    } guards[] = {{exe.bind, 6, wardrobe_bind_guard, &wardrobe_bind_back},
                  {exe.state, 11, wardrobe_state_guard, &wardrobe_state_back},
                  {exe.vertexBind, 6, wardrobe_vertex_bind_guard, &wardrobe_vertex_back},
                  {exe.size7, 8, wardrobe_size7_guard, &wardrobe_size7_back},
                  {exe.size3, 8, wardrobe_size3_guard, &wardrobe_size3_back}};
    wardrobe_bind_next = exe.next, wardrobe_vertex_next = exe.vertexNext, wardrobe_size_next = exe.sizeNext;
    for (const auto &g : guards) {
        *g.back = g.site + (uint32_t)g.replaced;
        std::vector<uint8_t> code(g.replaced, 0x90);
        put_jump_from(code.data(), g.site, (uintptr_t)g.guard);
        if (!patch_code(g.site, code))
            return false;
    }
    return true;
}

// One log line per guard, slot and made shader row: what to look for when a permutation names a texture its material
// lacks. The row is the last made one the game was given, most often the draw's own.
// ponytail: only the last slot of a frame is seen per guard; a list per guard if a report needs all of them
void null_texture_log() {
    static const char *const kGuards[] = {"pixel texture", "sampler state", "vertex texture", "texture size (kind 7)", "texture size (kind 3)"};
    static const size_t kMaxLines = 64;
    static uint32_t seen[5];
    static std::set<std::array<uint32_t, 4>> told;
    for (uint32_t i = 0; i < 5; i++) {
        const uint32_t count = wardrobe_null_count[i], times = count - seen[i], slot = wardrobe_null_slot[i], lo = servedLo, hi = servedHi;
        seen[i] = count;
        if (!times || told.size() >= kMaxLines || !told.insert({i, slot, lo, hi}).second)
            continue;
        char line[192];
        snprintf(line, sizeof line, "Null texture skipped: %s, slot %u, %u times since the last frame, last made shader row %08x:%08x", kGuards[i], slot, times, lo, hi);
        log_line(line);
    }
}
std::string shader_rows_status() {
    char line[96];
    snprintf(line, sizeof line, "%u shader rows made, %u misses without parts, %u swaps learned%s", made.load(), notMade.load(), (unsigned)swaps.size(), hashMatches ? "" : " (off)");
    return line;
}
bool install_shader_rows() {
    if (!exe.ok(Group::ShaderRows))
        return log_line(("Shader rows off, not found: " + exe.missing[(int)Group::ShaderRows]).c_str()), false;
    find_shader = (FindFn)exe.findShader;
    if (MH_CreateHook((void *)exe.keyHash, (void *)key_hash, (void **)&originalHash) != MH_OK ||
        MH_CreateHook((void *)exe.find64, (void *)find64, (void **)&originalFind64) != MH_OK ||
        MH_EnableHook((void *)exe.keyHash) != MH_OK || MH_EnableHook((void *)exe.find64) != MH_OK)
        return log_line("Shader rows off: no hooks"), false;
    log_line("Shader rows on");
    return true;
}

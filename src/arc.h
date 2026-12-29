// MT Framework archives (ARC version 7) and textures (TEX version 0x9a) of RE6, read and written without the game.
// Pure code: tests/test_arc.cpp runs it on the host. The inflater is RE5 Wardrobe's (no zlib in the ASI).
#pragma once
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

// ---- zlib inflate (RFC 1950/1951): canonical Huffman codes of up to 10 bits by one table lookup, longer ones bit by bit ----
namespace inflate_detail {
struct Bits {
    const uint8_t *in;
    size_t size, pos = 0;
    uint64_t hold = 0; // bits read ahead, the next one lowest
    int count = 0;
    bool fail = false;
    void fill(int need) { // whole bytes until `need` bits are held, or the input ends
        if (count < need && size - pos >= 4) { // `need` is 15 at most, so four more fit
            uint32_t four;
            memcpy(&four, in + pos, 4);
            hold |= (uint64_t)four << count, pos += 4, count += 32;
        }
        while (count < need && pos < size)
            hold |= (uint64_t)in[pos++] << count, count += 8;
    }
    int bits(int need) {
        fill(need);
        if (count < need)
            return fail = true, 0;
        int v = (int)(hold & ((1u << need) - 1));
        hold >>= need, count -= need;
        return v;
    }
    void align() { // to the byte boundary: the whole bytes read ahead go back to the input
        pos -= count / 8, hold = 0, count = 0;
    }
};
struct Huffman {
    static constexpr int kFast = 10;
    short count[16], symbol[288];
    uint16_t fast[1 << kFast]; // the next kFast bits -> length << 9 | symbol; 0: a longer code (or none)
    // Returns false for an over-subscribed set of code lengths.
    bool build(const short *length, int n) {
        memset(count, 0, sizeof count);
        for (int i = 0; i < n; i++)
            count[length[i]]++;
        int left = 1;
        for (int len = 1; len < 16; len++) {
            left = (left << 1) - count[len];
            if (left < 0)
                return false;
        }
        short offset[16];
        offset[1] = 0;
        for (int len = 1; len < 15; len++)
            offset[len + 1] = (short)(offset[len] + count[len]);
        for (int i = 0; i < n; i++)
            if (length[i])
                symbol[offset[length[i]]++] = (short)i;
        memset(fast, 0, sizeof fast);
        int code = 0, index = 0; // the canonical codes in `symbol` order, as decode_slow walks them
        for (int len = 1; len <= kFast; len++, code <<= 1)
            for (int k = 0; k < count[len]; k++, code++, index++) {
                int reversed = 0; // the stream holds a code's first bit lowest
                for (int b = 0; b < len; b++)
                    reversed |= ((code >> b) & 1) << (len - 1 - b);
                for (int at = reversed; at < (1 << kFast); at += 1 << len)
                    fast[at] = (uint16_t)(len << 9 | symbol[index]);
            }
        return true;
    }
    int decode_slow(Bits &s) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; len++) {
            code |= s.bits(1);
            int n = count[len];
            if (code - n < first)
                return symbol[index + (code - first)];
            index += n, first += n;
            first <<= 1, code <<= 1;
        }
        return -1;
    }
    int decode(Bits &s) const {
        s.fill(kFast);
        if (s.count >= kFast)
            if (uint16_t e = fast[s.hold & ((1u << kFast) - 1)]) {
                s.hold >>= e >> 9, s.count -= e >> 9;
                return e & 511;
            }
        return decode_slow(s); // a longer code, or the last bits of the input
    }
};
// Appends to out[0, n) (out.size() is the room).
inline bool codes(Bits &from, std::vector<uint8_t> &out, size_t &written, const Huffman &lit, const Huffman &dist) {
    static const short lbase[] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
    static const short lext[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
    static const short dbase[] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
    static const short dext[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};
    uint8_t *o = out.data();
    size_t limit = out.size(), n = written;
    Bits s = from; // of its own: a byte written to `o` could be any of `from`'s, and each would be read again
    auto end = [&](bool okay) { return from = s, written = n, okay; };
    for (;;) {
        int sym = lit.decode(s);
        if (sym < 0 || s.fail)
            return end(false);
        if (sym < 256) {
            if (n >= limit)
                return end(false);
            o[n++] = (uint8_t)sym;
        } else if (sym == 256) {
            return end(true);
        } else {
            if ((sym -= 257) >= 29)
                return end(false);
            size_t len = (size_t)lbase[sym] + s.bits(lext[sym]);
            int d = dist.decode(s);
            if (d < 0 || d >= 30)
                return end(false);
            size_t back = (size_t)dbase[d] + s.bits(dext[d]);
            if (s.fail || back > n)
                return end(false);
            size_t source = n - back, room = limit - n, copy = len < room ? len : room;
            if (back == 1) // a run of one byte
                memset(o + n, o[source], copy);
            else if (back >= 8 && copy + 8 <= room) // eight bytes at a time, each read before it is written; the
                for (size_t done = 0; done < copy; done += 8) // overrun past `copy` is written over later or cut off
                    memcpy(o + n + done, o + source + done, 8);
            else // `back` bytes at a time: each piece is whole before the next one repeats it
                for (size_t done = 0; done < copy;) {
                    size_t piece = copy - done < back ? copy - done : back;
                    memcpy(o + n + done, o + source + done, piece);
                    done += piece;
                }
            n += copy;
            if (len > room) // past the size (a prefix ends here, full)
                return end(false);
        }
    }
}
} // namespace inflate_detail

// Inflates a zlib stream of known output size; false when the data is damaged or does not give exactly that size.
// With prefix, only the stream's first `expected` bytes (a texture's header without its pixels).
inline bool zlib_inflate(const uint8_t *in, size_t size, size_t expected, std::vector<uint8_t> &out, bool prefix = false) {
    using namespace inflate_detail;
    out.resize(expected); // written in place, then cut to what was written
    size_t n = 0;
    auto done = [&](bool okay) { return out.resize(n), okay; };
    if (size < 2 || (in[0] & 0x0f) != 8 || ((in[0] << 8) | in[1]) % 31 || (in[1] & 0x20))
        return done(false);
    Bits s{in + 2, size - 2};
    static const short order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    for (int last = 0; !last;) {
        last = s.bits(1);
        int type = s.bits(2);
        if (s.fail)
            return done(false);
        if (type == 0) {
            s.align();
            if (s.pos + 4 > s.size)
                return done(false);
            size_t len = s.in[s.pos] | (s.in[s.pos + 1] << 8), inverse = s.in[s.pos + 2] | (s.in[s.pos + 3] << 8);
            s.pos += 4;
            if (len != (~inverse & 0xffff) || s.pos + len > s.size)
                return done(false);
            if (n + len > expected) {
                memcpy(out.data() + n, s.in + s.pos, expected - n), n = expected;
                return done(prefix);
            }
            if (len)
                memcpy(out.data() + n, s.in + s.pos, len);
            n += len, s.pos += len;
        } else if (type == 1 || type == 2) {
            short lengths[320];
            Huffman lit, dist;
            if (type == 1) {
                int i = 0;
                for (; i < 144; i++) lengths[i] = 8;
                for (; i < 256; i++) lengths[i] = 9;
                for (; i < 280; i++) lengths[i] = 7;
                for (; i < 288; i++) lengths[i] = 8;
                lit.build(lengths, 288);
                for (i = 0; i < 30; i++) lengths[i] = 5;
                dist.build(lengths, 30);
            } else {
                int nlen = s.bits(5) + 257, ndist = s.bits(5) + 1, ncode = s.bits(4) + 4;
                if (s.fail || nlen > 286 || ndist > 30)
                    return done(false);
                short pre[19] = {};
                for (int i = 0; i < ncode; i++)
                    pre[order[i]] = (short)s.bits(3);
                Huffman lencode;
                if (!lencode.build(pre, 19))
                    return done(false);
                for (int i = 0; i < nlen + ndist;) {
                    int sym = lencode.decode(s);
                    if (sym < 0 || s.fail)
                        return done(false);
                    if (sym < 16) {
                        lengths[i++] = (short)sym;
                        continue;
                    }
                    int value = 0, repeat;
                    if (sym == 16) {
                        if (!i)
                            return done(false);
                        value = lengths[i - 1], repeat = 3 + s.bits(2);
                    } else
                        repeat = sym == 17 ? 3 + s.bits(3) : 11 + s.bits(7);
                    if (i + repeat > nlen + ndist)
                        return done(false);
                    while (repeat--)
                        lengths[i++] = (short)value;
                }
                if (!lengths[256] || !lit.build(lengths, nlen) || !dist.build(lengths + nlen, ndist))
                    return done(false);
            }
            if (!codes(s, out, n, lit, dist))
                return done(prefix && n == expected);
        } else
            return done(false);
    }
    return done(n == expected);
}


// A zlib stream of stored (not compressed) blocks: valid for any inflater, made without a compressor.
// ponytail: recolored textures grow by their compression ratio; a real deflater if the cache size matters.
inline std::vector<uint8_t> zlib_stored(const uint8_t *data, size_t size) {
    std::vector<uint8_t> out{0x78, 0x01};
    out.reserve(size + size / 0xffff * 5 + 16);
    size_t at = 0;
    do {
        size_t n = size - at < 0xffff ? size - at : 0xffff;
        out.push_back(at + n == size ? 1 : 0);
        out.push_back((uint8_t)n), out.push_back((uint8_t)(n >> 8)), out.push_back((uint8_t)~n), out.push_back((uint8_t)(~n >> 8));
        out.insert(out.end(), data + at, data + at + n);
        at += n;
    } while (at < size);
    uint32_t s1 = 1, s2 = 0;
    for (size_t i = 0; i < size; s1 %= 65521, s2 %= 65521)
        for (const size_t end = size - i < 5552 ? size : i + 5552; i < end; i++) // as many as 32 bits can add up
            s1 += data[i], s2 += s1;
    uint32_t adler = s2 << 16 | s1;
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back((uint8_t)(adler >> shift));
    return out;
}

// ---- ARC: "ARC\0", u16 version 7, u16 count, then 80-byte rows (64-byte path, type, packed size, size | flags << 29,
// offset). The game's player archives start their data at 0x8000 and pack the entries back to back. ----
static const uint32_t kTexType = 0x241f5deb, kModelType = 0x58a15856;
static const size_t kArcDataStart = 0x8000;
struct ArcEntry {
    std::string path; // backslashes, no extension
    uint32_t type = 0, sizeField = 0; // sizeField: the size as stored, flags in its top three bits
    size_t packed = 0, size = 0, offset = 0;
};
// The entry table of an archive; empty when it is not ARC version 7 or an entry points outside the file. `data` may
// hold the head alone when fileSize says how long the whole file is.
inline std::vector<ArcEntry> arc_entries(const uint8_t *data, size_t size, size_t fileSize = 0) {
    fileSize = fileSize ? fileSize : size;
    std::vector<ArcEntry> out;
    if (size < 8 || memcmp(data, "ARC\0", 4) || (data[4] | (data[5] << 8)) != 7)
        return out;
    size_t count = data[6] | (data[7] << 8);
    if (8 + count * 80 > size)
        return out;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *e = data + 8 + i * 80;
        uint32_t field[4];
        memcpy(field, e + 64, sizeof field);
        ArcEntry a;
        a.path.assign((const char *)e, strnlen((const char *)e, 64));
        a.type = field[0], a.packed = field[1], a.sizeField = field[2], a.size = field[2] & 0x1fffffff, a.offset = field[3];
        if (a.offset > fileSize || a.packed > fileSize - a.offset)
            return std::vector<ArcEntry>();
        out.push_back(a);
    }
    return out;
}
// The head of an archive of these entries (offsets set from their packed sizes, in this order), padded to where the
// data begins. Empty for a path over 63 characters or too many entries.
inline std::vector<uint8_t> arc_header(std::vector<ArcEntry> &entries) {
    size_t head = 8 + entries.size() * 80, offset = head > kArcDataStart ? (head + 0x7fff) / 0x8000 * 0x8000 : kArcDataStart;
    if (entries.size() > 0xffff)
        return std::vector<uint8_t>();
    std::vector<uint8_t> out(offset, 0);
    memcpy(out.data(), "ARC\0\x07\0", 6);
    out[6] = (uint8_t)entries.size(), out[7] = (uint8_t)(entries.size() >> 8);
    for (size_t i = 0; i < entries.size(); i++) {
        ArcEntry &e = entries[i];
        if (e.path.size() > 63)
            return std::vector<uint8_t>();
        e.offset = offset;
        uint8_t *row = &out[8 + i * 80];
        memcpy(row, e.path.data(), e.path.size());
        uint32_t field[4] = {e.type, (uint32_t)e.packed, e.sizeField, (uint32_t)offset};
        memcpy(row + 64, field, sizeof field);
        offset += e.packed;
    }
    return out;
}
// An entry's new data: its packed (zlib) bytes and unpacked size, by entry index.
struct ArcReplacement {
    std::vector<uint8_t> packed;
    size_t size = 0;
    std::string file = {}; // or the packed data is this whole file, `length` bytes (linked.cpp keep_blob)
    size_t length = 0;
};
typedef std::function<bool(const std::string &file, size_t length)> LinkFile;
// Rewrites an archive with some entries' data replaced; every other entry's packed bytes are copied as they are, in
// the same order. `read(offset, n, out)` gets bytes of the source archive, `write(p, n)` takes the new file in order:
// neither file is held whole; `link` takes the data that is a file already. A replaced size keeps the entry's flags. False when a callback fails or a path is too long.
template <typename Read, typename Write>
inline bool arc_rebuild(std::vector<ArcEntry> entries, const std::map<size_t, ArcReplacement> &replaced, Read read, Write write,
                        const LinkFile &link = nullptr) {
    std::vector<ArcEntry> source = entries;
    for (const auto &r : replaced) {
        if (r.first >= entries.size() || r.second.size > 0x1fffffff)
            return false;
        ArcEntry &e = entries[r.first];
        e.packed = r.second.file.empty() ? r.second.packed.size() : r.second.length, e.size = r.second.size, e.sizeField = (e.sizeField & 0xe0000000u) | (uint32_t)r.second.size;
    }
    std::vector<uint8_t> head = arc_header(entries);
    if (head.empty() || !write(head.data(), head.size()))
        return false;
    std::vector<uint8_t> buffer;
    for (size_t i = 0; i < entries.size(); i++) {
        auto r = replaced.find(i);
        if (r != replaced.end()) {
            if (!(r->second.file.empty() ? write(r->second.packed.data(), r->second.packed.size()) : link(r->second.file, r->second.length)))
                return false;
        } else if (!read(source[i].offset, source[i].packed, buffer) || !write(buffer.data(), buffer.size()))
            return false;
    }
    return true;
}

// ---- TEX version 0x9a: "TEX\0", u32 0x2000009a, u32 mips | width << 6 | height << 19, u32 count | format << 8 |
// 1 << 16, then a u32 offset per mip and face. Color (_BM) maps are DXT1 (0x14) or DXT5 (0x18); no color scale.
// Specular (_MM) maps are 0x19, DXT1 blocks of a gray level; normal (_NM) maps 0x1f, DXT5 blocks with x in the alpha
// and y in the green (the stockings paint both). ----
static const uint8_t kTexDxt1 = 0x14, kTexDxt5 = 0x18, kTexSpecular = 0x19, kTexNormal = 0x1f;
inline bool tex_dxt1(uint8_t format) { return format == kTexDxt1 || format == kTexSpecular; }
struct TexInfo {
    int width = 0, height = 0, mips = 0;
    uint8_t format = 0;
    std::vector<size_t> offsets, sizes; // each mip's place in the file
};
inline size_t tex_level_size(uint8_t format, int width, int height) {
    size_t w = width > 1 ? (size_t)width : 1, h = height > 1 ? (size_t)height : 1;
    if (!tex_dxt1(format) && format != kTexDxt5 && format != kTexNormal)
        return 0;
    return ((w + 3) / 4) * ((h + 3) / 4) * (tex_dxt1(format) ? 8 : 16);
}
// A plain 2D DXT1/DXT5 texture (or a specular map); false for cube maps, other formats and damaged files.
inline bool tex_parse(const uint8_t *data, size_t size, TexInfo &out) {
    uint32_t v[3];
    if (size < 20 || memcmp(data, "TEX\0", 4))
        return false;
    memcpy(v, data + 4, sizeof v);
    out = TexInfo();
    out.mips = v[1] & 0x3f, out.width = (v[1] >> 6) & 0x1fff, out.height = (v[1] >> 19) & 0x1fff, out.format = (uint8_t)(v[2] >> 8);
    if ((v[0] & 0xffff) != 0x9a || (v[2] & 0xff) != 1 || !out.mips || out.mips > 14 || !out.width || !out.height ||
        16 + (size_t)out.mips * 4 > size)
        return false;
    // A level runs to the next one (the last to the end of the file). The game's files keep levels under 4 texels
    // short (2x2 DXT1: 2 bytes) and pad the last; only levels of whole blocks must be complete. `sizes` is what the
    // level holds of its blocks, so a short level is left alone.
    std::vector<uint32_t> at(out.mips);
    memcpy(at.data(), data + 16, at.size() * 4);
    for (int i = 0; i < out.mips; i++) {
        size_t end = i + 1 < out.mips ? at[i + 1] : size, want = tex_level_size(out.format, out.width >> i, out.height >> i);
        if (!want || at[i] < 16 + (size_t)out.mips * 4 || at[i] > end || end > size)
            return false;
        size_t have = end - at[i];
        if (have < want && (out.width >> i) >= 4 && (out.height >> i) >= 4)
            return false;
        out.offsets.push_back(at[i]), out.sizes.push_back(have < want ? have : want);
    }
    return true;
}

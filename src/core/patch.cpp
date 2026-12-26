#include "patch.h"

#include <zlib.h>

#include <algorithm>
#include <cstring>

#include "xdelta_bridge.h"

namespace patch {
namespace {

// The largest cartridge is 64 MB. Anything far above that is a corrupt or
// hostile patch asking for memory, not a game.
constexpr uint64_t kMaxSize = 256ull << 20;

Result fail(std::string why) {
    Result r;
    r.error = std::move(why);
    return r;
}

bool starts(const Bytes &b, const char *magic) {
    const size_t n = std::strlen(magic);
    return b.size() >= n && std::memcmp(b.data(), magic, n) == 0;
}

uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24; }

// A bounds checked cursor. Reads past the end return zero and set `bad`.
struct Reader {
    const uint8_t *p, *end;
    bool bad = false;
    Reader(const Bytes &b, size_t from, size_t to) : p(b.data() + std::min(from, b.size())), end(b.data() + std::min(to, b.size())) {}
    size_t left() const { return size_t(end - p); }
    uint8_t u8() {
        if (p >= end) { bad = true; return 0; }
        return *p++;
    }
    uint32_t be(int n) { uint32_t v = 0; while (n--) v = v << 8 | u8(); return v; }
    uint64_t le(int n) { uint64_t v = 0; for (int i = 0; i < n; ++i) v |= uint64_t(u8()) << (8 * i); return v; }
    // The variable length number shared by BPS and UPS.
    uint64_t vlq() {
        uint64_t value = 0, shift = 1;
        for (int i = 0; i < 10; ++i) {
            const uint8_t x = u8();
            value += (x & 0x7f) * shift;
            if (x & 0x80 || bad) return value;
            shift <<= 7;
            value += shift;
        }
        bad = true;
        return 0;
    }
};

struct IpsRecord { uint32_t offset, size; const uint8_t *data; uint8_t fill; };

bool readIps(const Bytes &p, std::vector<IpsRecord> &out, std::optional<uint32_t> &truncate) {
    Reader r(p, 5, p.size());
    while (true) {
        if (r.left() < 3) return false;
        const uint32_t offset = r.be(3);
        // "EOF" is also a legal offset, so it only ends the patch when nothing,
        // or only the three byte truncation size, follows.
        if (offset == 0x454f46 && (r.left() == 0 || r.left() == 3)) {
            if (r.left() == 3) truncate = r.be(3);
            return true;
        }
        const uint32_t size = r.be(2);
        if (size) {
            if (r.bad || r.left() < size) return false;
            out.push_back({offset, size, r.p, 0});
            r.p += size;
        } else {
            const uint32_t run = r.be(2);
            const uint8_t fill = r.u8();
            if (r.bad) return false;
            out.push_back({offset, run, nullptr, fill});
        }
    }
}

Result applyIps(const Bytes &p, const Bytes &rom) {
    std::vector<IpsRecord> records;
    std::optional<uint32_t> truncate;
    if (!readIps(p, records, truncate)) return fail("The IPS patch is cut short or damaged.");
    Result r;
    r.data = rom;
    for (const auto &rec : records) {
        const size_t end = size_t(rec.offset) + rec.size;
        if (end > r.data.size()) r.data.resize(end);
        if (rec.data) std::memcpy(r.data.data() + rec.offset, rec.data, rec.size);
        else std::memset(r.data.data() + rec.offset, rec.fill, rec.size);
    }
    if (truncate && *truncate < r.data.size()) r.data.resize(*truncate);
    return r;
}

Result applyBps(const Bytes &p, const Bytes &rom) {
    if (p.size() < 19) return fail("The BPS patch is cut short.");
    if (crc32(p.data(), p.size() - 4) != le32(&p[p.size() - 4])) return fail("The BPS patch file is damaged. Download it again.");
    Reader r(p, 4, p.size() - 12);
    const uint64_t sourceSize = r.vlq(), targetSize = r.vlq(), metaSize = r.vlq();
    if (r.bad || targetSize > kMaxSize || metaSize > r.left()) return fail("The BPS patch is damaged.");
    r.p += metaSize;
    if (rom.size() != sourceSize || crc32(rom) != le32(&p[p.size() - 12])) return fail("This patch was made for a different ROM.");

    Result out;
    out.data.resize(targetSize);
    size_t at = 0;
    int64_t sourceRel = 0, targetRel = 0;
    while (r.left()) {
        const uint64_t word = r.vlq();
        const uint64_t length = (word >> 2) + 1;
        if (r.bad || length > targetSize - at) return fail("The BPS patch is damaged.");
        switch (word & 3) {
        case 0: // Copy from the same place in the source.
            if (at + length > rom.size()) return fail("The BPS patch is damaged.");
            std::memcpy(&out.data[at], &rom[at], length);
            break;
        case 1: // Copy from the patch.
            if (length > r.left()) return fail("The BPS patch is damaged.");
            std::memcpy(&out.data[at], r.p, length);
            r.p += length;
            break;
        default: {
            const uint64_t v = r.vlq();
            const int64_t delta = v & 1 ? -int64_t(v >> 1) : int64_t(v >> 1);
            if ((word & 3) == 2) {
                sourceRel += delta;
                if (sourceRel < 0 || uint64_t(sourceRel) + length > rom.size()) return fail("The BPS patch is damaged.");
                std::memcpy(&out.data[at], &rom[size_t(sourceRel)], length);
                sourceRel += int64_t(length);
            } else {
                targetRel += delta;
                if (targetRel < 0 || uint64_t(targetRel) >= at) return fail("The BPS patch is damaged.");
                // Byte by byte: the ranges overlap on purpose to repeat a pattern.
                for (uint64_t i = 0; i < length; ++i) out.data[at + i] = out.data[size_t(targetRel) + i];
                targetRel += int64_t(length);
            }
        }
        }
        at += length;
    }
    if (at != targetSize || crc32(out.data) != le32(&p[p.size() - 8])) return fail("The patched ROM does not match the checksum in the patch.");
    out.verified = true;
    return out;
}

Result applyUps(const Bytes &p, const Bytes &rom) {
    if (p.size() < 18) return fail("The UPS patch is cut short.");
    if (crc32(p.data(), p.size() - 4) != le32(&p[p.size() - 4])) return fail("The UPS patch file is damaged. Download it again.");
    Reader r(p, 4, p.size() - 12);
    uint64_t from = r.vlq(), to = r.vlq();
    uint32_t fromCrc = le32(&p[p.size() - 12]), toCrc = le32(&p[p.size() - 8]);
    const uint32_t have = crc32(rom);
    // UPS works in both directions, so a patch can also undo itself.
    if (rom.size() == to && have == toCrc && !(rom.size() == from && have == fromCrc)) { std::swap(from, to); std::swap(fromCrc, toCrc); }
    if (r.bad || to > kMaxSize) return fail("The UPS patch is damaged.");
    if (rom.size() != from || have != fromCrc) return fail("This patch was made for a different ROM.");
    Result out;
    out.data = rom;
    out.data.resize(to);
    uint64_t at = 0;
    while (r.left()) {
        at += r.vlq();
        while (r.left()) {
            const uint8_t x = r.u8();
            if (at < to) out.data[at] = (at < rom.size() ? rom[at] : 0) ^ x;
            ++at;
            if (!x) break;
        }
        if (r.bad) return fail("The UPS patch is damaged.");
    }
    if (crc32(out.data) != toCrc) return fail("The patched ROM does not match the checksum in the patch.");
    out.verified = true;
    return out;
}

// APS for the Nintendo 64: "APS10", a type, a description, and for type 1 the
// cartridge identity and checksum of the ROM it was made for.
Result applyAps(const Bytes &p, const Bytes &rom) {
    Reader r(p, 5, p.size());
    const uint8_t type = r.u8();
    r.u8(); // Encoding method, always 0.
    for (int i = 0; i < 50; ++i) r.u8();
    if (type == 1) {
        r.u8(); // Byte order of the original file. ROMs are normalized before this.
        const uint8_t a = r.u8(), b = r.u8(), country = r.u8();
        if (rom.size() < 0x40) return fail("This patch was made for a different ROM.");
        if (rom[0x3c] != a || rom[0x3d] != b || rom[0x3e] != country) return fail("This patch was made for a different ROM.");
        for (int i = 0; i < 8; ++i)
            if (r.u8() != rom[size_t(0x10 + i)]) return fail("This patch was made for a different ROM.");
        for (int i = 0; i < 5; ++i) r.u8();
    } else if (type != 0) {
        return fail("This kind of APS patch is not supported.");
    }
    const uint64_t size = r.le(4);
    if (r.bad || size > kMaxSize) return fail("The APS patch is damaged.");
    Result out;
    out.data = rom;
    out.data.resize(size);
    while (r.left()) {
        const uint64_t offset = r.le(4);
        const uint8_t n = r.u8();
        if (n) {
            for (int i = 0; i < n; ++i) { const uint8_t v = r.u8(); if (offset + i < size) out.data[offset + i] = v; }
        } else {
            const uint8_t v = r.u8();
            const uint8_t run = r.u8();
            for (int i = 0; i < run; ++i) if (offset + i < size) out.data[offset + i] = v;
        }
        if (r.bad) return fail("The APS patch is damaged.");
    }
    return out;
}

Result applyPpf(const Bytes &p, const Bytes &rom) {
    if (p.size() < 56) return fail("The PPF patch is cut short.");
    const int version = p[5] + 1;
    size_t start = 56, end = p.size();
    bool undo = false;
    if (version == 2) {
        start = 56 + 4 + 1024;
        if (p.size() < start) return fail("The PPF patch is cut short.");
        if (le32(&p[56]) != rom.size()) return fail("This patch was made for a different ROM.");
    } else if (version == 3) {
        if (p.size() < 60) return fail("The PPF patch is cut short.");
        undo = p[58];
        if (p[57]) start = 60 + 1024; else start = 60;
    } else if (version != 1) {
        return fail("This kind of PPF patch is not supported.");
    }
    // An optional FILE_ID.DIZ comment sits after the last record.
    static const char tag[] = "@BEGIN_FILE_ID.DIZ";
    const auto found = std::search(p.begin(), p.end(), tag, tag + sizeof tag - 1);
    if (found != p.end()) end = size_t(found - p.begin());
    if (start > end) return fail("The PPF patch is damaged.");
    Reader r(p, start, end);
    Result out;
    out.data = rom;
    while (r.left()) {
        const uint64_t offset = r.le(version == 3 ? 8 : 4);
        const uint8_t n = r.u8();
        if (r.bad || offset + n > kMaxSize) return fail("The PPF patch is damaged.");
        if (offset + n > out.data.size()) out.data.resize(offset + n);
        for (int i = 0; i < n; ++i) out.data[offset + i] = r.u8();
        if (undo) for (int i = 0; i < n; ++i) r.u8();
        if (r.bad) return fail("The PPF patch is damaged.");
    }
    return out;
}

Result applyVcdiff(const Bytes &p, const Bytes &rom) {
    Result out;
    const char *why = xdelta_decode(p.data(), p.size(), rom.data(), rom.size(), kMaxSize,
        [](void *ctx, const uint8_t *data, size_t n) {
            auto *v = static_cast<Bytes *>(ctx);
            v->insert(v->end(), data, data + n);
        }, &out.data);
    if (why) {
        const std::string text = why;
        // xdelta checks a checksum per window, which fails on the wrong source.
        if (text.find("checksum") != std::string::npos || text.find("source") != std::string::npos)
            return fail("This patch was made for a different ROM.");
        return fail("The xdelta patch could not be applied: " + text);
    }
    if (out.data.empty()) return fail("The xdelta patch produced nothing.");
    return out;
}

} // namespace

uint32_t crc32(const uint8_t *data, size_t size) {
    // Android's zlib has no crc32_z. ROMs are far below the 4 GB limit of this.
    return uint32_t(::crc32(0, data, uInt(size)));
}

Format detect(const Bytes &p) {
    if (starts(p, "PATCH")) return Format::Ips;
    if (starts(p, "BPS1")) return Format::Bps;
    if (starts(p, "UPS1")) return Format::Ups;
    if (starts(p, "\xd6\xc3\xc4")) return Format::Vcdiff;
    if (starts(p, "APS10")) return Format::Aps;
    if (starts(p, "PPF")) return Format::Ppf;
    return Format::Unknown;
}

const char *name(Format f) {
    switch (f) {
    case Format::Ips: return "IPS";
    case Format::Bps: return "BPS";
    case Format::Ups: return "UPS";
    case Format::Vcdiff: return "xdelta";
    case Format::Aps: return "APS";
    case Format::Ppf: return "PPF";
    case Format::Unknown: break;
    }
    return "unknown";
}

Info inspect(const Bytes &p) {
    Info info;
    info.format = detect(p);
    if ((info.format == Format::Bps || info.format == Format::Ups) && p.size() >= 18) {
        Reader r(p, 4, p.size() - 12);
        info.sourceSize = r.vlq();
        info.targetSize = r.vlq();
        info.sourceCrc = le32(&p[p.size() - 12]);
        info.targetCrc = le32(&p[p.size() - 8]);
        info.intact = !r.bad && crc32(p.data(), p.size() - 4) == le32(&p[p.size() - 4]);
    } else if (info.format == Format::Ips) {
        std::vector<IpsRecord> records;
        std::optional<uint32_t> truncate;
        info.intact = readIps(p, records, truncate);
        for (const auto &r : records) info.targetSize = std::max<uint64_t>(info.targetSize, uint64_t(r.offset) + r.size);
    } else if (info.format == Format::Unknown) {
        info.intact = false;
    }
    return info;
}

Result apply(const Bytes &p, const Bytes &rom) {
    if (rom.empty()) return fail("The source ROM is empty.");
    switch (detect(p)) {
    case Format::Ips: return applyIps(p, rom);
    case Format::Bps: return applyBps(p, rom);
    case Format::Ups: return applyUps(p, rom);
    case Format::Vcdiff: return applyVcdiff(p, rom);
    case Format::Aps: return applyAps(p, rom);
    case Format::Ppf: return applyPpf(p, rom);
    case Format::Unknown: break;
    }
    return fail("This is not a patch format Cartwright knows.");
}

std::vector<IpsWrite> ipsWrites(const Bytes &p) {
    std::vector<IpsRecord> records;
    std::optional<uint32_t> truncate;
    std::vector<IpsWrite> out;
    if (detect(p) == Format::Ips && readIps(p, records, truncate))
        for (const auto &r : records) if (r.size) out.push_back({r.offset, r.size, r.data ? r.data[0] : r.fill});
    return out;
}

} // namespace patch

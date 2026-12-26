#include "rom.h"

#include <algorithm>
#include <cctype>
#include <cstring>

namespace rom {
namespace {

struct Map { size_t header; uint8_t mode; };

// Where the internal header is: LoROM, HiROM, or their extended versions.
int score(const Bytes &d, size_t at) {
    if (at + 0x40 > d.size()) return -1;
    const uint8_t *h = &d[at];
    int s = 0;
    const int sum = h[0x1e] | h[0x1f] << 8, inverse = h[0x1c] | h[0x1d] << 8;
    if ((sum ^ inverse) == 0xffff) s += 4;
    const int reset = h[0x3c] | h[0x3d] << 8;
    if (reset >= 0x8000) s += 2;
    const int mode = h[0x15] & 0x2f;
    const bool hi = (at & 0xffff) == 0xffc0;
    if (hi ? (mode == 0x21 || mode == 0x25) : (mode == 0x20 || mode == 0x22 || mode == 0x23)) s += 3;
    int printable = 0;
    for (int i = 0; i < 21; ++i) printable += h[i] >= 0x20 && h[i] < 0x7f;
    if (printable == 21) s += 2;
    return s;
}

size_t findHeader(const Bytes &d, int *best = nullptr) {
    size_t where = 0;
    int top = -1;
    // The extended locations come first so they win a tie on big ROMs, where
    // the normal location often holds a copy.
    for (size_t at : {size_t(0x40ffc0), size_t(0x407fc0), size_t(0x7fc0), size_t(0xffc0)}) {
        const int s = score(d, at);
        if (s > top) { top = s; where = at; }
    }
    if (best) *best = top;
    return where;
}

} // namespace

const char *id(Platform p) {
    switch (p) {
    case Platform::Snes: return "snes";
    case Platform::N64: return "n64";
    case Platform::Nes: return "nes";
    case Platform::Gb: return "gb";
    case Platform::Gba: return "gba";
    case Platform::Genesis: return "genesis";
    case Platform::Unknown: break;
    }
    return "other";
}

Platform fromId(const std::string &s) {
    for (Platform p : {Platform::Snes, Platform::N64, Platform::Nes, Platform::Gb, Platform::Gba, Platform::Genesis})
        if (s == id(p)) return p;
    return Platform::Unknown;
}

Platform fromExtension(std::string e) {
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return std::tolower(c); });
    if (e == "sfc" || e == "smc" || e == "swc" || e == "fig") return Platform::Snes;
    if (e == "z64" || e == "n64" || e == "v64") return Platform::N64;
    if (e == "nes") return Platform::Nes;
    if (e == "gb" || e == "gbc") return Platform::Gb;
    if (e == "gba") return Platform::Gba;
    if (e == "md" || e == "gen") return Platform::Genesis;
    return Platform::Unknown;
}

const char *extension(Platform p) {
    switch (p) {
    case Platform::Snes: return "sfc";
    case Platform::N64: return "z64";
    case Platform::Nes: return "nes";
    case Platform::Gb: return "gb";
    case Platform::Gba: return "gba";
    case Platform::Genesis: return "md";
    case Platform::Unknown: break;
    }
    return "rom";
}

Rom normalize(Bytes raw, Platform platform) {
    Rom r;
    r.platform = platform;
    if (platform == Platform::Snes && raw.size() % 1024 == 512 && raw.size() > 0x8000) {
        r.header.assign(raw.begin(), raw.begin() + 512);
        raw.erase(raw.begin(), raw.begin() + 512);
    } else if (platform == Platform::N64 && raw.size() >= 4 && raw.size() % 4 == 0) {
        // The first word is always 80 37 12 40 in the console's own order.
        if (raw[0] == 0x37 && raw[1] == 0x80) {
            for (size_t i = 0; i < raw.size(); i += 2) std::swap(raw[i], raw[i + 1]);
        } else if (raw[0] == 0x40 && raw[1] == 0x12) {
            for (size_t i = 0; i < raw.size(); i += 4) std::reverse(raw.begin() + long(i), raw.begin() + long(i) + 4);
        }
    }
    r.data = std::move(raw);
    return r;
}

bool snesHeaderLooksRight(const Bytes &d) {
    int best = 0;
    findHeader(d, &best);
    return best >= 5;
}

namespace {

Bytes withHeader(const Rom &rom) {
    Bytes b = rom.header.empty() ? Bytes(512, 0) : rom.header;
    b.insert(b.end(), rom.data.begin(), rom.data.end());
    return b;
}

// The checksum stored in the internal header against one worked out from the
// ROM. The console sees a ROM that is not a power of two with its last part
// repeated until it fills one, and the checksum covers what it sees.
bool checksumMatches(const Bytes &d) {
    int best = 0;
    const size_t at = findHeader(d, &best);
    if (best < 5) return false;
    size_t whole = 1;
    while (whole * 2 <= d.size()) whole *= 2;
    uint32_t sum = 0;
    for (size_t i = 0; i < whole; ++i) sum += d[i];
    if (const size_t rest = d.size() - whole) {
        size_t span = 1;
        while (span < rest) span *= 2;
        uint32_t part = 0;
        for (size_t i = 0; i < span; ++i) part += d[whole + i % rest];
        sum += part * uint32_t(whole / span);
    }
    return (sum & 0xffff) == uint32_t(d[at + 0x1e] | d[at + 0x1f] << 8);
}

} // namespace

HeaderGuess guessHeader(const Bytes &ips, const Rom &rom) {
    const std::vector<patch::IpsWrite> writes = patch::ipsWrites(ips);
    const Bytes headered = withHeader(rom);
    const Bytes plainOut = patch::apply(ips, rom.data).data;
    Bytes headOut = patch::apply(ips, headered).data;
    if (writes.empty() || headOut.size() <= 512) return {false, false};
    headOut.erase(headOut.begin(), headOut.begin() + 512);

    // Positive means a header, negative means none.
    double score = 0;
    // A patch in the wrong place overwrites the internal header with junk.
    score += 6 * (int(snesHeaderLooksRight(headOut)) - int(snesHeaderLooksRight(plainOut)));
    // A checksum that comes out right cannot be a coincidence.
    score += 8 * (int(checksumMatches(headOut)) - int(checksumMatches(plainOut)));
    // Expanded ROMs end on a bank boundary.
    size_t end = 0;
    for (const auto &w : writes) end = std::max(end, size_t(w.offset) + w.size);
    if (end > rom.data.size() + 512) score += end % 0x8000 == 0x200 ? 5 : end % 0x8000 == 0 ? -5 : 0;
    int same = 0, sameHeadered = 0;
    for (const auto &w : writes) {
        // New code and data tend to start at the start of a bank.
        if (w.offset % 0x8000 == 0x200) score += 1;
        else if (w.offset % 0x8000 == 0 && w.offset) score -= 1;
        // A diff tool never starts a record with a byte that is already there,
        // so the alignment where that happens is the wrong one.
        if (w.offset < rom.data.size()) {
            same += rom.data[w.offset] == w.first;
            sameHeadered += headered[w.offset] == w.first;
        }
    }
    // Some tools do write such records, so what counts is the difference.
    score += std::clamp((same - sameHeadered) * 0.75, -6.0, 6.0);
    return {score >= 2, score >= 2 || score <= -2};
}

patch::Result apply(const Bytes &p, const Rom &rom, Header header, HeaderGuess *decided) {
    HeaderGuess guess{header == Header::Yes, true};
    if (decided) *decided = guess;
    if (rom.platform != Platform::Snes) return patch::apply(p, rom.data);

    const auto headered = [&] {
        patch::Result r = patch::apply(p, withHeader(rom));
        if (r.ok() && r.data.size() > 512) r.data.erase(r.data.begin(), r.data.begin() + 512);
        return r;
    };
    if (header == Header::Yes) return headered();

    if (header == Header::Auto && patch::detect(p) == patch::Format::Ips) {
        guess = guessHeader(p, rom);
        if (decided) *decided = guess;
        return guess.headered ? headered() : patch::apply(p, rom.data);
    }
    // Every other format can tell when the source is wrong, so just try.
    patch::Result plain = patch::apply(p, rom.data);
    if (plain.ok() || header == Header::No) return plain;
    patch::Result with = headered();
    if (!with.ok()) return plain;
    if (decided) decided->headered = true;
    return with;
}

} // namespace rom

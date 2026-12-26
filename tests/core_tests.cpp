// The patch engine against patches written out by hand, plus damaged input.
// tests/crosscheck.sh compares it with Flips and xdelta3 on random ROMs.
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>

#include "rom.h"

using patch::Bytes;
static int failures = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); ++failures; } } while (0)

static Bytes text(const std::string &s) { return Bytes(s.begin(), s.end()); }
static void le32(Bytes &b, uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> (8 * i))); }
static void vlq(Bytes &b, uint64_t v) {
    while (true) { const uint8_t x = v & 0x7f; v >>= 7; if (!v) { b.push_back(x | 0x80); return; } b.push_back(x); --v; }
}
static Bytes read(const char *path) {
    std::ifstream f(path, std::ios::binary);
    return Bytes(std::istreambuf_iterator<char>(f), {});
}

static void setChecksum(Bytes &d) {
    d[0x7fdc] = d[0x7fdd] = 0xff; d[0x7fde] = d[0x7fdf] = 0;
    uint32_t sum = 0;
    for (uint8_t b : d) sum += b;
    d[0x7fde] = uint8_t(sum); d[0x7fdf] = uint8_t(sum >> 8);
    d[0x7fdc] = uint8_t(~sum); d[0x7fdd] = uint8_t(~sum >> 8);
}

// A LoROM image with a valid internal header. Like a real game, its bytes
// repeat a lot: tables and tile maps rather than noise.
static Bytes snesRom(size_t size = 0x80000) {
    Bytes d(size);
    std::mt19937 r(7);
    for (size_t i = 0; i < size; ++i)
        d[i] = (i / 4096) % 3 == 2 ? 0xff : r() % 4 ? d[i < 16 ? 0 : i - 1 - r() % 15] : uint8_t(r());
    std::memcpy(&d[0x7fc0], "CARTWRIGHT TEST ROM  ", 21);
    d[0x7fd5] = 0x20;
    d[0x7ffc] = 0x00; d[0x7ffd] = 0x80;
    setChecksum(d);
    return d;
}

// The simplest diff tool: a record per run of changed bytes.
static Bytes makeIps(const Bytes &a, const Bytes &b) {
    Bytes p = text("PATCH");
    for (size_t i = 0; i < b.size();) {
        if (i < a.size() && a[i] == b[i]) { ++i; continue; }
        size_t n = 0;
        while (i + n < b.size() && n < 0xffff && (i + n >= a.size() || a[i + n] != b[i + n])) ++n;
        for (int s : {16, 8, 0}) p.push_back(uint8_t(i >> s));
        p.push_back(uint8_t(n >> 8)); p.push_back(uint8_t(n));
        p.insert(p.end(), b.begin() + long(i), b.begin() + long(i + n));
        i += n;
    }
    for (char c : {'E', 'O', 'F'}) p.push_back(uint8_t(c));
    return p;
}

static void ips() {
    Bytes p = text("PATCH");
    for (int c : {0, 0, 2, 0, 3, 0x78, 0x79, 0x7a, /* run */ 0, 0, 8, 0, 0, 0, 4, 0x2e}) p.push_back(uint8_t(c));
    Bytes cut = p;
    for (char c : {'E', 'O', 'F'}) p.push_back(uint8_t(c));
    CHECK(patch::apply(p, text("abcdefgh")).data == text("abxyzfgh...."));
    for (int c : {0, 0, 6}) p.push_back(uint8_t(c));
    CHECK(patch::apply(p, text("abcdefgh")).data == text("abxyzf"));
    CHECK(!patch::apply(cut, text("abcdefgh")).ok());
}

static void bpsAndUps() {
    const Bytes src = text("hello hello world"), dst = text("hello brave world, ababababab");
    Bytes p = text("BPS1");
    vlq(p, src.size()); vlq(p, dst.size()); vlq(p, 0);
    auto act = [&](int kind, size_t n) { vlq(p, (n - 1) << 2 | unsigned(kind)); };
    act(0, 6);
    act(1, 6); for (char c : std::string("brave ")) p.push_back(uint8_t(c));
    act(2, 5); vlq(p, 12 << 1);
    act(1, 4); for (char c : std::string(", ab")) p.push_back(uint8_t(c));
    act(3, 8); vlq(p, 19 << 1);
    le32(p, patch::crc32(src)); le32(p, patch::crc32(dst)); le32(p, patch::crc32(p));
    const auto r = patch::apply(p, src);
    CHECK(r.ok() && r.verified && r.data == dst);
    CHECK(!patch::apply(p, dst).ok());
    CHECK(patch::inspect(p).sourceCrc == patch::crc32(src));

    Bytes u = text("UPS1");
    const Bytes a = text("0123456789"), b = text("01x3456789++");
    vlq(u, a.size()); vlq(u, b.size());
    vlq(u, 2); u.push_back('2' ^ 'x'); u.push_back(0);
    vlq(u, 6); u.push_back('+'); u.push_back('+'); u.push_back(0);
    le32(u, patch::crc32(a)); le32(u, patch::crc32(b)); le32(u, patch::crc32(u));
    CHECK(patch::apply(u, a).data == b);
    CHECK(patch::apply(u, b).data == a);

    // No damaged file may crash or slip through.
    std::mt19937 rng(1);
    for (int i = 0; i < 20000; ++i) {
        Bytes bad = i & 1 ? p : u;
        const size_t cut = i % 3 ? bad.size() : rng() % bad.size();
        bad.resize(cut);
        for (int k = 0; k < 3 && bad.size() > 5; ++k) bad[4 + rng() % (bad.size() - 4)] = uint8_t(rng());
        if (i % 5 == 0 && bad.size() > 8) { bad.resize(bad.size() - 4); le32(bad, patch::crc32(bad)); }
        const auto x = patch::apply(bad, i & 1 ? src : a);
        CHECK(!x.ok() || x.data == (i & 1 ? dst : b));
        patch::inspect(bad);
    }
}

static void n64ByteOrder() {
    const Bytes big = {0x80, 0x37, 0x12, 0x40, 1, 2, 3, 4};
    CHECK(rom::normalize({0x37, 0x80, 0x40, 0x12, 2, 1, 4, 3}, rom::Platform::N64).data == big);
    CHECK(rom::normalize({0x40, 0x12, 0x37, 0x80, 4, 3, 2, 1}, rom::Platform::N64).data == big);
    CHECK(rom::normalize(big, rom::Platform::N64).data == big);
}

// IPS cannot say whether it expects a copier header, so the engine works it
// out. A guess it calls sure must be right.
static void copierHeader() {
    const Bytes clean = snesRom();
    Bytes headeredDump(512, 0);
    headeredDump.insert(headeredDump.end(), clean.begin(), clean.end());
    enum Kind { FixedChecksum, Expanded, EditsOnly };
    const char *kinds[] = {"checksum updated", "ROM expanded", "a few edits only"};
    for (Kind kind : {FixedChecksum, Expanded, EditsOnly}) {
        int wrong = 0, sure = 0, sureAndWrong = 0, total = 0;
        for (unsigned seed = 0; seed < 60; ++seed) {
            std::mt19937 rng(seed);
            Bytes hacked = clean;
            if (kind == Expanded) hacked.resize(clean.size() * 2, 0);
            for (int e = 0, edits = 6 + int(rng() % 60); e < edits; ++e) {
                size_t at = rng() % (clean.size() - 300);
                if (at < 0x8400 && at + 300 > 0x7c00) at += 0x9000;
                for (size_t i = 0, n = 4 + rng() % 200; i < n; ++i) hacked[at + i] = rng() % 3 ? hacked[at + i - 3] : uint8_t(rng());
            }
            if (kind == FixedChecksum) setChecksum(hacked);
            Bytes headeredHack(512, 0);
            headeredHack.insert(headeredHack.end(), hacked.begin(), hacked.end());
            for (const Bytes &dump : {clean, headeredDump}) {
                const rom::Rom r = rom::normalize(dump, rom::Platform::Snes);
                CHECK(r.data == clean);
                for (bool headered : {false, true}) {
                    const Bytes p = headered ? makeIps(headeredDump, headeredHack) : makeIps(clean, hacked);
                    rom::HeaderGuess guess;
                    const auto out = rom::apply(p, r, rom::Header::Auto, &guess);
                    const bool right = out.ok() && out.data == hacked;
                    ++total; wrong += !right; sure += guess.sure; sureAndWrong += guess.sure && !right;
                    CHECK(rom::apply(p, r, headered ? rom::Header::Yes : rom::Header::No).data == hacked);
                }
            }
        }
        std::printf("copier header, %s: %d of %d wrong, sure of %d, sure but wrong %d\n", kinds[kind], wrong, total, sure, sureAndWrong);
        CHECK(sureAndWrong == 0);
        if (kind != EditsOnly) CHECK(wrong == 0);
    }
}

int main(int argc, char **argv) {
    // core_tests apply <patch> <rom> <out>, for tests/crosscheck.sh
    if (argc == 5 && !std::strcmp(argv[1], "apply")) {
        const auto r = patch::apply(read(argv[2]), read(argv[3]));
        if (!r.ok()) { std::printf("%s\n", r.error.c_str()); return 1; }
        std::ofstream(argv[4], std::ios::binary).write(reinterpret_cast<const char *>(r.data.data()), long(r.data.size()));
        return 0;
    }
    ips();
    bpsAndUps();
    n64ByteOrder();
    copierHeader();
    std::printf(failures ? "%d checks failed\n" : "all core checks passed\n", failures);
    return failures != 0;
}

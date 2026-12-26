// The patch engine. Plain C++ with no Qt, so the desktop app, the Android app
// and the command line all share exactly this code.
#pragma once
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace patch {

using Bytes = std::vector<uint8_t>;

enum class Format { Unknown, Ips, Bps, Ups, Vcdiff, Aps, Ppf };

struct Info {
    Format format = Format::Unknown;
    // Only BPS and UPS say which ROM they expect and what they produce.
    std::optional<uint32_t> sourceCrc, targetCrc;
    uint64_t sourceSize = 0, targetSize = 0;
    // False when the patch file itself fails its own checksum.
    bool intact = true;
};

struct Result {
    Bytes data;
    std::string error;
    // True when a checksum in the patch confirmed the output.
    bool verified = false;
    bool ok() const { return error.empty(); }
};

uint32_t crc32(const uint8_t *data, size_t size);
inline uint32_t crc32(const Bytes &b) { return crc32(b.data(), b.size()); }

Format detect(const Bytes &patch);
const char *name(Format format);
Info inspect(const Bytes &patch);
Result apply(const Bytes &patch, const Bytes &rom);

// One write in an IPS patch, for working out how the patch is aligned.
struct IpsWrite { uint32_t offset, size; uint8_t first; };
std::vector<IpsWrite> ipsWrites(const Bytes &patch);

} // namespace patch

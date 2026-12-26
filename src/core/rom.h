// What a ROM file is, once the packaging differences between dumps are gone.
#pragma once
#include <string>

#include "patch.h"

namespace rom {

using patch::Bytes;

enum class Platform { Unknown, Snes, N64, Nes, Gb, Gba, Genesis };

struct Rom {
    Bytes data;        // Normalized: no SNES copier header, N64 in big endian order.
    Bytes header;      // The SNES copier header that was removed, if there was one.
    Platform platform = Platform::Unknown;
};

const char *id(Platform p);
Platform fromId(const std::string &id);
Platform fromExtension(std::string extension);
// The extension an emulator expects for a finished ROM.
const char *extension(Platform p);

Rom normalize(Bytes raw, Platform platform);

// True when the SNES internal header sits where the hardware looks for it.
bool snesHeaderLooksRight(const Bytes &rom);

// Whether a patch was made for a ROM with a 512 byte copier header.
enum class Header { Auto, No, Yes };

struct HeaderGuess {
    bool headered = false;
    // False when the patch gives nothing to go on and this is only the usual
    // default. The app then offers to patch again the other way.
    bool sure = true;
};

// IPS has no checksum, so a patch made for a headered ROM applies without
// complaint to a clean one and produces garbage. This weighs the evidence.
HeaderGuess guessHeader(const Bytes &ips, const Rom &rom);

// Applies a patch, working out the copier header question for SNES games.
patch::Result apply(const Bytes &patch, const Rom &rom, Header header, HeaderGuess *decided = nullptr);

} // namespace rom

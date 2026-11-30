#pragma once
// The pictures the cars' reflection map is made of (docs/formats/ENV_MAP.md): the file the race loader reads for the course (`R5.ALL` entry 261 plus a byte of the
// executable's table, indexed by the course key) is a bundle of one DMA chain that uploads them into the chip's memory, and the reflection routine names them by texture register.
// Played here into a memory of its own and read back; the chip's memory is dropped with the function.
#include <array>
#include <cstdint>
#include <span>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/release.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

// The three pictures of one file, as they are stored (indexed, with their palettes). A picture the file does not upload (the files of entries 263 to 268 hold no sky, ENV_MAP.md 2) is the memory's zero: black.
struct ReflectionSources {
  CpuTexture sky;         // 128 x 128: mode 2 stretches it over the whole map
  // The strips, indexed by the game's reflection mode as its word table is (`ReflectionRelease::stripTex0`): entry 0 is empty, 1 is 128 x 128, 2 and 3 are 256 x 128 (mode 3's are the low nibbles of the words mode 2's
  // are the high nibbles of).
  std::array<CpuTexture, kReflectionStripEntries> strips;
  // Whether the file uploads mode 3's picture and its palette (`0x2399`): the entries 262, 264, 266 and 268 do, the others do not, and what the game's strips read then is what an earlier upload left in the chip's
  // memory, which no file holds. `strips[3]` of such a file is read from an empty memory.
  bool hasModeThree = false;
};

// The archive entry the loader reads for course key `courseKey`: the release's first entry plus the executable's byte for the key. A key past the table, or a byte that puts the entry before the
// first, is refused.
core::Outcome<std::uint32_t> reflectionEntryOf(const ReleaseInfo& release, const ExecutableImage& image, std::uint32_t courseKey);

// Plays the entry's chain and reads the three pictures the release's registers name. Fails, saying what, for a file that is not a bundle of one chain, a chain that is more than plain transfers
// and fills, or a register the readback refuses.
core::Outcome<ReflectionSources> readReflectionSources(std::span<const std::uint8_t> entry, const ReflectionRelease& release);

// The same for an archive entry named outright (the opening cinematic's, which is no course's: the release's first reflection file).
core::Outcome<ReflectionSources> loadReflectionSourcesOfEntry(GameFiles& game, std::uint32_t entry);

// The whole path for course key `courseKey`: the entry, read from the archive and played. Fails with the step's name.
core::Outcome<ReflectionSources> loadReflectionSources(GameFiles& game, const ExecutableImage& image, std::uint32_t courseKey);

}  // namespace kamata::assets

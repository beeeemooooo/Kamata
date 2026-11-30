#pragma once
// The pictures of a HUD kind (docs/formats/HUD.md 3): the files the game loads for it, played into image memories in its order (the files of a family
// upload into the same places, so the order matters), the common file's race sheet every kind shares, and the texture each sprite names read out of one. A memory is a working area of this layer; what
// leaves it is `CpuTexture`.
#include <cstdint>
#include <span>

#include "assets/hud/hud_files.h"
#include "assets/r5_archive.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/gs_image_memory.h"
#include "core/outcome.h"
#include "core/status.h"

namespace kamata::assets {

// The two image memories a kind's own files upload into. The game sends the files again each frame (the tachometer file before the tachometer, the panel files at the end of the
// tachometer's block, so the sprites see what the previous frame's uploads left: hud-state.md 4), so a file that overwrites another's blocks does not destroy it: each family has a memory of its own here.
struct HudSheets {
  explicit HudSheets(std::uint8_t fill = 0) : tachometer(fill), panels(fill) {}
  gs::ImageMemory tachometer;  // the tachometer file's pictures (left as it is for a kind that has a needle file instead)
  gs::ImageMemory panels;      // the two panel files', the first played over the second (the state the game's uploads leave, hud-state.md 4)
};

// Plays the picture files of `files` into their memories: the tachometer file, then the panel files in the order the game's end-of-frame uploads leave them (the second, then the first). A needle file holds no picture and is not played.
// Which order the panel files are played in. Unlit: the second, then the first (the state the end-of-frame uploads of `0x2538F0` leave, hud-state.md 4: verified by the picture of an unlit
// frame). Lit (the car in the dark): the first, then the second, which puts the second file's palettes over the first's. The lit order is a model that reproduces Fukami's lit frames (teal,
// hud.md 9.3: ours, assumed); it contradicts the reading of `0x2524E0` that the first file is always sent last, and the original's mechanism is not known.
enum class HudLight : std::uint8_t { Unlit, Lit };

// Plays the picture files of `files` into their memories: the tachometer file, then the panel files in the order of `light`. A needle file holds no picture and is not played.
core::Status composeHudSheets(R5Archive& archive, const HudFiles& files, HudSheets& sheets, HudLight light);

// Plays one section of an R5 pack (a chain of picture uploads) into `memory`: the one function behind the common sheet and the course map. Fails, saying which section, for a
// section that is missing or is no chain. The pack is the bytes of the entry (no archive: a test makes them).
core::Status playHudPackSection(std::span<const std::uint8_t> pack, std::uint32_t section, gs::ImageMemory& memory);

// The race sheet of the common file (the position, lap and time panels and their digits), which every kind shares: section `commonRaceSheetSection` of the pack at `commonEntry`.
core::Status composeHudCommonSheet(R5Archive& archive, const HudRelease& release, gs::ImageMemory& common);

// One section of the common file played into `memory` (the race sheet is `commonRaceSheetSection`, the text's palette `commonTextSection`).
core::Status composeHudCommonSection(R5Archive& archive, const HudRelease& release, std::uint32_t section, gs::ImageMemory& memory);

// The picture of the course map of the race's course (the file `courseMapFirstEntry + course`, section `courseMapSection`), played into `map`; the map's sprite is cut from it. Fails for a
// course the release has no map for (`courseMapCount`).
core::Status composeHudMapSheet(R5Archive& archive, const HudRelease& release, std::uint32_t course, gs::ImageMemory& map);

// The texture the register value `texture` names, read from `memory`: 4-bit or 8-bit indexed with a 32-bit palette in the first layout, or 32-bit
// colour. Fails, saying which field, for anything else. The memory wraps at its end, as the chip's does.
core::Outcome<CpuTexture> readHudTexture(const gs::ImageMemory& memory, std::uint64_t texture);

}  // namespace kamata::assets

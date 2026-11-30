#pragma once
// The cinematic's 2D pictures (docs/formats/CINEMATIC.md 6): the five cards (sections 0x8E to 0x92 of the character pack, each an LHA-packed transfer chain), the banner (0x93) and the flare (0x8C), converted at load
// to plain pictures. A chain is a DMA chain of one data tag, its packets and the return tag; the packets are read with the title's reader (`readPictureStream`: each transfer a rectangle, an indexed picture followed by
// its palette). A picture carries the buffer block, the palette's block and the rectangle's corner of the transfer, which is what the game's draws name; the pictures' meaning (which is shown when, where) is the draw's.
#include <cstdint>
#include <span>
#include <vector>

#include "assets/picture_run.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/title_art.h"
#include "core/outcome.h"

namespace kamata::assets {

using CinematicPicture = RunPicture;
using CinematicPictures = PictureRun;

// The packets of a DMA chain of data tags followed by the return tag, in order. Refuses a tag of another kind, data past the end, and a chain that does not end in the return tag at its last 16 bytes.
core::Outcome<std::vector<std::uint8_t>> chainPackets(std::span<const std::uint8_t> chain);

// The pictures of card `card` (0 to 4) of the character pack `pack`: the section is unpacked with `lhaDecode`, then read as a chain.
core::Outcome<CinematicPictures> readCinematicCard(std::span<const std::uint8_t> pack, std::uint32_t card);

// Plays card `card`'s chain, and the flare's, into `memory` as the chip would receive it. Load time only: `CinematicTextureResolver` plays each chain once and reads the textures the registers name out of it (`readHudTexture`),
// and keeps them as pictures; no memory is kept for play (docs/formats/CINEMATIC.md 6.5). The pictures `readCinematicCard` lists are the same transfers cut one by one.
core::Status playCinematicCard(std::span<const std::uint8_t> pack, std::uint32_t card, gs::ImageMemory& memory);
core::Status playCinematicFlare(std::span<const std::uint8_t> pack, gs::ImageMemory& memory);
core::Status playCinematicRings(std::span<const std::uint8_t> pack, gs::ImageMemory& memory);   // section 0x8D, shot 37's ring picture

// The banner (section 0x93) and the flare (0x8C): chains that are not packed.
core::Outcome<CinematicPictures> readCinematicBanner(std::span<const std::uint8_t> pack);
core::Outcome<CinematicPictures> readCinematicFlare(std::span<const std::uint8_t> pack);

}  // namespace kamata::assets

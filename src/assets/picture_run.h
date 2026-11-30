#pragma once
// A run of pictures the game keeps in its executable as the packets it sends to the graphics chip (the title's, the loading screen's; docs/behaviour/title-screen.md 3a): image transfers, each of an indexed
// picture followed by its palette, or of a plain colour picture. Read once at load and converted: a picture is the rectangle a transfer carries, in the order the packets send it, so no model of the chip's
// memory is needed. What the pictures mean is the reader's caller's.
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/texture/cpu_texture.h"
#include "core/outcome.h"

namespace kamata::assets {

// One picture of the run. `block` is the base of the buffer the transfer wrote (what a draw's texture word names), (`x`, `y`) the rectangle's corner in that buffer, and `paletteBlock` the base of the
// palette's buffer for an indexed picture (what a draw's texture word names as its palette), 0 for a plain colour one.
struct RunPicture {
  std::uint32_t block = 0;
  std::uint32_t paletteBlock = 0;
  std::uint32_t x = 0, y = 0;
  CpuTexture texture;   // indexed with a palette of 16 or 256 colours, or plain colours with the alpha at one (0x80)
};

struct PictureRun {
  std::vector<RunPicture> pictures;   // in the order of the run
};

// Reads the run at `chain`: the title's own (`readPictureRun`, the release row's address) or any other the game keeps in the same form (the loading screen's: `readLoadingArt`). `subject` names the run in
// the failures. Fails, saying what is wrong: a tag the image does not hold or that is not a transfer of data that follows it, packets the image does not hold, a packet that is not a register write or
// image data, a transfer that is not from the program to the chip, of a storage mode other than 4-bit, 8-bit, 24-bit or 32-bit, or whose data is not its rectangle's, an indexed picture that is not
// followed by a 32-bit palette of its size at the corner of its buffer, a palette with no picture before it, and a run with no picture.
core::Outcome<PictureRun> readPictureRun(const ExecutableImage& image, std::uint32_t chain, const std::string& subject);

// The same reading for a run of packets already in memory (the title's and the loading screen's are read from the executable by `readPictureRun`; the cinematic's cards, banner and flare are chains in the
// character pack, docs/formats/CINEMATIC.md 6): the transfers of `stream` taken as they are sent, with the failures `readPictureRun` lists after the tag.
core::Outcome<PictureRun> readPictureStream(std::span<const std::uint8_t> stream, const std::string& subject);

}  // namespace kamata::assets

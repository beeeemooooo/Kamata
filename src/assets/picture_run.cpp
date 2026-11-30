#include "assets/picture_run.h"

#include <array>
#include <span>
#include <string>
#include <utility>

#include "assets/texture/gif_stream.h"
#include "assets/texture/host_transfer.h"
#include "assets/texture/indexed_readback.h"
#include "assets/texture/transfer_log.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

using Result = core::Outcome<PictureRun>;

// The transfer tag that heads the run (the 16 bytes before the packets): its low 16 bits count the 16-byte words that follow, and its kind (bits 28 to 30) is 1, "the data follows the tag".
constexpr std::uint32_t kTagBytes = 16;
constexpr std::uint32_t kTagDataFollows = 1;

// The storage modes of the run's transfers (the chip's codes). They are read here as the width of a pixel in the data sent, not as places in the chip's memory: the memory's reader
// (`gs::transferRequest`) has no 24-bit mode and refuses the text strips' buffer (indexed, five units wide), and none of it is needed for rectangles that are whole and sent in order.
constexpr std::uint32_t kModeColour32 = 0x00, kModeColour24 = 0x01, kModeIndex8 = 0x13, kModeIndex4 = 0x14;

using Rectangle = gs::LoggedTransfer;

std::uint64_t pixelsOf(const Rectangle& r) { return std::uint64_t{r.rectangle.width} * r.rectangle.height; }
std::uint32_t modeOf(const Rectangle& r) { return r.rectangle.formatCode; }

// The bytes the rectangle's pixels take, or 0 for a mode the run does not use.
std::uint64_t bytesOf(const Rectangle& r) {
  switch (modeOf(r)) {
    case kModeColour32: return pixelsOf(r) * 4;
    case kModeColour24: return pixelsOf(r) * 3;
    case kModeIndex8: return pixelsOf(r);
    case kModeIndex4: return (pixelsOf(r) + 1) / 2;
    default: return 0;
  }
}

bool indexed(const Rectangle& r) { return modeOf(r) == kModeIndex8 || modeOf(r) == kModeIndex4; }

RunPicture pictureOf(const Rectangle& r) {
  RunPicture picture;
  picture.block = r.rectangle.block;
  picture.x = r.rectangle.x;
  picture.y = r.rectangle.y;
  picture.texture.width = r.rectangle.width;
  picture.texture.height = r.rectangle.height;
  return picture;
}

// The indices of an indexed rectangle: a byte a pixel, or a nibble a pixel with the low one first.
std::vector<std::uint8_t> indicesOf(const Rectangle& r) {
  std::vector<std::uint8_t> indices(static_cast<std::size_t>(pixelsOf(r)));
  for (std::size_t i = 0; i < indices.size(); ++i) {
    indices[i] = modeOf(r) == kModeIndex8 ? r.data[i] : static_cast<std::uint8_t>((r.data[i / 2] >> (4 * (i & 1))) & 15);
  }
  return indices;
}

// The palette of `entries` colours a 32-bit rectangle carries: entry e is the word at the place the chip reads it from (`gs::paletteSlot`, rows of 16), which a rectangle of 8 x 2 or 16 x 16 holds.
core::Outcome<std::array<std::uint32_t, 256>> paletteOf(const Rectangle& logged, std::uint32_t entries) {
  using PaletteResult = core::Outcome<std::array<std::uint32_t, 256>>;
  const gs::TransferRectangle& r = logged.rectangle;
  if (r.formatCode != kModeColour32 || r.x != 0 || r.y != 0) return PaletteResult::failure("an indexed picture is not followed by a 32-bit palette at the corner of its buffer");
  if (pixelsOf(logged) != entries) return PaletteResult::failure("a palette of " + std::to_string(pixelsOf(logged)) + " colours for a picture that takes " + std::to_string(entries));
  std::array<std::uint32_t, 256> palette{};
  for (std::uint32_t entry = 0; entry < entries; ++entry) {
    const std::uint32_t slot = gs::paletteSlot(entry);
    const std::uint32_t column = slot & 15, row = slot >> 4;
    if (column >= r.width || row >= r.height) return PaletteResult::failure("a palette of " + std::to_string(r.width) + " x " + std::to_string(r.height) + " does not hold entry " + std::to_string(entry));
    palette[entry] = core::ByteReader(std::span<const std::uint8_t>(logged.data).subspan((std::size_t{row} * r.width + column) * 4, 4)).u32();
  }
  return PaletteResult::success(palette);
}

// A plain colour rectangle as colour words, the alpha at one: 24-bit pixels carry none, and the game's draws of these pictures take the alpha from the vertex.
std::vector<std::uint32_t> coloursOf(const Rectangle& r) {
  const std::size_t step = modeOf(r) == kModeColour24 ? 3 : 4;
  std::vector<std::uint32_t> colours(static_cast<std::size_t>(pixelsOf(r)));
  for (std::size_t i = 0; i < colours.size(); ++i) {
    const std::uint8_t* p = r.data.data() + i * step;
    colours[i] = static_cast<std::uint32_t>(p[0]) | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) | (kGameOpaqueAlpha << 24);
  }
  return colours;
}

}  // namespace

core::Outcome<PictureRun> readPictureRun(const ExecutableImage& image, std::uint32_t chain, const std::string& subject) {
  ImageReader reader(image);
  const std::uint32_t tag = reader.u32(chain);
  if (!reader.status().ok()) return Result::failure(subject + ": " + reader.status().error);
  const std::uint32_t words = tag & 0xFFFF;
  if (((tag >> 28) & 7) != kTagDataFollows || words == 0) return Result::failure(subject + ": the word at their address is not the tag of a run of packets");
  const std::span<const std::uint8_t> stream = image.bytesAt(chain + kTagBytes, words * 16);
  if (stream.empty()) return Result::failure(subject + ": the executable does not hold the " + std::to_string(words) + " words the tag counts");
  return readPictureStream(stream, subject);
}

core::Outcome<PictureRun> readPictureStream(std::span<const std::uint8_t> stream, const std::string& subject) {
  gs::TransferLog log(gs::TransferLog::Data::Kept);
  if (const core::Status walked = gs::walkGifStream(stream, log); !walked.ok()) return Result::failure(subject + ": " + walked.error);
  const std::vector<Rectangle>& rectangles = log.transfers();
  for (std::size_t i = 0; i < rectangles.size(); ++i) {
    // The packets pad a rectangle's data to a whole 16-byte word.
    const std::uint64_t needed = bytesOf(rectangles[i]);
    if (needed == 0) return Result::failure(subject + ": transfer " + std::to_string(i) + " is of storage mode " + std::to_string(modeOf(rectangles[i])));
    if (rectangles[i].data.size() < needed || rectangles[i].data.size() >= needed + 16) {
      return Result::failure(subject + ": transfer " + std::to_string(i) + " carries " + std::to_string(rectangles[i].data.size()) + " bytes for a rectangle of " + std::to_string(needed));
    }
  }

  PictureRun art;
  for (std::size_t i = 0; i < rectangles.size(); ++i) {
    const Rectangle& r = rectangles[i];
    RunPicture picture = pictureOf(r);
    if (indexed(r)) {
      if (i + 1 == rectangles.size()) return Result::failure(subject + ": the last transfer is an indexed picture with no palette after it");
      const auto palette = paletteOf(rectangles[i + 1], modeOf(r) == kModeIndex8 ? 256 : 16);
      if (!palette.ok()) return Result::failure(subject + ": transfer " + std::to_string(i) + ": " + palette.error);
      picture.paletteBlock = rectangles[i + 1].rectangle.block;
      picture.texture.indexed = true;
      picture.texture.indices = indicesOf(r);
      picture.texture.palette = palette.value;
      ++i;   // the palette's transfer
    } else if (modeOf(r) == kModeColour24) {
      picture.texture.colours = coloursOf(r);
    } else {
      return Result::failure(subject + ": transfer " + std::to_string(i) + " is a palette with no picture before it");
    }
    art.pictures.push_back(std::move(picture));
  }
  if (art.pictures.empty()) return Result::failure(subject + ": the run sends none");
  return Result::success(std::move(art));
}

}  // namespace kamata::assets

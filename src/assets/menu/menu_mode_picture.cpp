#include "assets/menu/menu_mode_picture.h"

#include <string>

#include "assets/r5_pack.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/indexed_readback.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

// The pack's first group is its section 3 (sections 0 to 2 are the three small tables); a group's first word is not a pointer, its next 60 are offsets from the section's start [observed @ 0x24C838 state 0xC].
constexpr std::uint32_t kFirstGroupSection = 3;
constexpr std::size_t kPointersAt = 4;
constexpr std::size_t kPixels = std::size_t{kModePictureWidth} * kModePictureHeight;
constexpr std::size_t kPaletteBytes = std::size_t{kModePicturePaletteWords} * 4;

// `0x274428`'s loop: a pair is (value, count) and writes the value count + 1 times, until the output is full (the last run may overrun the output: the game's buffer is larger; the surplus is dropped).
bool expand(std::span<const std::uint8_t> stream, std::size_t& at, std::uint8_t* out, std::size_t size) {
  std::size_t written = 0;
  while (written < size) {
    if (at + 2 > stream.size()) return false;
    const std::uint8_t value = stream[at];
    const std::size_t run = std::size_t{stream[at + 1]} + 1;
    at += 2;
    for (std::size_t i = 0; i < run && written < size; ++i) out[written++] = value;
  }
  return true;
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> readModePicturePack(GameFiles& game) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  const std::uint32_t entry = game.release().menu.fontMeshEntry;
  auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return Result::failure("entry " + std::to_string(entry) + ": " + bytes.error);
  return Result::success(std::move(bytes.value));
}

core::Outcome<ModePicture> decodeModePicture(std::span<const std::uint8_t> pack, std::uint32_t item, std::uint32_t frame) {
  using Result = core::Outcome<ModePicture>;
  if (item >= kModePictureItems || frame >= kModePictureFrames) return Result::failure("the mode picture " + std::to_string(item) + " at frame " + std::to_string(frame) + " is outside the " + std::to_string(kModePictureItems) + " by " + std::to_string(kModePictureFrames) + " the loader holds");
  // The game reads the pointers and the streams from the loaded file, not from the section (a short group's pointers it does not use run on into the next section): the bounds here are the pack's.
  const auto section = r5PackSection(pack, kFirstGroupSection + item);
  if (!section.ok()) return Result::failure(section.error);
  const std::size_t start = static_cast<std::size_t>(section.value.data() - pack.data());
  if (start + kPointersAt + std::size_t{4} * (frame + 1) > pack.size()) return Result::failure("the pointer of item " + std::to_string(item) + " frame " + std::to_string(frame) + " lies outside the pack");
  core::ByteReader reader(pack.subspan(start + kPointersAt + std::size_t{4} * frame));
  const std::uint32_t offset = reader.u32();
  if (!reader.ok() || start + offset >= pack.size()) return Result::failure("the pointer of item " + std::to_string(item) + " frame " + std::to_string(frame) + " lies outside the pack");
  const std::span<const std::uint8_t> stream = pack.subspan(start + offset);
  ModePicture picture;
  picture.indices.resize(kPixels);
  std::size_t at = 0;
  if (!expand(stream, at, picture.indices.data(), kPixels)) return Result::failure("the picture stream of item " + std::to_string(item) + " frame " + std::to_string(frame) + " ends before its pixels do");
  std::array<std::uint8_t, kPaletteBytes> bytes{};
  if (!expand(stream, at, bytes.data(), kPaletteBytes)) return Result::failure("the palette stream of item " + std::to_string(item) + " frame " + std::to_string(frame) + " ends early");
  for (std::size_t i = 0; i < kModePicturePaletteWords; ++i) {
    picture.palette[i] = std::uint32_t{bytes[4 * i]} | std::uint32_t{bytes[4 * i + 1]} << 8 | std::uint32_t{bytes[4 * i + 2]} << 16 | std::uint32_t{bytes[4 * i + 3]} << 24;
  }
  return Result::success(std::move(picture));
}

RgbaSheet modePictureSheet(const ModePicture& picture, bool swapRedGreen) {
  RgbaSheet sheet;
  sheet.width = kModePictureWidth;
  sheet.height = kModePictureHeight;
  std::array<std::uint32_t, kModePicturePaletteWords> colours{};
  for (std::size_t i = 0; i < colours.size(); ++i) {
    std::uint32_t word = picture.palette[gs::paletteSlot(static_cast<std::uint32_t>(i))];   // the palette is sent as a 16 by 16 picture and the chip reads entry i from the slot with bits 3 and 4 exchanged
    if (swapRedGreen) word = (word & 0xFFFF0000u) | ((word & 0xFFu) << 8) | ((word >> 8) & 0xFFu);
    colours[i] = expandGameColour(word);
  }
  sheet.rgba.reserve(picture.indices.size() * 4);
  for (const std::uint8_t index : picture.indices) {
    const std::uint32_t c = colours[index];
    sheet.rgba.insert(sheet.rgba.end(), {static_cast<std::uint8_t>(c & 0xFF), static_cast<std::uint8_t>((c >> 8) & 0xFF), static_cast<std::uint8_t>((c >> 16) & 0xFF), static_cast<std::uint8_t>(c >> 24)});
  }
  return sheet;
}

}  // namespace kamata::assets

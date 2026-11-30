#include "assets/texture/car_paint.h"

#include <optional>
#include <string>

#include "assets/texture/car_texture_file.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/transfer_tag.h"
#include "core/hash.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kRampWords = 8;
constexpr unsigned kRampShift = 3;  // log2(kRampWords): the ramp's weights are in eighths
constexpr std::size_t kRampOrderBytes = 30;  // five alpha steps of six ramps
constexpr std::size_t kRampsPerStep = 6;
constexpr std::size_t kAlphaSteps = kRampOrderBytes / kRampsPerStep;
constexpr std::size_t kPaintedSections = 4;  // the first two have a second palette, in sections 4 and 5
constexpr std::size_t kSectionsWithSecondPalette = 2;
constexpr std::size_t kNumberSections = 3;
constexpr std::size_t kWordBytes = 4;
constexpr std::size_t kQuadwordBytes = 16;
constexpr std::uint32_t kAlphaStep = 0x20;
constexpr std::int32_t kModelsWithVariants = 12;
constexpr std::int32_t kEntriesPerModel = 18, kEntriesPerVariant = 3, kLaterEntriesFirst = 216, kLaterEntriesPerModel = 6;

// The number's packets (docs/formats/CAR_PAINT.md, 2): each is two passes of two digits, 0x80 bytes: a "cnt" tag of six quadwords (words 0 to 3), the setup the file
// holds (quadwords 1 to 5), the GIF tag with its quadword count and last-packet bit (+0x60), then a "ref" tag (+0x70) whose address (+0x74) is the digit's glyph.
constexpr std::size_t kPacketBytes = 0x80;
constexpr std::size_t kPassesPerSection = 2;
constexpr std::size_t kDigits = 2;
constexpr std::uint32_t kDecimal = 10;
constexpr std::uint32_t kPacketQuadwords = 6;
constexpr std::size_t kCountTagAt = 0x00, kImageTagAt = 0x60, kReferenceTagAt = 0x70, kGlyphAddressAt = 0x74, kReferenceTailAt = 0x78, kPacketEndAt = 0x80;
constexpr std::uint32_t kImageLastPacket = 0x8000;                 // the GIF tag's EOP bit
constexpr std::size_t kSkipBlockBytes = 0x40;                    // a "cnt" of two quadwords, its data, and a "ref" to the palette: the blocks the packets follow
constexpr std::uint32_t kSkipBlockHead = transferTagHead(kTagCount, 2);

std::uint32_t read32(std::span<const std::uint8_t> bytes, std::size_t at) {
  return std::uint32_t{bytes[at]} | std::uint32_t{bytes[at + 1]} << 8 | std::uint32_t{bytes[at + 2]} << 16 | std::uint32_t{bytes[at + 3]} << 24;
}
void write32(std::span<std::uint8_t> bytes, std::size_t at, std::uint32_t value) {
  for (std::size_t i = 0; i < kWordBytes; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (8 * i));
}

// The eight words of a ramp from colour `from` to colour `to`: each channel is the two weighted shares added, each share cut to whole units on its own.
void writeRamp(std::span<std::uint8_t> file, std::size_t at, const std::array<std::uint8_t, 3>& from, const std::array<std::uint8_t, 3>& to, std::uint32_t alpha) {
  for (std::uint32_t i = 0; i < kRampWords; ++i) {
    for (std::size_t c = 0; c < 3; ++c) file[at + kWordBytes * i + c] = static_cast<std::uint8_t>(((from[c] * (kRampWords - i)) >> kRampShift) + ((to[c] * i) >> kRampShift));
    file[at + kWordBytes * i + 3] = static_cast<std::uint8_t>(alpha);
  }
}

core::Status paintRamps(std::span<std::uint8_t> file, const CarFileSections& sections, const CarColours& colours, std::span<const std::uint8_t> order) {
  // The pairs of colours the six ramps of a step blend, in the order the original's calls name them.
  static constexpr std::array<std::array<std::uint8_t, 2>, kRampsPerStep> pairs = {{{0, 2}, {2, 1}, {1, 3}, {3, 0}, {0, 1}, {2, 3}}};
  for (std::size_t k = 0; k < kPaintedSections; ++k) {
    std::array<std::optional<std::size_t>, 2> palettes;
    palettes[0] = sections[k] + kCarPaletteInSection;
    if (k < kSectionsWithSecondPalette) palettes[1] = sections[kPaintedSections + k] + kCarPaletteInSection;
    std::uint32_t alpha = kGameOpaqueAlpha;
    for (std::size_t step = 0; step < kAlphaSteps; ++step, alpha -= kAlphaStep) {
      for (const std::optional<std::size_t>& palette : palettes) {
        if (!palette) continue;
        for (std::size_t r = 0; r < kRampsPerStep; ++r) {
          const std::size_t offset = std::size_t{order[step * kRampsPerStep + r]} * kWordBytes;
          if (offset + kWordBytes * kRampWords > kCarPaletteBytes) return core::failed("a ramp of the paint leaves its palette (offset " + std::to_string(offset) + ")");
          writeRamp(file, *palette + offset, colours[pairs[r][0]], colours[pairs[r][1]], alpha);
        }
      }
    }
  }
  return core::done();
}

core::Status paintNumber(std::span<std::uint8_t> file, const CarFileSections& sections, std::uint32_t number, const ExecutableImage& image, const CarPaintRelease& release) {
  ImageReader reader(image);
  for (std::size_t sec = 0; sec < kNumberSections; ++sec) {
    const std::uint32_t glyphBase = reader.u32(release.glyphSourceTable + kWordBytes * static_cast<std::uint32_t>(sec));
    const std::uint32_t glyphQuadwords = reader.u8(release.glyphQuadwordTable + static_cast<std::uint32_t>(sec));
    if (const core::Status read = reader.status(); !read.ok()) return core::failed("the number's glyph tables: " + read.error);
    std::size_t at = sections[sec] + kCarChainInSection;
    while (at + kWordBytes <= file.size() && read32(file, at) == kSkipBlockHead) at += kSkipBlockBytes;
    if (at + kPassesPerSection * kDigits * kPacketBytes > file.size()) return core::failed("section " + std::to_string(sec) + " has no room for the number's packets");
    for (std::size_t pass = 0; pass < kPassesPerSection; ++pass) {
      std::uint32_t rest = number;
      for (std::size_t digit = 0; digit < kDigits; ++digit, at += kPacketBytes, rest /= kDecimal) {
        write32(file, at + kCountTagAt, transferTagHead(kTagCount, kPacketQuadwords));
        for (std::size_t w = kWordBytes; w < kQuadwordBytes; w += kWordBytes) write32(file, at + kCountTagAt + w, 0);
        write32(file, at + kImageTagAt, glyphQuadwords | kImageLastPacket);
        write32(file, at + kReferenceTagAt, transferTagHead(kTagReference, glyphQuadwords));
        write32(file, at + kGlyphAddressAt, glyphQuadwords * (rest % kDecimal) * static_cast<std::uint32_t>(kQuadwordBytes) + glyphBase);
        for (std::size_t w = kReferenceTailAt; w < kPacketEndAt; w += kWordBytes) write32(file, at + w, 0);
      }
    }
  }
  return core::done();
}

}  // namespace

core::Outcome<std::size_t> carColourEntry(std::int32_t model, std::int32_t bodyVariant, std::int32_t colour) {
  using Result = core::Outcome<std::size_t>;
  if (model < 0 || bodyVariant < 0 || colour < 0) {
    return Result::failure("a car colour entry for model " + std::to_string(model) + ", variant " + std::to_string(bodyVariant) + ", colour " + std::to_string(colour));
  }
  const std::int32_t first = model < kModelsWithVariants ? model * kEntriesPerModel + bodyVariant * kEntriesPerVariant
                                                         : (model - kModelsWithVariants) * kLaterEntriesPerModel + kLaterEntriesFirst;
  const std::size_t entry = static_cast<std::size_t>(first) + static_cast<std::size_t>(colour);
  if (entry >= kCourseColourEntries) return Result::failure("the colour entry " + std::to_string(entry) + " is past the " + std::to_string(kCourseColourEntries) + " of the course pack");
  return Result::success(entry);
}

core::Status paintCarTextureFile(std::span<std::uint8_t> file, const CarPaint& paint, const ExecutableImage& image, const CarPaintRelease& release) {
  const auto sections = carTextureSections(file);
  if (!sections.ok()) return core::failed(sections.error);
  const std::span<const std::uint8_t> order = image.bytesAt(release.rampOrderTable, kRampOrderBytes);
  if (order.empty()) return core::failed("the executable does not hold the paint's ramp order at 0x" + core::toHexNumber(release.rampOrderTable));
  if (const core::Status ramps = paintRamps(file, sections.value, paint.colours, order); !ramps.ok()) return ramps;
  if (paint.number) return paintNumber(file, sections.value, *paint.number, image, release);
  return core::done();
}

}  // namespace kamata::assets

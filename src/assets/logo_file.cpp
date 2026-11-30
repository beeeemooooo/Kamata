#include "assets/logo_file.h"

#include <array>
#include <string>

#include "assets/geometry/file_view.h"
#include "assets/geometry/part_set.h"
#include "assets/r5_pack.h"
#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/gif_stream.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/host_transfer.h"
#include "assets/texture/transfer_log.h"
#include "assets/texture/indexed_readback.h"
#include "core/byte_io.h"

namespace kamata::assets {
namespace {

using Result = core::Outcome<LogoFile>;

constexpr std::uint32_t kPackSections = 2;
constexpr std::size_t kPointRecordBytes = 12;  // the colour's four bytes, then x and y
constexpr std::uint32_t kModelSections = 5;    // the model section's own count: the part set, then four texture chains
constexpr std::size_t kModelHeaderBytes = 4 * (1 + kModelSections + 1);  // the count, the five offsets, the section's size
constexpr std::size_t kChains = 4;
constexpr std::int32_t kScreenOffsetX = 0x6C00;  // the chip's coordinates of the picture's top left corner
constexpr std::int32_t kScreenOffsetY = 0x7900;
constexpr std::int32_t kChipCoordinateLimit = 0x10000;  // a dot's coordinates lie in 0 to this, exclusive: the chip's 12.4 fixed point of a 4096-pixel space

Result failure(const std::string& what) { return Result::failure("logo file: " + what); }

// The group of a dot by its x in the chip's coordinates (the loader's thresholds, `0x2B78D0`).
std::uint8_t groupOf(std::int32_t chipX) {
  if (chipX < 0x7B90) return 0;
  if (chipX < 0x7E40) return 1;
  if (chipX <= 0x81DF) return 2;
  if (chipX <= 0x845F) return 3;
  if (chipX <= 0x871F) return 4;
  return 5;
}

core::Status readPoints(std::span<const std::uint8_t> section, std::vector<LogoPoint>& points) {
  core::ByteReader reader(section);
  const std::uint32_t count = reader.u32();
  if (!reader.ok() || count == 0 || (section.size() - 4) / kPointRecordBytes < count) return core::failed("the point table's count " + std::to_string(count) + " does not fit its section");
  // The count includes the record of zeros that ends the table (the loader stops at the first record whose colour is black).
  points.reserve(count - 1);
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint8_t red = reader.u8(), green = reader.u8(), blue = reader.u8(), alpha = reader.u8();
    const std::int32_t x = static_cast<std::int32_t>(reader.u32()), y = static_cast<std::int32_t>(reader.u32());
    if (red == 0 && green == 0 && blue == 0) {
      if (i + 1 != count) return core::failed("the end record is record " + std::to_string(i) + " of " + std::to_string(count));
      if (x != 0 || y != 0 || alpha != 0) return core::failed("the end record is not all zeros");
      return core::done();
    }
    if (green != 0 || blue != 0 || alpha != 0) return core::failed("point " + std::to_string(i) + " has a colour that is not red");
    if (x < 0 || y < 0 || x >= kChipCoordinateLimit || y >= kChipCoordinateLimit) return core::failed("point " + std::to_string(i) + " lies outside the chip's coordinates");
    points.push_back({red, x - kScreenOffsetX, y - kScreenOffsetY, groupOf(x)});
  }
  return core::failed("the point table has no end record");
}

// Where a picture's texels and palette went in the chip's memory: how the game's draws name it (the model's draws name the first picture's).
struct Source {
  std::uint32_t texelBlock = 0;
  std::uint32_t paletteBlock = 0;
};

// One pair of transfers made into an image: the texels read back from the memory the chain was played into, and the palette the second transfer sent.
core::Outcome<LogoImage> imageOfPair(const gs::ImageMemory& memory, const gs::TransferRequest& texels, const gs::TransferRequest& palette, std::uint32_t chain) {
  using ImageResult = core::Outcome<LogoImage>;
  if (texels.buffer.format != gs::PixelFormat::T4 && texels.buffer.format != gs::PixelFormat::T8) return ImageResult::failure("a transfer of texels that are not 4 or 8 bits");
  const std::uint32_t entries = gs::isEightBit(texels.buffer.format) ? 256 : 16;
  if (palette.buffer.format != gs::PixelFormat::Ct32 || palette.x != 0 || palette.y != 0) return ImageResult::failure("a transfer of texels is not followed by a 32-bit palette at its start");
  if (palette.width * palette.height != entries) return ImageResult::failure("a palette of " + std::to_string(palette.width * palette.height) + " words for texels that take " + std::to_string(entries));
  LogoImage image;
  image.chain = chain;
  image.x = texels.x;
  image.y = texels.y;
  image.texture.width = texels.width;
  image.texture.height = texels.height;
  image.texture.indexed = true;
  image.texture.indices = gs::readIndices(memory, texels.buffer, texels.x, texels.y, texels.width, texels.height);
  image.texture.palette = gs::readPalette(memory, palette.buffer.basePointer, 0, entries);
  return ImageResult::success(std::move(image));
}

// Plays one chain and reads its pictures: each transfer of texels must be followed by the transfer of its palette, and gives one image.
core::Status readChain(std::uint32_t chain, std::span<const std::uint8_t> bytes, std::vector<LogoImage>& images, std::vector<Source>& sources) {
  const auto stream = extractChainGifStream(bytes, DirectCodes::Either);
  if (!stream.ok()) return core::failed(stream.error);
  gs::ImageMemory memory;
  gs::ChainInterpreter interpreter(memory);
  if (const core::Status status = interpreter.play(stream.value); !status.ok()) return status;
  // What each transfer names (the chain was played above; this only reads the registers).
  gs::TransferLog log(gs::TransferLog::Data::Dropped);
  if (const core::Status status = gs::walkGifStream(stream.value, log); !status.ok()) return status;
  std::vector<gs::TransferRequest> transfers;
  for (const gs::LoggedTransfer& logged : log.transfers()) {
    const auto request = gs::transferRequest(logged.rectangle);
    if (!request.ok()) return core::failed(request.error);
    transfers.push_back(request.value);
  }
  if (transfers.empty() || transfers.size() % 2 != 0) return core::failed("the chain makes " + std::to_string(transfers.size()) + " transfers, not pairs of them");
  for (std::size_t i = 0; i < transfers.size(); i += 2) {
    auto image = imageOfPair(memory, transfers[i], transfers[i + 1], chain);
    if (!image.ok()) return core::failed("transfers " + std::to_string(i) + " and " + std::to_string(i + 1) + ": " + image.error);
    images.push_back(std::move(image.value));
    sources.push_back({transfers[i].buffer.basePointer, transfers[i + 1].buffer.basePointer});
  }
  return core::done();
}

core::Status readModel(std::span<const std::uint8_t> section, LogoFile& file) {
  core::ByteReader header(section);
  const std::uint32_t count = header.u32();
  std::array<std::uint32_t, kModelSections> offsets{};
  for (std::uint32_t& offset : offsets) offset = header.u32();
  const std::uint32_t size = header.u32();
  if (!header.ok() || count != kModelSections) return core::failed("the model section does not start with a count of " + std::to_string(kModelSections) + " and their offsets");
  if (size != section.size()) return core::failed("the model section's size says " + std::to_string(size) + " bytes and the pack gives it " + std::to_string(section.size()));
  std::uint32_t previous = static_cast<std::uint32_t>(kModelHeaderBytes);
  for (std::size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] < previous || offsets[i] > section.size()) return core::failed("offset " + std::to_string(i) + " of the model section (" + std::to_string(offsets[i]) + ") falls or runs past it");
    previous = offsets[i];
  }
  // The part set and its parts lie between the header and the first chain: the lifter sees that much of the section and no more.
  auto parts = geometry::liftPartSet(geometry::FileView::stored(section.first(offsets[1])), offsets[0]);
  if (!parts.ok()) return core::failed("the model's part set: " + parts.error);
  file.parts = std::move(parts.value);

  std::vector<Source> sources;
  for (std::size_t c = 0; c < kChains; ++c) {
    const std::uint32_t from = offsets[1 + c], to = c + 1 < kChains ? offsets[2 + c] : size;
    if (const core::Status status = readChain(static_cast<std::uint32_t>(c), section.subspan(from, to - from), file.images, sources); !status.ok()) return core::failed("the model's chain " + std::to_string(c) + ": " + status.error);
  }
  // Every draw of the model samples the picture of the first chain (the strips' own texture): the keys of its draws name its texels and its palette.
  for (const geometry::CarPart& part : file.parts) {
    for (const geometry::CarRange& range : part.mesh.ranges) {
      const geometry::Material& material = range.draw.material;
      if (!material.primitive.textured) continue;
      if (material.texture.base != sources.front().texelBlock || material.texture.paletteBase != sources.front().paletteBlock) {
        return core::failed("a draw names the texture at block " + std::to_string(material.texture.base) + " with its palette at " + std::to_string(material.texture.paletteBase) + ", which the first chain does not send");
      }
    }
  }
  return core::done();
}

}  // namespace

core::Outcome<LogoFile> parseLogoFile(std::span<const std::uint8_t> entry) {
  core::ByteReader pack(entry);
  if (pack.u32() != kPackSections) return failure("the entry is not a pack of two sections");
  std::array<std::span<const std::uint8_t>, kPackSections> sections;
  for (std::uint32_t s = 0; s < kPackSections; ++s) {
    const auto section = r5PackSection(entry, s);
    if (!section.ok()) return failure(section.error);
    sections[s] = section.value;
  }
  LogoFile file;
  if (const core::Status status = readPoints(sections[0], file.points); !status.ok()) return failure("section 0: " + status.error);
  if (const core::Status status = readModel(sections[1], file); !status.ok()) return failure("section 1: " + status.error);
  return Result::success(std::move(file));
}

core::Outcome<LogoFile> loadLogoFile(GameFiles& game) {
  const std::uint32_t entry = game.release().logo.entry;
  const auto bytes = game.archive().readUnpacked(entry);
  if (!bytes.ok()) return failure("entry " + std::to_string(entry) + ": " + bytes.error);
  return parseLogoFile(bytes.value);
}

}  // namespace kamata::assets

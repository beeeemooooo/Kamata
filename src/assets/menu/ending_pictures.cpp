#include "assets/menu/ending_pictures.h"

#include <algorithm>
#include <string>

#include "assets/r5_pack.h"

namespace kamata::assets {

namespace {

constexpr std::uint32_t kMaxRecords = 256;   // the USA table has 105 (the last the end record)
constexpr std::uint32_t kRecordFieldBytes = 8;
constexpr std::uint32_t kEndField = 1, kSectionField = 4, kWidthField = 6, kHeightField = 7;

}  // namespace

core::Outcome<EndingPictureTable> readEndingPictureTable(const ExecutableImage& image, std::uint32_t pictureTable) {
  using Result = core::Outcome<EndingPictureTable>;
  ImageReader read(image);
  EndingPictureTable out;
  for (std::uint32_t i = 0; i < kMaxRecords; ++i) {
    const std::uint32_t record = read.u32(pictureTable + 4 * i);
    const std::int32_t end = read.s32(record + kEndField * kRecordFieldBytes);
    const std::uint32_t section = read.u16(record + kSectionField * kRecordFieldBytes);   // the game stores the field's low half (`0x237ED8`: a halfword at +0x1C of the slot)
    const std::uint32_t width = read.u16(record + kWidthField * kRecordFieldBytes), height = read.u16(record + kHeightField * kRecordFieldBytes);
    if (const core::Status ok = read.status(); !ok.ok()) return Result::failure("the ending's picture table: " + ok.error);
    if (end < 0) {
      std::sort(out.sections.begin(), out.sections.end());
      out.sections.erase(std::unique(out.sections.begin(), out.sections.end()), out.sections.end());
      return Result::success(std::move(out));
    }
    out.sections.push_back(section);
    out.maxWidth = std::max(out.maxWidth, width);
    out.maxHeight = std::max(out.maxHeight, height);
  }
  return Result::failure("the ending's picture table has no end record in its first " + std::to_string(kMaxRecords) + " records");
}

core::Outcome<PackedPicture> readEndingPicture(std::span<const std::uint8_t> pack, std::uint32_t section) {
  using Result = core::Outcome<PackedPicture>;
  const std::string subject = "the ending's picture " + std::to_string(section);
  auto bytes = r5PackSection(pack, section);
  if (!bytes.ok()) return Result::failure(subject + ": " + bytes.error);
  return readPackedPicture(bytes.value, subject);
}

}  // namespace kamata::assets

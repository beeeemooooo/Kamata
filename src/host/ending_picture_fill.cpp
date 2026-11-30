#include "host/ending_picture_fill.h"

#include <algorithm>
#include <cstdio>

#include "assets/menu/ending_pictures.h"
#include "view/ending_helpers.h"

namespace kamata::host {

assets::RgbaSheet EndingPictureFill::blank() const {
  assets::RgbaSheet sheet;
  sheet.width = width_;
  sheet.height = height_;
  sheet.rgba.assign(std::size_t{width_} * height_ * 4, 0);
  return sheet;
}

core::Outcome<assets::RgbaSheet> EndingPictureFill::slotPicture(std::uint32_t section) const {
  using Result = core::Outcome<assets::RgbaSheet>;
  const auto picture = assets::readEndingPicture(pack_, section);
  if (!picture.ok()) return Result::failure(picture.error);
  assets::RgbaSheet out = blank();
  const assets::RgbaSheet& from = picture.value.sheet;   // the draw reads the picture's corner: a larger sheet is cut, a smaller one is padded
  const std::uint32_t w = std::min(width_, from.width), h = std::min(height_, from.height);
  for (std::uint32_t row = 0; row < h; ++row)
    std::copy_n(from.rgba.begin() + std::size_t{row} * from.width * 4, std::size_t{w} * 4, out.rgba.begin() + std::size_t{row} * width_ * 4);
  return Result::success(std::move(out));
}

std::vector<EndingSlots::Write> EndingSlots::sync(const view::MenuCallFrame& frame) {
  namespace helpers = view::ending_helpers;
  std::vector<Write> out;
  for (const view::MenuCall& c : frame.calls) {
    if (c.primitive != view::MenuPrimitive::DirectPacket || c.ints[0] != helpers::kEndingPictureHelper) continue;
    const std::uint32_t section = c.extra[helpers::kSectionExtra], slot = c.extra[helpers::kSlotExtra];
    if (helpers::pictureFix(c.ints[1]) == 0 || slot >= kSlots || shown_[slot] == section) continue;   // no alpha: nothing is drawn; the same section: the sheet holds it
    shown_[slot] = section;
    ++writes_;
    auto picture = fill_.slotPicture(section);
    if (!picture.ok()) {
      ++failures_;
      std::fprintf(stderr, "ending: %s\n",picture.error.c_str());
    }
    out.push_back({fill_.firstSheet() + static_cast<std::int32_t>(slot), picture.ok() ? std::move(picture.value) : fill_.blank()});
  }
  return out;
}

}  // namespace kamata::host

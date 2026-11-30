#pragma once
// The staff roll's pictures, filled in late (K8, docs/status/k8/ending.md 5): the roll shows 74 pictures (entry 900's sections), one to three at a time, and the game keeps three slots of its own that each record's
// picture is expanded and sent into (`0x237ED8`: `0x238890`, `0x21FD98`). Decoding all 74 when the menus start cost 0.2 s of every start and some 40 MB; the host keeps three sheets, one per slot, of the size of the
// table's largest picture, and writes a slot's sheet with the picture the frame draws from it when that changes, as the mode band does (`MenuModeBand`). `EndingPictureFill` is the decoder (const: the unpacked pack and the slots' size, shared by every recorder); `EndingSlots` is what one recorder's slot sheets hold and what a frame needs written. Neither holds a GPU
// object; `live/ending_picture_writer.h` owns an `EndingSlots` and writes what `sync` returns over the art's sheets.
//
// A frame names a picture by the helper call `0x238578`: the picture's section in `extra[0]` and the slot it is in in `extra[1]` (`ending_credits`). A call with no alpha (`view::ending_helpers::pictureFix`) draws nothing and needs no picture.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/sprite_sheet.h"
#include "core/outcome.h"
#include "render/menu/menu_ending_layer.h"
#include "view/menu_calls.h"

namespace kamata::host {

class EndingPictureFill {
 public:
  static constexpr std::size_t kSlots = render::menu::kEndingPictureSlots;

  // `pack` is entry 900 unpacked; each slot's sheet is `width` by `height`; the slots' sheets are the art's sheets `firstSheet` to `firstSheet + 2`.
  EndingPictureFill(std::vector<std::uint8_t> pack, std::uint32_t width, std::uint32_t height, std::int32_t firstSheet) : pack_(std::move(pack)), width_(width), height_(height), firstSheet_(firstSheet) {}

  std::uint32_t width() const { return width_; }
  std::uint32_t height() const { return height_; }
  std::int32_t firstSheet() const { return firstSheet_; }
  // A slot's sheet before any picture is written: fully transparent.
  assets::RgbaSheet blank() const;
  // The picture of `section` on a slot's sheet (cut where larger, transparent where smaller); fails, saying why, for a section the pack cannot give.
  core::Outcome<assets::RgbaSheet> slotPicture(std::uint32_t section) const;

 private:
  std::vector<std::uint8_t> pack_;
  std::uint32_t width_ = 0, height_ = 0;
  std::int32_t firstSheet_ = 0;
};

// What one recorder's slot sheets hold (they start blank, so a second recorder needs its own).
class EndingSlots {
 public:
  static constexpr std::size_t kSlots = EndingPictureFill::kSlots;

  // One slot's sheet to write: `sheet` is its index among the menus' sheets.
  struct Write {
    std::int32_t sheet = 0;
    assets::RgbaSheet picture;
  };

  explicit EndingSlots(const EndingPictureFill& fill) : fill_(fill) {}

  // The slots `frame` draws a picture from whose section differs from the one the slot shows, decoded (a section the pack cannot give is counted and written transparent: the slot then draws nothing).
  std::vector<Write> sync(const view::MenuCallFrame& frame);

  // The section a slot shows (none before the first write).
  const std::array<std::optional<std::uint32_t>, kSlots>& shown() const { return shown_; }
  std::uint64_t writes() const { return writes_; }
  std::uint64_t failures() const { return failures_; }

 private:
  const EndingPictureFill& fill_;
  std::array<std::optional<std::uint32_t>, kSlots> shown_;
  std::uint64_t writes_ = 0, failures_ = 0;
};

}  // namespace kamata::host

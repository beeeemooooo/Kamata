#pragma once
// The mode band's pictures (K8 H2, docs/status/k8/requests/r2-host-mode-picture.md): the carousel and the race mode list show one of 14 items at one of 60 frames of an animation in a 640 by 160 band, which the game
// decodes at run time (`0x274428(item, frame)`, then `0x274528` for the red and green exchange). Each picture is 410 KB of RGBA and there are 840 (more than 340 MB), so the host keeps none of them: the band is one
// sheet of the menus' pictures that is written again with the picture the frame names when that changes. This class is the data side: the unpacked pack, the request a frame makes and the decode. It holds no GPU
// object; `live/mode_band_pictures.h` writes the decoded sheet over the band's sheet.
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/game_files.h"
#include "assets/sprite_sheet.h"
#include "core/outcome.h"
#include "view/menu_calls.h"

namespace kamata::host {

// A picture of the band: the item and animation frame the game's scene request 0x20 names, and whether request 0x21 (the exit row's red and green exchange) follows it.
struct ModeBandRequest {
  std::uint32_t item = 0, frame = 0;
  bool swapped = false;
  friend bool operator==(const ModeBandRequest&, const ModeBandRequest&) = default;
};

class MenuModeBand {
 public:
  MenuModeBand() = default;   // an empty pack (it answers no picture): what `core::Outcome` holds before `read` fills it
  // Reads the pictures' pack from the disc. `sheet` is the band's index among the menus' pictures (`assets::MenuArt::sheets`).
  static core::Outcome<MenuModeBand> read(assets::GameFiles& game, std::uint32_t sheet);

  std::uint32_t sheet() const { return sheet_; }
  // The band's sheet before any picture is written: 640 by 160, fully transparent.
  static assets::RgbaSheet blank();
  // The request `frame` makes, by the rule the layer builder draws it with (the first 0x20 request; any 0x21 sets `swapped`); none when the frame has no picture request.
  static std::optional<ModeBandRequest> requestOf(const view::MenuCallFrame& frame);
  // The picture of `request`. Fails, saying what is wrong, for an item or frame the pack does not hold.
  core::Outcome<assets::RgbaSheet> picture(const ModeBandRequest& request) const;

 private:
  MenuModeBand(std::vector<std::uint8_t> pack, std::uint32_t sheet) : pack_(std::move(pack)), sheet_(sheet) {}
  std::vector<std::uint8_t> pack_;
  std::uint32_t sheet_ = 0;
};

}  // namespace kamata::host

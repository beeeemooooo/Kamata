#pragma once
// The primitives a card's code draws with (`0x2431B8`, `0x243250`, `0x244140`, `0x2443C0`, `0x2445E8`, `0x243EA0`, `0x243540`; docs/behaviour/cinematic.md 4.6): a gradient, a fade, the bars, the pictures that come on, one
// picture and the perspective grid. Each builds the `view::CinematicCardPrimitive` the game's packet holds, in the game's order, from the arguments the card's own function passes. The game packs the vertices' words in the
// packet (the places as 12.4 words in the window of the chip, the texels in 1/16); `CardDraw` reproduces that arithmetic, including the wraps, and reads each word back as the place or texel it names. The card's own
// animation (which of these, with which numbers) is `cinematic_cards.cpp`.
#include <cstdint>
#include <vector>

#include "core/vec4.h"
#include "ui/cinematic/cinematic_cards.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

// What the card's function leaves in the work area before the grid: the turn and the shift of the view (the vectors at +0x100 and +0x110).
struct GridSetup {
  core::Vec4 rotation{0.0f, 0.0f, 0.0f, 1.0f};
  core::Vec4 translation{0.0f, 0.0f, 0.0f, 1.0f};
};

class CardDraw {
 public:
  // `field` is the chip's offset of the picture the bars draw, 0 or 8 (a half line in the 12.4 words).
  CardDraw(const CinematicCardWords& words, std::uint32_t field);

  const CinematicCardWords& words() const { return words_; }

  // `0x2431B8`: a Gouraud quad over the picture's window (the top two corners `top`, the bottom two `bottom`), no blending.
  void gradient(std::uint32_t top, std::uint32_t bottom);
  // `0x243250`: the whole screen darkened by `colour` (subtractive; the game restores the additive state after it).
  void fade(std::uint32_t colour);
  // `0x244140`: `n` copies of the previous picture over the screen, normal blending, the offset of the buffer in the vertical words.
  void bars(std::int32_t n, std::uint32_t colour);
  // `0x2443C0`: the pictures of a table that have come on: the entry draws once `even` is past its threshold, with the sizes of `0x244288` and the places scaled about the centre by `yScale`.
  void pictures(float even, float yScale, const std::vector<CinematicCardPicture>& table, std::uint32_t colour);
  // `0x2445E8` and `0x243EA0` (the first with one scale, the second with two): one picture about its centre in the window, shifted by `shiftX` words and `shiftY` (half lines).
  void picture(float scaleX, float scaleY, const CinematicCardPicture& p, std::uint32_t colour, std::int32_t shiftX, std::int32_t shiftY);
  void picture(float scale, const CinematicCardPicture& p, std::uint32_t colour, std::int32_t shiftX = 0) { picture(scale, scale, p, colour, shiftX, 0); }
  // The blend of the pictures that follow: the game sets ALPHA_2 and leaves it (`0x243038` starts it at additive).
  void setBlend(view::CinematicCardBlend blend) { blend_ = blend; }
  // `0x243540`: the grid. The cells are 15 columns of 22 rows; each row's two points are put on a ripple by `0x243100`, carried through the view and the projection and cut to the chip's words. `block` names the picture the
  // cells show and the corner and size (`u`, `v`, `du`, `dv`) of the part of it.
  void grid(const GridSetup& setup, const CinematicCardPicture& block, float scale, float offset, std::int32_t counter, std::uint32_t colour);

  std::vector<view::CinematicCardPrimitive> take() { return std::move(out_); }

 private:
  void sprite(const CinematicCardPicture& e, std::uint64_t first, std::uint64_t second, std::uint32_t colour);
  core::Vec4 scaleOfPicture(float since, float yScale) const;
  core::Mat4 clipMatrix(const GridSetup& setup) const;
  core::Vec4 ripple(core::Vec4 p, float scale, std::int32_t counter) const;

  const CinematicCardWords& words_;
  std::int32_t field_ = 0;
  view::CinematicCardBlend blend_ = view::CinematicCardBlend::Additive;
  std::vector<view::CinematicCardPrimitive> out_;
};

}  // namespace kamata::ui

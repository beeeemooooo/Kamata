#pragma once
// Kit additions of piece U1b (K8 wave 2). The kit has no owner awake, so what the mode screens need and `MenuKit` does not hold lives here as free functions over `MenuKit&`; the kit's owner folds them in later
// (docs/status/k8/requests/u1b-kit-additions.md). Each appends the original's call to the frame with the original's call site and does what the primitive does to the state.
#include <array>
#include <cstdint>
#include <cstring>
#include <initializer_list>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::u1b {

// (`gradientLine`, `arrow` and `hintSet` come from U1a's `kit/ext/draw_primitives.h`.)

// A format argument of `bufferText`: a text word (`exeText(...)`) or an integer.
struct FormatArg {
  bool isText = false;
  std::uint32_t value = 0;
  bool isReal = false;   // K8 U2b: a float (the record's tag 'f': the bits of the float; the game passes it to `sprintf` as a double)
  static FormatArg text(std::uint32_t word) { return {true, word, false}; }
  static FormatArg number(std::int32_t v) { return {false, static_cast<std::uint32_t>(v), false}; }
  static FormatArg real(float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    return {false, bits, true};
  }
};

// The text the game builds with `sprintf` into its shared buffer `0x1E2F550` (`0x2D6430(0x1E2F550, format, args...)`) and then passes to the text calls. The kit holds no strings (they are the user's executable's),
// so the formatted text is a record in the frame's text pool that the builder resolves: byte 0x01, the executable address of the format (u32), the argument count (u8), then per argument a tag byte ('s' text word,
// 'd' integer) and a u32. Returns the `view::text_ref::runtime` word naming the record. REQUEST: contract K2 has no definition of this record yet (docs/status/k8/requests/u1b-formatted-text.md).
std::uint32_t bufferText(view::MenuCallFrame& frame, std::uint32_t formatAddress, std::initializer_list<FormatArg> args = {});

// The menu backdrop `0x24C618` shared by the mode screens: two bands, two lines, the scan lines, the colour wash and the 8 by 10 tiles that scroll with the frame counter.
void menuBackdrop(MenuKit& kit);

// Scene requests of the mode screens (K6 placeholder kinds; the request's `words` say what to show).
inline constexpr std::uint16_t kScenePicture = view::kindOf(view::MenuSceneKind::Picture);                  // 0x274428(set, frame): the RLE picture of the screen decoded into the texture buffer
inline constexpr std::uint16_t kScenePictureSwizzle = view::kindOf(view::MenuSceneKind::PictureSwizzle);   // 0x274528: the picture's palette reordered
void pictureRequest(MenuKit& kit, std::uint16_t kind, Site site, std::uint32_t set, std::uint32_t frameNumber);

}  // namespace kamata::ui::menu::kit::ext::u1b

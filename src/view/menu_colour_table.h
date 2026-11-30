#pragma once
// The menus' colour table as the kit and the layer builder share it (K8 playtest 3.1): its size, the words past its end that the game reaches, the alpha fade `0x257F00`, and how a fade carries a word
// past the table to the builder.
//
// The game indexes the table (`[gp - 0x5AB4]`, 256 words) with no bound, and the car select's gearbox letters (`0x266F40` mode 3) fade, draw with and restore the words 0x130 and 0x13B: heap memory after the
// table, which the previous tick's restore (`0x257FE0(0, id + 0x40)`) filled with the word of entry `id` (MENU_LETTERS.md 6, item 1). The kit keeps those words across ticks; a fade of one carries the word it
// leaves in the call's `extra`, which the builder takes, because its own copy of the table starts each frame from the disc's 256 words and cannot know them. The carry has its own flag rather than being implied
// by the id: a frame read from the oracle's trace holds the call without the word, and the builder must tell the two apart.
#include <cstddef>
#include <cstdint>

#include "view/menu_calls.h"

namespace kamata::view::menu_colour {

inline constexpr std::size_t kEntries = 256;     // the table's own words
inline constexpr std::size_t kPastTable = 0x40;  // the words after it that the game reaches (ids 0x100 to 0x13F)

constexpr bool isPastTable(std::uint32_t id) { return id >= kEntries && id < kEntries + kPastTable; }

// `0x257F00(id, step)` on a word: its alpha (byte 3) lowered by `step`, clamped to 0..255; a zero step leaves it.
constexpr std::uint32_t fadeWord(std::uint32_t word, int step) {
  if (step == 0) return word;
  const int alpha = static_cast<int>(word >> 24);
  int next = alpha - step;
  if (alpha < step) next = 0;
  else if (next > 0xFF) next = 0xFF;
  return (word & 0x00FFFFFFu) | (static_cast<std::uint32_t>(next) << 24);
}

namespace detail {
inline constexpr std::size_t kFadeWord = 0, kFadeCarried = 1;   // the slots of a ColourFade's `extra`
}  // namespace detail

// The kit: the fade `call` of a word past the table carries the word the fade left.
inline void carryWord(MenuCall& call, std::uint32_t word) {
  call.extra[detail::kFadeWord] = word;
  call.extra[detail::kFadeCarried] = 1;
}

// The builder: whether the fade carries a word, and the word.
constexpr bool carriesWord(const MenuCall& call) { return call.extra[detail::kFadeCarried] == 1; }
constexpr std::uint32_t carriedWord(const MenuCall& call) { return call.extra[detail::kFadeWord]; }

}  // namespace kamata::view::menu_colour

#pragma once
// K8, the ending (docs/behaviour/menus/ending_setup.md, ending_credits.md, docs/status/k8/ending.md): the game's words the two handlers of the ending share. The set-up `0x237D78` (the attract list's handler
// 0x60003) clears them and the staff roll `0x237ED8` (0x60004) runs on them: the three picture slots at `0x1E2CFF0`, the zoom and the fade records after them, and six globals (gp - 0x6A7C to gp - 0x6A68). They live in
// the staff roll's pool (registry row `kPoolScreen`), in the game's order, so that the walks seed and compare them word for word by address (`kPoolAddresses`); the set-up finds that row by name.
#include <array>
#include <cstddef>
#include <cstdint>


#include "ui/menu/kit/menu_state.h"
#include "view/ending_helpers.h"

namespace kamata::ui::menu::kit::ext::ending {

inline constexpr std::size_t kSlots = view::ending_helpers::kPictureSlots;
inline constexpr std::size_t kSlotWords = 10;   // 0x28 bytes a slot

// A picture slot's words (`0x1E2CFF0 + 0x28 * slot`). The halfword pairs hold a count and the count it started from.
namespace slot_word {
inline constexpr std::size_t kLive = 0;        // +0x00: 1 while the slot shows its picture
inline constexpr std::size_t kTexLow = 2;      // +0x08: the picture's texture word (the chip's TEX0), low and high
inline constexpr std::size_t kTexHigh = 3;
inline constexpr std::size_t kFadeIn = 4;      // +0x10: the fade in (count, start)
inline constexpr std::size_t kHold = 5;        // +0x14: the hold (count, start)
inline constexpr std::size_t kFadeOut = 6;     // +0x18: the fade out (count, start)
inline constexpr std::size_t kPicture = 7;     // +0x1C: the picture's section of the ending's pack (low half)
inline constexpr std::size_t kRatio = 8;       // +0x20: this tick's share of the picture (a float)
inline constexpr std::size_t kSize = 9;        // +0x24: width (low half) and height (high half)
}  // namespace slot_word

struct Pool {
  std::array<std::uint32_t, kSlots * kSlotWords> slots;   // 0x1E2CFF0 to 0x1E2D067
  std::uint32_t zoomLive;     // 0x1E2D068
  std::uint32_t zoom;         // 0x1E2D06C: the pictures' scale (a float; 1 while no zoom record runs)
  std::uint32_t zoomCount;    // 0x1E2D070: count (low half) and start (high half)
  std::uint32_t zoomFromTo;   // 0x1E2D074: the scale from and to, in hundredths (low and high half)
  std::uint32_t fadeLive;     // 0x1E2D078
  std::uint32_t fade;         // 0x1E2D07C: the screen's fade (a float; 0 while no fade record runs: the pictures are then not seen)
  std::uint32_t fadeIn;       // 0x1E2D080: count and start
  std::uint32_t fadeHold;     // 0x1E2D084: count and start
  std::uint32_t fadeOut;      // 0x1E2D088: count and start
  std::uint32_t state;        // 0x333BF4 (gp - 0x6A7C): the set-up's state
  std::uint32_t tick;         // 0x333BF8: the staff roll's tick
  std::uint32_t schedule;     // 0x333BFC: the next picture record (table 0x2FC8A8)
  std::uint32_t fadeRecord;   // 0x333C00: the next fade record (table 0x2FCA50)
  std::uint32_t zoomRecord;   // 0x333C04: the next zoom record (table 0x2FCA70)
  std::uint32_t ring;         // 0x333C08: the slot the next picture goes into
};
static_assert(sizeof(Pool) / 4 <= kScreenPoolWords);
inline constexpr std::size_t kTickWord = offsetof(Pool, tick) / 4;   // the staff roll's tick, by its index in the pool

// The game's address of each word of `Pool`, in order (the walks' mirror).
inline constexpr std::size_t kBlockWords = offsetof(Pool, state) / 4;              // 0x1E2CFF0 on: the slots, the zoom and the fade
inline constexpr std::size_t kGlobalWords = sizeof(Pool) / 4 - kBlockWords;          // gp - 0x6A7C on: the six counters
static_assert(kBlockWords == 39 && kGlobalWords == 6);
inline constexpr std::array<std::uint32_t, sizeof(Pool) / 4> kPoolAddresses = [] {
  std::array<std::uint32_t, sizeof(Pool) / 4> out{};
  for (std::size_t i = 0; i < kBlockWords; ++i) out[i] = 0x1E2CFF0 + 4 * static_cast<std::uint32_t>(i);
  for (std::size_t g = 0; g < kGlobalWords; ++g) out[kBlockWords + g] = 0x333BF4 + 4 * static_cast<std::uint32_t>(g);
  return out;
}();

// The registry row whose pool holds the words is the staff roll's (`ending_credits`); the set-up finds it by name itself (the kit does not know the registry).
inline constexpr const char* kPoolScreen = "ending_credits";

}  // namespace kamata::ui::menu::kit::ext::ending

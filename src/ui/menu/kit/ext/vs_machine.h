#pragma once
// D2009, the VS menu behind screen 0x0D (docs/behaviour/menus/vs_entry.md, vs_state_00..13.md): what the dispatcher `0x2B2088` and its 14 states share. The game keeps the machine in the block 0x1E49820 to
// 0x1E49B6F (the state bytes 0x1E49828 on, the rule bytes 0x1E49848 on, the players' areas at 0x1E49850 + 0x110 * player) and in single words (`vs_frame_words.h`, `vs_player_words.h`).
// All of it lives in the VS entry's pool (registry row `kPoolScreen`), in that order, so that the walks seed and compare it word for word by address (`kPoolAddresses`); every VS state finds the row by name.
//
// The states' contract (the table `0x32FE28`, indexed by the byte 0x1E49828): the dispatcher calls the registry row of the current state, whose step returns `MenuResult` of kind `Stay` with `code` the game's
// handler return: `kStay` (0) stay, `kNext` (1) the dispatcher runs `0x2B1BF0` (0x1E49828 = 0x1E49829, the per-state bytes cleared), `kRace` (2) and `kMainMenu` (3) set the machine word, which the next tick
// acts on (`0x2B2088` cases 2 and 3). A state never changes the menu block's screen itself.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "ui/menu/kit/ext/vs_frame_words.h"
#include "ui/menu/kit/ext/vs_player_words.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::ui::menu::kit::ext::vs {

// The block: 0x1E49820 to 0x1E49B6F (212 words). The game reads and writes it by byte and halfword; `byteAt` and the others below address it by the game's address.
inline constexpr std::uint32_t kBlockAddress = 0x1E49820;
inline constexpr std::size_t kBlockWords = 212;
inline constexpr std::uint32_t kBlockEnd = kBlockAddress + 4 * kBlockWords;

// Named bytes of the block (the dispatcher's and `0x2B1BF0`'s; the pages name their own in their headers).
inline constexpr std::uint32_t kState = 0x1E49828;        // the current state, the index into the table
inline constexpr std::uint32_t kNextState = 0x1E49829;    // the state `0x2B1BF0` moves to
inline constexpr std::uint32_t kStep = 0x1E4982A;         // the state's own step, cleared by `0x2B1BF0`
inline constexpr std::uint32_t kHold = 0x1E4982B;         // nonzero: the dispatcher skips the strip's and the backdrop's calls this tick
inline constexpr std::uint32_t kBackdrop = 0x1E4983E;     // the argument of `0x251230` (0x71 on the rule pages, 0x42 on the players' pages)
inline constexpr std::uint32_t kStripSet = 0x1E4983F;     // the hint strip's wanted set (`0x2C09A8`)
inline constexpr std::uint32_t kPlayerRecordBytes = 0x110;   // a player's area in the block (`vs_names.h`: `kPlayerBytes`, `area`)

// The handler returns (the contract above).
enum Handler : std::uint32_t { kStay = 0, kNext = 1, kRace = 2, kMainMenu = 3 };

// The states (the table `0x32FE28`): the registry rows `vs_state_00` to `vs_state_13`.
inline constexpr std::size_t kStates = 14;
namespace vs_state {
inline constexpr std::int32_t kSetUp = 0, kRules = 1, kCourse = 2, kRows = 3;                    // VS00 to VS03
inline constexpr std::int32_t kProfile1 = 4, kCar1 = 5, kEngine1 = 6, kGearbox1 = 7;            // player 1's pages, VS04 to VS07
inline constexpr std::int32_t kProfile2 = 8, kCar2 = 9, kEngine2 = 10, kGearbox2 = 11;          // player 2's, VS08 to VS11
inline constexpr std::int32_t kToRace = 12, kToMainMenu = 13;                                   // VS12, VS13
}  // namespace vs_state
static_assert(vs_state::kToMainMenu + 1 == static_cast<std::int32_t>(kStates));

// The pool: the block, then the frame's words, then the players' words.
inline constexpr std::size_t kFrameWordsAt = kBlockWords;
inline constexpr std::size_t kPlayerWordsAt = kFrameWordsAt + kFrameWordAddresses.size();
inline constexpr std::size_t kPoolWords = kPlayerWordsAt + kPlayerWordAddresses.size();
static_assert(kPoolWords <= kScreenPoolWords, "the VS machine's words must fit the VS entry's pool");
inline constexpr std::array<std::uint32_t, kPoolWords> kPoolAddresses = [] {
  std::array<std::uint32_t, kPoolWords> out{};
  for (std::size_t i = 0; i < kBlockWords; ++i) out[i] = kBlockAddress + 4 * static_cast<std::uint32_t>(i);
  for (std::size_t i = 0; i < kFrameWordAddresses.size(); ++i) out[kFrameWordsAt + i] = kFrameWordAddresses[i];
  for (std::size_t i = 0; i < kPlayerWordAddresses.size(); ++i) out[kPlayerWordsAt + i] = kPlayerWordAddresses[i];
  return out;
}();

// The block's words that hold a loader address: the car page `0x2B4458` copies the loader's heap mark (`0x335004`) into 0x1E49820 (at its entry, player 0) and 0x1E49824 (after the scene's load), and writes it
// back on moves and on leaving. The heap is the loader's, not modelled: a page stores `pointer_word::kLoaderHandle` where the game stores the mark, and the walks compare such a word as "set" (nonzero) against
// the trace, as the menu block's pointer words.
inline constexpr std::array<std::uint32_t, 2> kLoaderAddressWords = {0x1E49820, 0x1E49824};

// The registry row whose pool holds the machine (the VS states find it by name; the kit does not know the registry).
inline constexpr const char* kPoolScreen = "vs_entry";

using Pool = std::array<std::uint32_t, kScreenPoolWords>;

// The block by the game's address (little-endian, as the game's memory).
inline std::uint8_t byteAt(const Pool& p, std::uint32_t address) {
  std::uint8_t v;
  std::memcpy(&v, reinterpret_cast<const std::uint8_t*>(p.data()) + (address - kBlockAddress), 1);
  return v;
}
inline void setByte(Pool& p, std::uint32_t address, std::uint8_t v) { std::memcpy(reinterpret_cast<std::uint8_t*>(p.data()) + (address - kBlockAddress), &v, 1); }
inline std::uint16_t halfAt(const Pool& p, std::uint32_t address) {
  std::uint16_t v;
  std::memcpy(&v, reinterpret_cast<const std::uint8_t*>(p.data()) + (address - kBlockAddress), 2);
  return v;
}
inline void setHalf(Pool& p, std::uint32_t address, std::uint16_t v) { std::memcpy(reinterpret_cast<std::uint8_t*>(p.data()) + (address - kBlockAddress), &v, 2); }
inline std::uint32_t wordAt(const Pool& p, std::uint32_t address) { return p[(address - kBlockAddress) / 4]; }
inline void setWord(Pool& p, std::uint32_t address, std::uint32_t v) { p[(address - kBlockAddress) / 4] = v; }

// The single words by their index in the lane's list.
inline std::uint32_t& frameWord(Pool& p, std::size_t index) { return p[kFrameWordsAt + index]; }
inline std::uint32_t& playerWord(Pool& p, std::size_t index) { return p[kPlayerWordsAt + index]; }

}  // namespace kamata::ui::menu::kit::ext::vs

#pragma once
// More kit additions of piece U1b-runner (K8 wave 2), free functions over `MenuKit&` in the runner's namespace (docs/status/k8/requests/u1b-runner-support.md): the game's own random generator `0x211AA0`
// (not the library's `rand`: it logs no draw), halfwords of the record's prefix below the slot (class, round and the music choice live there), and scene requests that carry the words that say what to show.
#include <cstdint>
#include <initializer_list>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext::runner {

// The index in `MenuState::outside` that holds the generator's state (the game's word at gp - 0x5BEC).
inline constexpr std::size_t kGameRngWord = outside_word::kGameRng;
// The index in `MenuState::outside` of the generator's seed input: the hardware counter `0x211A68` reads when a screen reseeds the generator (the game keeps it in the word at gp - 0x5BF0, RAM `0x334A80`, the
// generator's state follows it at `0x334A84`). The host sets it each tick (the console's counter); the test module from the trace's block `0x334A80:8` at the tick's end.
inline constexpr std::size_t kGameRngSeedWord = outside_word::kGameRngSeed;

// `0x211AA0`: state = state * 0x41C64E6D + 0x3039, returns the high half of the new state. `site` is for the page's list of call points only: the oracle does not log the function.
std::uint32_t gameRandom(MenuKit& kit, Site site);

// The record's words below the first slot (`0x1E2D100` to `0x1E2D15F`): the game's halfwords and bytes at their addresses. `address` is the game's RAM address.
std::uint32_t prefixHalf(MenuKit& kit, std::uint32_t address);
void setPrefixHalf(MenuKit& kit, std::uint32_t address, std::uint32_t value);
std::uint32_t prefixByte(MenuKit& kit, std::uint32_t address);
// K8 U6 (additive): a whole word of the prefix, and a byte of the record's slot (the game's addresses 0x1E2D160 to 0x1E4F49F: slot 0 is the record the menus work on), read from the record as the game's bytes.
std::uint32_t prefixWord(MenuKit& kit, std::uint32_t address);
std::uint32_t slotByte(MenuKit& kit, std::uint32_t address);

// The site of a request of ours with no call of the game's behind it (a set the host builds, the team's paint).
inline constexpr Site kSiteAddition = 0;

// A request for a 3D scene or a drawing the oracle does not log, with the words that say what to show.
void sceneWords(MenuKit& kit, std::uint16_t kind, Site site, std::initializer_list<std::uint32_t> words);

// The `CarPaint` request of the record's team colours (the colour slot's four colours, each red | green << 8 | blue << 16): what the host paints a screen's cars with (the car select's list, the garage, the
// status report's turntable). An addition of ours, no call of the game's.
void teamPaint(MenuKit& kit, Site site);

}  // namespace kamata::ui::menu::kit::ext::runner

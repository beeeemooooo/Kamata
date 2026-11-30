#pragma once
// The options' controller page (`0x2BA8E0(port)`, docs/behaviour/menus/controller1_setup.md), shared by screens 06 (port 0) and 07 (port 1): a machine of 26 states over the table `0x314900` with a record of its own
// (`0x1E49A70`) and six animations (entries 2 to 7 of `0x1DABEC0`). Ported: the set-up, the step, state 0 (the fade in and the choice of the type page), the digital pads' states 1 and 2, the analog pads' states 3 to 9
// (the type, its variant, the steering mode, the throttle's and the brake's pressure rows, the vibration, the saving), state 25 (the leaving) and the restore when the pad is pulled out. States 10 to 24 (the pads of
// types 3 and 4, which the reference machine's pad library never reports) are reported, not run. A kit addition of K8 U4c and U4d under `kit/ext`, as the options' sliding list. Walks W4 and W4x.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/kit/menu_state.h"

namespace kamata::ui::menu::controller_page {

// The page's own words, in order: the screen's pool holds these as the game's words (the test module seeds them from the trace at a row's entry and compares them every tick).
inline constexpr std::size_t kRecordWords = 60;      // 0x1E49A70 .. 0x1E49B5F
inline constexpr std::size_t kAnimationEntries = 6;  // entries 2 to 7
enum PoolWord : std::size_t {
  kStep = 0,       // 0x3348B8: 0 not set up, 1 running, 2 finished
  kState = 1,      // 0x334D28 (the word at 0x3348BC points here): the machine's state
  kHandler = 2,    // 0x334D2C: the handler index
  kRecord = 3,     // 0x1E49A70: the page's record (kRecordWords words)
  kAnimations = kRecord + kRecordWords,   // entries 2 to 7 of the animation table, six words each
  kPoolWords = kAnimations + kAnimationEntries * 6,
};
static_assert(kPoolWords <= kScreenPoolWords, "the controller page's words must fit a screen's pool");

namespace detail {
constexpr std::array<std::uint32_t, kPoolWords> poolAddresses() {
  std::array<std::uint32_t, kPoolWords> a{};
  a[kStep] = 0x3348B8;
  a[kState] = 0x334D28;
  a[kHandler] = 0x334D2C;
  for (std::size_t i = 0; i < kRecordWords; ++i) a[kRecord + i] = 0x1E49A70 + static_cast<std::uint32_t>(i) * 4;
  for (std::size_t i = 0; i < kAnimationEntries * 6; ++i) a[kAnimations + i] = 0x1DABEF0 + static_cast<std::uint32_t>(i) * 4;
  return a;
}
}  // namespace detail
inline constexpr std::array<std::uint32_t, kPoolWords> kPoolAddresses = detail::poolAddresses();

// What a tick of the page did.
struct Outcome {
  enum class Kind : std::uint8_t {
    Running,      // the tick ran
    Unported,     // the machine is in a state this part does not port (`state`: 10 to 24, the pads of types 3 and 4); nothing was done
  };
  Kind kind = Kind::Running;
  std::uint32_t state = 0;
};

// One tick of the page of `port` (0 or 1), `pool` the screen's pool (kPoolWords words).
Outcome step(MenuKit& kit, std::uint32_t* pool, int port);

}  // namespace kamata::ui::menu::controller_page

#pragma once
// The five parts of the logo's build-up (the letters n a m c o), as the game's scene object keeps them (docs/behaviour/logo-screen.md 4): each waits, turns in and settles, and on finishing starts its
// group of dots (`0x2B8DE0`); the set-up that draws the waits (`0x2B8820`), and the picture's parts of the draw (`0x2B9198`): the model or the sprites of each part, the black cover and the glow.
// Pure; the state is a value the screen owns.
#include <array>
#include <cstdint>

#include "ui/logo/dot_cloud.h"
#include "ui/logo/logo_constants.h"
#include "view/logo_frame.h"

namespace kamata::ui {

// A part's stage, the game's flag bits: `Waiting` (bit 0: the part is in place at its first angle while its delay counts up), `Turning` (bit 1: it turns in over `kPartTurnTicks`), `Done` (bits 2 and 3: its
// sharp letter fades out over 60 ticks and its blurred letter stands).
enum class PartStage : std::uint8_t { Waiting, Turning, Done };

class LogoParts {
public:
  // `0x2B8820` as the script calls it (the arguments 1, 2, 1): the order of the five parts' delays is the mode 2's, the turn lasts 60 ticks, and no random number is drawn.
  explicit LogoParts(const LogoConstants& constants);

  // One tick of `0x2B8DE0`: the dots' timers (`0x2B7DA8`: it steps the cloud it is given, as the game's function does) first, then the five parts, then the cover's value.
  void step(DotCloud& cloud);

  // The tick counter the game keeps at +0x10C of the object: `0x2B97F0` adds one after the draw.
  std::int32_t tick() const { return tick_; }
  void advanceTick() { ++tick_; }

  // The build-up's parts of the draw (`0x2B9198`): fills `frame.parts`, `cover`, `glow` and `glowAlpha`.
  void fill(view::LogoFrame& frame) const;

  // The game's own words, for the V0 check against the generated function (tests/v0/v0_logo.cpp).
  struct Part {
    PartStage stage;
    std::int32_t counter;     // C: negative while the delay runs, then the turn's tick, then the fade's
    std::int32_t length;      // D: 60
    std::int32_t alpha;       // A: the sharp letter's alpha (of 128)
    float angle;              // V.x
    float depth;              // R.z
  };
  const std::array<Part, view::kLogoParts>& parts() const { return parts_; }
  std::int32_t cover() const { return cover_; }

private:
  std::array<Part, view::kLogoParts> parts_{};
  std::int32_t tick_ = 0;
  std::int32_t cover_ = 0;      // Q+0x110
  LogoConstants constants_;
};

}  // namespace kamata::ui

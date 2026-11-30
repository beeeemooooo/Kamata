#pragma once
// The Namco logo screen (docs/behaviour/logo-screen.md): the game's logo script (`0x2B76C8` and the steps its tables name) as one pure step. `LogoScreen::step` is one tick of the game's handler: it takes what
// the caller has (the load's state), moves the six timers and the five parts, and returns the picture as `view::LogoFrame`. The data (the dots, the data-section words) is the caller's to read from the
// user's files and hand in; nothing here reads a file, draws, or draws a random number (the path the logo runs never calls `rand`, docs/behaviour/logo-screen.md 5).
#include <cstdint>
#include <vector>

#include "ui/logo/dot_cloud.h"
#include "ui/logo/logo_constants.h"
#include "ui/logo/parts.h"
#include "view/logo_frame.h"

namespace kamata::ui {

struct LogoInput {
  bool dataReady = true;       // the wait step's condition (`0x2B7848`: the logo's file has been read)
  bool nextLoadReady = true;   // the next phase's background load has finished (the game's handler state, `0x2B7678`)
};

// The steps of the game's script, in the order the handler runs them (the state lists of table 0x314798 in the order the script `{6, 3, 4, 2}` of `0x330008 + 0x70` gives; the first two states, the
// load and the script's choice, run once).
enum class LogoStep : std::uint8_t {
  Load, Wait, Install, ChooseScript,       // state 0 (0x2B7810, 0x2B7848, 0x2B7870) and state 1 (0x2B7638)
  SetUp, BuildUp,                          // state 6: 0x2B98B8 (the set-up), 0x2B97F0 (the build-up, 141 ticks)
  SettleStart, Settled,                    // state 3: 0x2B86E8, 0x2B8738 (121 ticks)
  FadeStart, FadeOut,                      // state 4: 0x2B8608, 0x2B8650 (61 ticks)
  Release, Pause, Finish,                  // state 2: 0x2B7650, 0x2B7670, 0x2B7678
};

class LogoScreen {
public:
  LogoScreen(const std::vector<LogoDot>& dots, const LogoConstants& constants);

  // One tick of the handler.
  view::LogoFrame step(const LogoInput& input);

  LogoStep stepNow() const { return step_; }

private:
  DotCloud cloud_;
  LogoParts parts_;
  LogoStep step_ = LogoStep::Load;
  std::int32_t counter_ = 0;   // the step's own counter (the game's +0x14 of the dots' object)
  std::uint32_t tick_ = 0;
  bool loadNext_ = false;
};

}  // namespace kamata::ui

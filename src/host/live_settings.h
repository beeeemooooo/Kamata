#pragma once
// Ours (docs/SETTINGS_PLAN.md 2.3, piece S1b): what the settings menu can change while the windowed run goes, as calls on the run's host. The menu (S3, S4) holds one of these and knows nothing of the window, the
// swap chain or the presenter; the run implements it. Each call applies what it can and says why when it cannot (the menu then tells the player the change waits for a restart); a change that is refused changes nothing.
//
// What is not here, because it cannot change in a running window cheaply: the swap chain's frame latency and the anti-aliasing (docs/status/settings/s1.md).
//
// Thread contract: every call is made on the loop's thread (the one that runs `runRaceLoop` and the window's event pump), between pictures, as `RunHold` is used; the implementation touches the window, the swap
// chain and the presenter, which that thread alone owns, and does no locking. A call from another thread is a defect.
#include <cstddef>
#include <cstdint>
#include <string>

#include "core/status.h"
#include "host/full_screen_mode.h"
#include "host/graphics_choice.h"
#include "host/pad_layout.h"
#include "host/rate_choice.h"

namespace kamata::host {

class LiveSettings {
 public:
  virtual ~LiveSettings() = default;

  // The rate and variable refresh (kamata.ini `[display] rate`, `vrr`): the pacing is chosen again from them and the presenter re-armed once the display has settled (`settleDisplayChange`, three pictures later), with
  // the game's 60 ticks a second unchanged. Refused, the old pacing kept, when the new one needs tearing presents (`--vrr`, uncapped) and the swap chain was made without them (the flag is fixed when it is made).
  virtual core::Status setPacing(RateChoice rate, bool variableRefresh) = 0;

  // Full screen or a window (kamata.ini `fullscreen`; the same switch as Alt+Enter), and the size of the window when it is not full screen (`window_size`: at once for a window, kept for the next switch to a window when
  // full screen). The loop follows the new size as it follows a resize.
  virtual core::Status setFullScreen(bool on) = 0;
  virtual core::Status setWindowSize(std::uint32_t width, std::uint32_t height) = 0;
  // The gamepads' layout (kamata.ini `pad_layout`): from the next tick.
  virtual core::Status setPadLayout(PadLayout layout) = 0;

  // One of the wheel's buttons (kamata.ini `[controls] wheel_button_*`): `place` is 0..8 in the order start, confirm,
  // back, gear down, gear up, view, look back, square, circle; `index` is the joystick button or -1. From the next
  // tick (the wheel's mapping is read each tick), so the Buttons page's learning applies at once.
  virtual core::Status setWheelButton(std::size_t place, int index) = 0;

  // The full-screen mode (kamata.ini `fullscreen_resolution`): switched at once when the window is full screen, else kept for the next time. Returns what was asked and what the display gave, for the report.
  virtual std::string setFullScreenMode(FullScreenMode mode) = 0;

  // The controller's rumble (kamata.ini `[controls] rumble`): off silences the motors at once and keeps them silent; on lets the race's levels through again from the next tick. Refused when the race was made with the
  // game's vibration switch off (the pad setup is fixed at the race's creation; the simulation then asks for none): the setting is for the next start.
  virtual core::Status setRumble(bool on) = 0;

  // The extra chase camera (kamata.ini `[display] extra_chase_camera`, ours): the races the run loads from now on start with it or without it (`RaceStart::extraChaseCamera`); the race in place keeps what it started with. Refused
  // in a run that loads no races of the player's (the loop's own race).
  virtual core::Status setExtraChaseCamera(bool on) = 0;

  // A graphics choice of the races (`GraphicsChoice`): the races the run loads from now on are made with it (the scene's load decides it: mip levels, ray tracing with its fallback where the device has no ray queries); the race in place keeps
  // what it was loaded with. Refused in a run that loads no races of the player's (the loop's own race).
  virtual core::Status setGraphicsChoice(GraphicsChoice which, bool on) = 0;
};

}  // namespace kamata::host

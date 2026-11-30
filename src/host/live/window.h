#pragma once
// The program's window (K3 G slice 2): an SDL window made hidden, shown when the program is ready, its size in pixels, the native handle the RHI's swap chain is made on, and the
// events the run reacts to (the window's close, the Escape key). SDL types stay in `window.cpp`: this header names none, so the code that makes the device and the loop
// does not see SDL. The only file of the windowed run that calls SDL.
#include <cstdint>
#include <memory>
#include <vector>

#include "core/outcome.h"
#include "host/control_state.h"
#include "host/display_event.h"
#include "host/pad_layout.h"
#include "host/rumble.h"

namespace kamata::host::live {

class Window {
 public:
  // Starts SDL's video system and makes a window of `width` x `height` (pixels: the window is not made density-scaled, so the points SDL says are the pixels the swap chain
  // has), hidden; `fullScreen`: covering the display, borderless, at the desktop's size (`width` x `height` is then the size it takes when switched to a window). Alt+Enter or F11 switches between the two while it runs
  // (`pump`), and the pointer is hidden in full screen. Fails with SDL's message.
  static core::Outcome<std::unique_ptr<Window>> create(const char* title, std::uint32_t width, std::uint32_t height, bool fullScreen);
  ~Window();
  Window(const Window&) = delete;
  Window& operator=(const Window&) = delete;

  void show();
  // Whether the window has the input focus (a window that is hidden or behind another has not): while it has not, a run played by hand is suspended (`LoopHost::suspended`).
  bool hasFocus() const;
  std::uint32_t width() const;    // in pixels
  std::uint32_t height() const;

  // Asks for a client area of `width` x `height` pixels and waits for the system to make it so (a hidden window too).
  void resize(std::uint32_t width, std::uint32_t height);

  // The operating system's handle of the window, opaque (`rhi::SwapchainDesc::nativeWindow`); null when SDL has none.
  void* nativeHandle() const;

  // Handles what the system has queued for the window (a gamepad plugged in or out too); true while the run goes on, false once the user closed the window or, when `escapeQuits`, pressed Escape.
  bool pump(bool escapeQuits);

  // What `pump` saw of the display the window is on since the last call (it moved to another display, the display's mode or refresh changed, its scale changed), oldest first (K10 B6, D2001).
  std::vector<DisplayEvent> takeDisplayEvents();

  // What the player does now, as the pad the game has (controller_sample.h): the arrow keys or WASD (the directions, accelerate on up and brake on down), Q and E (gears), V (view), C (look back),
  // Enter or Space (Start); the gamepads in the layout `setPadLayout` chose (gamepad_mapping.h has both: the game's, where either trigger looks back, and the analog one, where the triggers are the pedals
  // and Circle looks back). With a gamepad plugged in the report is the analog pad's.
  ControlState controls() const;
  // The gamepads' layout from now on (kamata.ini `pad_layout`, `--pad-layout`; the game's by default).
  void setPadLayout(PadLayout layout);

  // Tells the first gamepad's motors what to do, once a tick: what changed is sent to the platform by a thread of the window's (`RumbleSender`), the tick never waits for it, and the levels
  // are held until the next change. Nothing without a gamepad (or one that cannot vibrate), and the levels are zero while the window has no input focus.
  void rumble(const RumbleLevels& levels);

 private:
  Window() = default;
  void fillGamepadPlaces(std::uint32_t added);   // gamepads take the first and second player's places in the order they are plugged in
  void switchFullScreen();   // Alt+Enter or F11: full screen to a window (its size and place the first time) or back
  void bindRumblePad();   // after the gamepads' places changed: the sender's thread is given the first player's gamepad
  void applyRumble();   // posts what the race wants, or none while the window has no input focus; the one place that looks at the focus

  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::host::live

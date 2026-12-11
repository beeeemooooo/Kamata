#pragma once
// What a player does with the controller in a tick, the one way a keyboard, a gamepad or a test says it, in the terms of the game's own pad: the four directions, two pedal pressures,
// the left stick, and the buttons the screens and the race read (Start, L1, R1, view, look back). `controller_sample.h` turns it into the game's pad sample; nothing here is
// the game's byte layout. Depends on nothing.
#include <cstdint>

namespace kamata::host {

// The second player's controller in the two-player race (K6 H1a, H1b): a digital pad, from the keyboard's second half and from a second gamepad when one is plugged in (a key or a button either way). The first player's
// `ControlState` carries it so that one sample of the controls is the whole tick's; only a two-player race reads it (`controllerSamples`), every other race ignores it.
struct SecondPad {
  bool left = false, right = false, up = false, down = false;   // the directions: the keys I J K L, the second gamepad's d-pad and left stick
  bool accelerate = false, brake = false;   // the pedals as the pad's Cross and Square: the keys I and K, the gamepad's south and west buttons
  bool start = false;        // the second pad's Start also pauses the two-player race
  bool confirm = false;      // chooses in the pause when the second player paused: the Start key or button, the south button
  bool back = false;         // continues from the pause: the gamepad's Triangle (the game's cancel)
  bool l1 = false, r1 = false, lookBack = false;   // gear down, gear up, look back
  bool connected = false;    // a second gamepad is plugged in: the menus see a pad at port 1 whether or not a button is down (the VS menu's second player reads it; D1396, D1677)
  bool operator==(const SecondPad&) const = default;
};

// The developer's keys of the screen browser (`kamata --menus --browse`, ours): levels, as every key of the controls is; the browser takes the edges. Nothing else reads them.
struct BrowserKeys {
  bool previous = false, next = false;   // the screen before and after in the registry (F1, F2)
  bool pause = false, step = false;      // hold the menu's ticks; make one tick while held (F3, F4)
  bool restart = false;                  // enter the screen again, from its entry values (F5)
  bool operator==(const BrowserKeys&) const = default;
};

struct ControlState {
  bool left = false, right = false, up = false, down = false;   // the directions: the arrow keys, WASD or the d-pad
  std::uint8_t throttle = 0, brake = 0;                         // the two pedals, 0 to 255: a key or a button is 255 (the gamepad's triggers are the look back: gamepad_mapping.h)
  std::uint8_t stickX = 0x80, stickY = 0x80;                    // the left stick, 0 to 255 with 0x80 at rest (the pad's own byte: up and left are the low values)
  bool start = false;       // the screens' Start; in the race the pause
  bool confirm = false;     // chooses in a menu: Enter, Space or the gamepad's south button
  bool back = false;        // leaves a menu: Escape or the gamepad's Triangle (the game's cancel, pad bit 0x10)
  bool escape = false;      // the Escape key alone: in a race a Start press (it opens the pause; race-flow-host.md 4), while paused it is `back`
  bool l1 = false, r1 = false;   // the two upper shoulder buttons: the opening cinematic's view keys, the race's gear down and gear up
  bool triangle = false;    // the race's view button
  bool square = false;      // the menus' Square (the pause's sound page enters its edit mode with it: K8 H3): the X key, the gamepad's west button
  bool circle = false;      // the menus' Circle (pad bit 0x20: only the music player reads it, its exit): the gamepad's east button, and the Escape key with the cancel
  bool lookBack = false;    // the race's look-back button (the pad's L2): the C key, a gamepad's L2 or R2 (Circle in the analog layout)
  bool select = false;      // the pad's Back/Select button, or F1 (not with --browse, where F1 is the browser's): opens and closes the settings menu (ours). The window reads its press from the event queue (`OverlayKey::Select`); no game screen reads this
  bool devWin = false;      // the developer's win key (F9, ours; a level, as the keys are): only a race stage of a run started with `--dev-win-key` reads it (host/race_stage.h)
  BrowserKeys browser;      // the screen browser's keys (a developer's mode: only `kamata --menus --browse` reads them)
  SecondPad second;         // the second player's keys (the window fills them from the keyboard's second half; a two-player race reads them)
  bool gamepad = false;     // a gamepad is the player's controller: its report is the pressure-sensitive analog pad's; without one it is a digital pad
  // A PC wheel (host/wheel_device.h): when one is bound the sample is the game's scheme 3 (an absolute steering axis and
  // analog pedals), which takes precedence over the keyboard's and the gamepad's steering; their buttons and, when the
  // wheel has no pedals, their pedals still work. All of these are unused without a wheel.
  bool wheel = false;       // a wheel is the player's controller
  std::uint8_t wheelSteering = 0x80, wheelThrottle = 0, wheelBrake = 0;   // scheme 3's bytes: 0x80 centre, pedals 0..255
  bool wheelPedals = false; // the throttle and the brake are the wheel's own pedals, not the keyboard's or the gamepad's
  float wheelPosition = 0.0f;   // the wheel's own angle after calibration, -1..1 with 0 at centre, independent of the keyboard/gamepad fallback above: the force feedback's centring spring reads it
  bool operator==(const ControlState&) const = default;   // (the flow's recording keeps a tick's controls only when they change)
};

}  // namespace kamata::host

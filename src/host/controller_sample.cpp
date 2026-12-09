#include "host/controller_sample.h"

#include <array>

#include "sim/pad_input.h"

namespace kamata::host {

namespace {

// The buttons of the pad's halfword, a bit set while the button is down (the numbers of `sim::padInput`: inputs 1 to 14, `pad_input.h`). Left, right and Start are named there.
constexpr std::uint16_t kUp = 0x1000, kDown = 0x4000, kLeft = sim::kPadLeftButton, kRight = sim::kPadRightButton, kStart = sim::kPadStartButton;
constexpr std::uint16_t kLookBack = 0x1, kGearDown = 0x4, kGearUp = 0x8, kView = 0x10, kCross = 0x40, kSquare = 0x80;   // L2, L1, R1, Triangle, Cross, Square

// The analog report: the two sticks (right x and y, left x and y), then the pressure of each button in the order the report has them (`pad_input.h`, inputs 24 to 35).
enum Analog : std::size_t {
  kRightStickX = 0, kRightStickY, kLeftStickX, kLeftStickY,
  kRightPressure, kLeftPressure, kUpPressure, kDownPressure, kTrianglePressure, kCirclePressure, kCrossPressure, kSquarePressure, kL1Pressure, kR1Pressure, kL2Pressure, kR2Pressure,
};
constexpr std::uint8_t kPressed = 0xFF, kStickRest = 0x80;
constexpr std::uint8_t kPressureAnalogPad = 2;   // the DualShock 2's report: sticks and pressures (`sim::PadSample::type`)
constexpr std::uint8_t kAnalogWheel = 3;         // the game's scheme 3: an absolute steering axis and analog pedals (sim/pad_controls.h)

// The view button (the keyboard's V, the gamepad's North button: `live/window.cpp`; the PS2's triangle) is the pad's Triangle, which the game's setup record names as the view (input 11, mask 0x10,
// pads.md 4.6): the simulation's pad step turns it into the view byte, and `0x200E28` toggles the race camera between the view from the car and the chase camera on its press (D1049 closed).
// What a press does is the race's rule, not the pad's: the host's debug cycle (KAMATA_DEBUG_CAMERA_CYCLE) steps every ported mode instead (`sim::ViewRun::cycleCameraModes`).

void press(sim::PadSample& pad, bool down, std::uint16_t button) {
  if (down) pad.buttons = static_cast<std::uint16_t>(pad.buttons | button);
}

// The buttons both players' pads press alike (`ControlState` and `SecondPad` name them the same): the directions, Start, the look-back and the two gears.
template <class Keys>
void pressShared(sim::PadSample& pad, const Keys& keys) {
  press(pad, keys.up, kUp);
  press(pad, keys.down, kDown);
  press(pad, keys.left, kLeft);
  press(pad, keys.right, kRight);
  press(pad, keys.start, kStart);
  press(pad, keys.lookBack, kLookBack);
  press(pad, keys.l1, kGearDown);
  press(pad, keys.r1, kGearUp);
}

// The second player's digital pad: the shared buttons and the pedals as the buttons (Cross accelerates, Square brakes).
sim::PadSample secondSampleOf(const SecondPad& keys) {
  sim::PadSample pad;
  pad.present = true;
  pressShared(pad, keys);
  press(pad, keys.accelerate, kCross);
  press(pad, keys.brake, kSquare);
  return pad;
}

}  // namespace

sim::PadSamples controllerSamples(const ControlState& controls, bool twoPlayers) {
  sim::PadSamples samples;
  if (twoPlayers) samples[1] = secondSampleOf(controls.second);
  sim::PadSample& pad = samples[0];
  pad.present = true;
  pressShared(pad, controls);
  press(pad, controls.triangle, kView);
  press(pad, (controls.wheel ? controls.wheelThrottle : controls.throttle) != 0, kCross);   // a pedal is a pressure on Cross and Square: the buttons are down when there is any
  press(pad, (controls.wheel ? controls.wheelBrake : controls.brake) != 0, kSquare);
  // A wheel is the game's own scheme 3: analog byte 0 steers (0x80 centre), bytes 1 and 2 are the pedals
  // (sim/pad_controls.h `schemeThree`; the setup in host/default_race.cpp is the matching one). Its pedals take
  // the keyboard's or the gamepad's place; without wheel pedals, their bytes are used instead.
  if (controls.wheel) {
    pad.type = kAnalogWheel;
    auto& report = pad.analog;
    report[0] = controls.wheelSteering;
    report[1] = controls.wheelPedals ? controls.wheelThrottle : controls.throttle;
    report[2] = controls.wheelPedals ? controls.wheelBrake : controls.brake;
    return samples;
  }
  if (!controls.gamepad) return samples;   // a digital pad reports buttons only

  pad.type = kPressureAnalogPad;
  auto& report = pad.analog;
  report[kRightStickX] = report[kRightStickY] = kStickRest;
  report[kLeftStickX] = controls.stickX;
  report[kLeftStickY] = controls.stickY;
  report[kRightPressure] = controls.right ? kPressed : 0;
  report[kLeftPressure] = controls.left ? kPressed : 0;
  report[kUpPressure] = controls.up ? kPressed : 0;
  report[kDownPressure] = controls.down ? kPressed : 0;
  report[kTrianglePressure] = controls.triangle ? kPressed : 0;
  report[kCrossPressure] = controls.throttle;
  report[kSquarePressure] = controls.brake;
  report[kL1Pressure] = controls.l1 ? kPressed : 0;
  report[kR1Pressure] = controls.r1 ? kPressed : 0;
  report[kL2Pressure] = controls.lookBack ? kPressed : 0;
  return samples;
}

void pressViewButton(sim::PadSample& pad) {
  if (!pad.present) return;
  press(pad, true, kView);
  if (pad.type == kPressureAnalogPad) pad.analog[kTrianglePressure] = kPressed;
}

sim::PadSamples idlePadSamples(bool twoPlayers) { return controllerSamples({}, twoPlayers); }

}  // namespace kamata::host

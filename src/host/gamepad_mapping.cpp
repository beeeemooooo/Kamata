#include "host/gamepad_mapping.h"

#include <algorithm>

namespace kamata::host {

namespace {

constexpr std::uint8_t kFullPressure = 0xFF;
constexpr int kStickDeadZone = 8192;              // a quarter of the stick's travel: the second player's pad is digital, the stick steers by direction only
constexpr std::uint8_t kTriggerPressed = 0x40;    // a trigger (L2, R2) counts as held from a quarter of its travel

// A trigger's travel (0 to 32767) as a pressure byte, and a stick's position (-32768 to 32767) as the pad's stick byte (0x80 at rest, the low values up and left).
std::uint8_t pressureOf(std::int16_t trigger) { return static_cast<std::uint8_t>(std::clamp(trigger >> 7, 0, 255)); }
std::uint8_t stickByteOf(std::int16_t axis) { return static_cast<std::uint8_t>((axis >> 8) + 128); }

bool held(std::int16_t trigger) { return pressureOf(trigger) >= kTriggerPressed; }

// The look back: in the game's layout L2 or R2 held (the setup's inputs 7 and 8 read either), as the game's DualShock; in the analog layout Circle (ours: the triggers are the pedals there).
bool lookingBack(const GamepadReading& pad, PadLayout layout) { return layout == PadLayout::Game ? held(pad.leftTrigger) || held(pad.rightTrigger) : pad.east; }

}  // namespace

void applyFirstGamepad(const GamepadReading& pad, PadLayout layout, ControlState& state) {
  state.gamepad = true;
  state.left = state.left || pad.dpadLeft;
  state.right = state.right || pad.dpadRight;
  state.up = state.up || pad.dpadUp;
  state.down = state.down || pad.dpadDown;
  state.stickX = stickByteOf(pad.leftX);
  state.stickY = stickByteOf(pad.leftY);
  // The pedals are Cross and Square (the south and west buttons, fully pressed: SDL reports no button pressure), and in the analog layout the triggers' travel as their pressures; the keyboard's keys
  // still count beside them.
  const bool analog = layout == PadLayout::Analog;
  state.throttle = std::max({state.throttle, pad.south ? kFullPressure : std::uint8_t{0}, analog ? pressureOf(pad.rightTrigger) : std::uint8_t{0}});
  state.brake = std::max({state.brake, pad.west ? kFullPressure : std::uint8_t{0}, analog ? pressureOf(pad.leftTrigger) : std::uint8_t{0}});
  state.start = state.start || pad.start;
  state.select = state.select || pad.back;
  state.confirm = state.confirm || pad.south;
  state.back = state.back || pad.north;   // the game's cancel is Triangle (0x20FA88: pressed & 0x10), as its view button in a race
  state.l1 = state.l1 || pad.leftShoulder;
  state.r1 = state.r1 || pad.rightShoulder;
  state.triangle = state.triangle || pad.north;
  state.square = state.square || pad.west;
  state.circle = state.circle || pad.east;   // the menus' Circle (0x20): the music player's exit, read by no other screen
  state.lookBack = state.lookBack || lookingBack(pad, layout);
}

void applySecondGamepad(const GamepadReading& pad, PadLayout layout, SecondPad& second) {
  const bool analog = layout == PadLayout::Analog;
  second.left = second.left || pad.dpadLeft || pad.leftX < -kStickDeadZone;
  second.right = second.right || pad.dpadRight || pad.leftX > kStickDeadZone;
  second.up = second.up || pad.dpadUp || pad.leftY < -kStickDeadZone;
  second.down = second.down || pad.dpadDown || pad.leftY > kStickDeadZone;
  second.accelerate = second.accelerate || pad.south || (analog && held(pad.rightTrigger));
  second.brake = second.brake || pad.west || (analog && held(pad.leftTrigger));
  second.start = second.start || pad.start;
  second.confirm = second.confirm || pad.south;
  second.back = second.back || pad.north;
  second.l1 = second.l1 || pad.leftShoulder;
  second.r1 = second.r1 || pad.rightShoulder;
  second.lookBack = second.lookBack || lookingBack(pad, layout);
}

}  // namespace kamata::host

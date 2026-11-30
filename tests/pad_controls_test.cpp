// The pad head kernel in src/sim (pad_controls.h): the schemes of the setup, the pad word they build, the extra bytes, the signals of scheme
// 2, the held pads and the throttle flags. Hand-worked with a pad whose readings are chosen; the comparison with the game's code is the V0
// test (tests/v1/v0_ports.cpp, case in v0_cases/v0_case_race.cpp). These run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/pad_controls.h"

using namespace kamata::sim;

namespace {

// The tables of ranges: the steering rows and the pressure rows give 0 to 100, the wheel -100 to 100.
struct Tables {
  AxisRange steering(std::uint32_t) const { return {0, 100}; }
  AxisRange pressure(std::uint32_t row) const { return {0, 100 + static_cast<std::int32_t>(row)}; }
  std::int32_t wheelLower(std::uint32_t) const { return -100; }
  std::int32_t wheelUpper(std::uint32_t) const { return 100; }
};

PadDevice device(std::uint32_t scheme) {
  PadDevice pad{};
  pad.connection = 0;
  pad.kind = kAnalogPadKind;
  pad.scheme = scheme;
  return pad;
}

PadSetup setupWith(std::uint32_t scheme, SchemeBytes bytes) {
  PadSetup setup{};
  setup.schemes[scheme] = bytes;
  return setup;
}

PadStep step(const PadDevice& pad, const PadSetup& setup, bool held = false, std::int16_t pedalHeld = 0) {
  return stepPad(pad, setup, Tables{}, held, pedalHeld);
}

std::uint32_t throttle(std::uint32_t word) { return throttleLevel(word); }
std::uint32_t brake(std::uint32_t word) { return brakeLevel(word); }

void testNothingToDecode() {
  PadDevice pad = device(0);
  pad.connection = kNoPad;
  PadStep s = step(pad, PadSetup{});
  CHECK(s.controls.word == 0 && !s.publish);
  pad = device(0);
  pad.kind = 0x6F;
  s = step(pad, PadSetup{});
  CHECK(s.controls.word == 0 && !s.publish);
  pad = device(kPadSchemes);  // no scheme: the word is published empty
  s = step(pad, PadSetup{});
  CHECK(s.controls.word == 0 && s.publish);
}

void testSchemeZero() {
  // The left button steers left; inputs 1, 2 (this tick) are the throttle and brake buttons, 3 and 4 (last tick) the two buttons,
  // 5 (last tick) the first extra and 7 and 8 (this tick, the masks 0x1 and 0x2) the second.
  PadDevice pad = device(0);
  pad.now.buttons = kPadLeftButton | 0x100 | 0x800;      // inputs 1 and 2 are the masks 0x100 and 0x800
  pad.pressed.buttons = 0x1000 | 0x2000 | 0x4000;         // inputs 3 and 4 (0x1000, 0x2000); the mask of 5 is 0x4000
  const PadSetup setup = setupWith(0, {0, 1, 2, 3, 4, 5, 7, 8});
  PadStep s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 0x81);                                  // -127
  CHECK(throttle(s.controls.word) == 7 && brake(s.controls.word) == 7);
  CHECK((s.controls.word & 0x4000) != 0 && (s.controls.word & 0x8000) != 0);
  CHECK(s.controls.extras[0] == 1 && s.controls.extras[1] == 0);
  CHECK(s.publish && !s.controls.throttleSignal && !s.controls.brakeSignal);
  pad.now.buttons = kPadRightButton | 0x4000;  // right steers right; inputs 7 and 8 are not pressed
  s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 0x7F && s.controls.extras[1] == 0);
  pad.now.buttons = kPadLeftButton | kPadRightButton | 0x1;  // both buttons: none; input 7 is the mask 0x1
  s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 0 && s.controls.extras[1] == 0x7F);
}

void testSchemeOne() {
  // Steering from the right stick's horizontal axis (input 15 is the first analog byte), the pedals from its vertical axis (input 16).
  PadDevice pad = device(1);
  pad.now.analog[0] = 0x80 + 0x60;
  pad.now.analog[1] = 0x20;
  const PadSetup setup = setupWith(1, {15, 16, 16, 0, 0, 0, 0, 0});
  PadStep s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 85);                                    // 96 less the dead zone 32 of 95, times 127: 85
  CHECK(throttle(s.controls.word) == 6 && brake(s.controls.word) == 0);     // 127 - 32 = 95: 63 of 80 times 127 is 100, 100 >> 4 is 6
  pad.now.analog[1] = 0xC0;                                                 // pulled down: the brake
  s = step(pad, setup);
  CHECK(throttle(s.controls.word) == 0 && brake(s.controls.word) == 3);    // 64 less 32 of 80 times 127 is 50, 50 >> 4 is 3
  // The buttons steer (6): both give nothing, left is -128 before the scaling.
  pad.now.buttons = kPadLeftButton;
  const PadSetup buttons = setupWith(1, {6, 1, 2, 0, 0, 0, 0, 0});
  s = step(pad, buttons);
  CHECK((s.controls.word & 0xFF) == 0x81);                                  // -128 is cut to -127 by the range, less the dead zone: -95 of 95
}

void testSchemeTwo() {
  // The pedals as buttons (the number is the button plus 0x15, the signal 0xFF when set), then as a pressure (the signal is the scaled
  // pressure).
  PadDevice pad = device(2);
  pad.now.buttons = 0x100;
  PadSetup setup = setupWith(2, {0, 0x15 + 1, 0x15 + 2, 0, 0, 0, 0, 0});
  PadStep s = step(pad, setup);
  CHECK(throttle(s.controls.word) == 7 && s.controls.throttleSignal && *s.controls.throttleSignal == 0xFF);
  CHECK(brake(s.controls.word) == 0 && s.controls.brakeSignal && *s.controls.brakeSignal == 0);
  setup.throttleRow = 1;
  setup.schemes[2][1] = 27;  // input 27 is the sixth analog byte
  pad.now.analog[5] = 200;   // half is 100 of the row's 0 to 100: 127, >> 4 is 7
  s = step(pad, setup);
  CHECK(throttle(s.controls.word) == 7 && s.controls.throttleSignal && *s.controls.throttleSignal == 127);
  // The steering by the pad (0x1B) is padSteering's: the buttons all-or-nothing in mode 0.
  pad.now.buttons = kPadRightButton;
  setup.schemes[2][0] = 0x1B;
  s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 127);
}

void testSchemeThreeAndFour() {
  PadDevice pad = device(3);
  PadSetup setup = setupWith(3, {0, 0x14, 0x15, 0, 0, 0, 0, 0});
  setup.centre = 0x80;
  setup.steerLower = 0;
  setup.steerUpper = 100;
  setup.throttleLower = 0;
  setup.throttleUpper = 200;
  setup.brakeLower = 0;
  setup.brakeUpper = 100;
  pad.now.analog[0] = 0x80 + 50;  // input 19, the steering: 50 of 100
  pad.now.analog[1] = 100;        // input 20: the throttle, 100 of 200: 63, >> 4 is 3
  pad.now.analog[2] = 100;        // input 21: the brake, 100 of 100: 127, >> 4 is 7
  PadStep s = step(pad, setup);
  CHECK((s.controls.word & 0xFF) == 63 && throttle(s.controls.word) == 3 && brake(s.controls.word) == 7);
  // The wheel (scheme 4): -100 to 100, its position 50: 150 of 200 is 95.
  pad = device(4);
  pad.now.wheel = 50;
  s = step(pad, PadSetup{});
  CHECK((s.controls.word & 0xFF) == 95);
}

void testHeldAndFlags() {
  // The pads held: the word is not published and the extra bytes are cleared.
  PadDevice pad = device(0);
  pad.pressed.buttons = 0x4000;
  const PadSetup setup = setupWith(0, {0, 0, 0, 0, 0, 5, 0, 0});
  PadStep s = step(pad, setup);
  CHECK(s.controls.extras[0] == 1 && s.publish);
  s = step(pad, setup, true);
  CHECK(s.controls.extras[0] == 0 && !s.publish);
  // The throttle flags: reaching level 5 presses once; the level between holds, zero releases.
  PedalPress p = pedalPress(5u << 8, 0);
  CHECK(p.pressed == 1 && p.held == 1);
  p = pedalPress(7u << 8, 1);
  CHECK(p.pressed == 0 && p.held == 1);
  p = pedalPress(3u << 8, 1);
  CHECK(p.pressed == 0 && p.held == 1);
  p = pedalPress(0, 1);
  CHECK(p.pressed == 0 && p.held == 0);
  p = pedalPress(3u << 8, 7);
  CHECK(p.held == 7);  // a level between 1 and 4 leaves the flag as it was, whatever its value
  p = pedalPress(5u << 8, 7);
  CHECK(p.held == 1 && p.pressed == 0);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPadControlsUnit() {
  testNothingToDecode();
  testSchemeZero();
  testSchemeOne();
  testSchemeTwo();
  testSchemeThreeAndFour();
  testHeldAndFlags();
  std::printf(g_failures ? "%d check(s) failed\n" : "pad controls tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}

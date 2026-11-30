// The pad reading kernels in src/sim (pad_input.h): which reading an input number names, the axis rescale and the steering value of a
// player. The comparison with the game's own code is the V0 test (tests/v1/v0_ports.cpp, cases in v0_cases/v0_case_race.cpp); these run without the game.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "sim/pad_input.h"

using namespace kamata::sim;

namespace {

PadReading sampleReading() {
  PadReading pad{};
  pad.buttons = 0xA100;
  for (std::uint32_t i = 0; i < kPadAnalogBytes; ++i) pad.analog[i] = static_cast<std::uint8_t>(10 + i);
  pad.wheel = -5;
  return pad;
}

void testPadInput() {
  const PadReading pad = sampleReading();
  CHECK(padInput(pad, 1) == 0x100 && padInput(pad, 4) == 0x2000 && padInput(pad, 6) == 0x8000 && padInput(pad, 2) == 0);
  CHECK(padInput(pad, 7) == 0 && padInput(pad, 14) == 0);
  CHECK(padInput(pad, 15) == 10 && padInput(pad, 18) == 13 && padInput(pad, 19) == 10 && padInput(pad, 22) == 13);  // the first four bytes twice
  CHECK(padInput(pad, 23) == -5);                                                                                  // the halfword, signed
  CHECK(padInput(pad, 24) == 16 && padInput(pad, 25) == 14 && padInput(pad, 26) == 17 && padInput(pad, 27) == 15);
  CHECK(padInput(pad, 28) == 24 && padInput(pad, 29) == 25 && padInput(pad, 30) == 22 && padInput(pad, 31) == 23);
  CHECK(padInput(pad, 32) == 18 && padInput(pad, 35) == 21);
  CHECK(padInput(pad, 0) == 0 && padInput(pad, 36) == 0 && padInput(pad, 0xFFFFFFFFu) == 0);
}

void testRescaleAxis() {
  // range 20 to 120 (width 100): 127 times the distance from 20 over the width, toward zero
  CHECK(rescaleAxis(70, 20, 120) == 63 && rescaleAxis(200, 20, 120) == 127 && rescaleAxis(10, 20, 120) == 0);
  CHECK(rescaleAxis(-70, 20, 120) == -63 && rescaleAxis(-500, 20, 120) == -127 && rescaleAxis(-10, 20, 120) == 0);
  CHECK(rescaleAxis(0, 20, 120) == 0 && rescaleAxis(20, 20, 120) == 0 && rescaleAxis(120, 20, 120) == 127);
  // a range that is empty or backwards gives the clamped distance itself (no scaling): the lower limit when the clamp leaves it below
  // the lower limit, 0 when the range is empty
  CHECK(rescaleAxis(70, 50, 10) == 50 && rescaleAxis(70, 50, 50) == 0);
  // the whole signed range: the width is -1, whose division would overflow; the processor's answer is the dividend negated
  CHECK(rescaleAxis(5, INT32_MIN, INT32_MAX) == INT32_MIN);
}

void testPadSteering() {
  PadReading pad = sampleReading();
  const auto rangeOf = [](std::uint32_t) { return AxisRange{10, 110}; };  // any row
  const auto noRange = [](std::uint32_t) -> AxisRange {
    CHECK(false);  // asked only for a mode other than 0
    return {};
  };
  pad.buttons = kPadLeftButton;
  CHECK(padSteering(pad, 0, noRange) == -127);
  pad.buttons = kPadRightButton;
  CHECK(padSteering(pad, 0, noRange) == 127);
  pad.buttons = kPadLeftButton | kPadRightButton;
  CHECK(padSteering(pad, 0, noRange) == 0 && padSteering(pad, 3, noRange) == 0);
  pad.buttons = 0x0100;
  CHECK(padSteering(pad, 0, noRange) == 0);
  // analog: the left pressure (input 27, byte 5) of 100 gives -51 (half of -100, less 1), then -41 above the dead zone, and 127 times that over 100
  pad.analog[5] = 100;
  pad.buttons = kPadLeftButton;
  CHECK(padSteering(pad, 1, rangeOf) == -52);
  // the right pressure (input 25, byte 4) of 80 gives 40, then 30 above the dead zone
  pad.analog[4] = 80;
  pad.buttons = kPadRightButton;
  CHECK(padSteering(pad, 1, rangeOf) == 38);
  // an odd pressure rounds toward zero before the one is taken off: 7 gives -3 and -4
  pad.analog[5] = 7;
  pad.buttons = kPadLeftButton;
  CHECK(padSteering(pad, 3, [](std::uint32_t row) { return AxisRange{row == 2 ? 0 : 99, 100}; }) == -5);  // mode 3 is row 2
  // no button: a reading of 0 is rescaled all the same; a dead zone that starts below zero turns it into a positive value
  pad.buttons = 0;
  CHECK(padSteering(pad, 1, rangeOf) == 0);
  CHECK(padSteering(pad, 1, [](std::uint32_t) { return AxisRange{-10, 90}; }) == 12);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPadInputUnit() {
  testPadInput();
  testRescaleAxis();
  testPadSteering();
  std::printf(g_failures ? "%d check(s) failed\n" : "pad input tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}

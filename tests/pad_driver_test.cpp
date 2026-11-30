// The pad driver (src/sim/pad_driver.h, pad_driver_stage.h, pad_sample.h, pad_setup.h) and the run with no sound (SoundData::hasTable): hand-worked cases with
// the values chosen. The comparison with the game is the rules lockstep (tests/v1/rules_lockstep.cpp: the pad words and the pad records of 13,858 of the owner's
// race's 13,876 pairs of calls, the rest the sound driver's own vibration requests) and the free run beside the run from sources (tests/v1/free_run.cpp).
#include <array>
#include <cstdint>
#include <cstdio>
#include <memory>

#include "check.h"
#include "sim/bound_tree.h"
#include "sim/pad_driver_stage.h"
#include "sim/pad_sample.h"
#include "sim/pad_setup.h"
#include "sim/sound_stream.h"

namespace {

using namespace kamata::sim;

PadData dataWithPatterns() {
  PadData data;
  data.pressure = {{{0, 25}, {0, 50}, {0, 100}}};
  data.steering = {{{0, 40}, {0, 80}, {0, 120}}};
  // Mode 1: a step of level 100 for 3 ticks, one of 0x40 for 2, then the end. Mode 2: a level the signed byte reads as negative (0x96), which never raises the peak.
  data.vibration[0] = {{1, 100, 3}, {0, 0x40, 2}, {-1, -1, -1}};
  data.vibration[1] = {{1, static_cast<std::int8_t>(0x96), 2}, {-1, -1, -1}};
  data.vibration[2] = {{0, 5, 1}, {-1, -1, -1}};
  data.vibration[3] = {{0, 5, 1}, {-1, -1, -1}};
  return data;
}

PadSample sampleWith(std::uint8_t type, std::uint16_t buttons) {
  PadSample sample;
  sample.present = true;
  sample.type = type;
  sample.buttons = buttons;
  return sample;
}

void aSampleRoundTripsAndABadOneIsRefused() {
  PadSample in = sampleWith(2, 0xA55A);
  for (std::size_t i = 0; i < in.analog.size(); ++i) in.analog[i] = static_cast<std::uint8_t>(i * 7);
  std::array<std::uint8_t, kPadSampleBytes> bytes{};
  encodePadSample(in, bytes);
  PadSample out;
  CHECK(decodePadSample(bytes, out));
  CHECK(out.present && out.type == 2 && out.buttons == 0xA55A && out.analog == in.analog);
  bytes[0] = 2;
  CHECK(!decodePadSample(bytes, out));  // a present flag other than 0 and 1
  bytes[0] = 1;
  bytes[1] = kPadTypeCount;
  CHECK(!decodePadSample(bytes, out));  // a type the game does not have
  bytes.fill(0);
  CHECK(decodePadSample(bytes, out) && !out.present);
  bytes[2] = 1;
  CHECK(!decodePadSample(bytes, out));  // an absent pad that holds buttons
}

void aSetupRecordIsReadFieldByField() {
  std::array<std::uint8_t, kPadSetupBytes> record{};
  for (std::size_t i = 0; i < 40; ++i) record[i] = static_cast<std::uint8_t>(i + 1);
  record[0x40] = 1;
  record[0x44] = 3;
  record[0x45] = 2;
  record[0x4F] = 9;
  record[0x54] = 5;
  record[0x58] = 4;
  const PadSetup setup = padSetupFromRecord(record);
  CHECK(setup.schemes[0][0] == 1 && setup.schemes[4][7] == 40);
  std::array<std::uint8_t, 2 * kPadSetupBytes> block{};
  block[kPadSetupBytes + 0x44] = 7;
  CHECK(!padSetupsFromRecords(std::span<const std::uint8_t>(block).first(kPadSetupBytes)).has_value());  // not two records
  const auto both = padSetupsFromRecords(block);
  CHECK(both && (*both)[0].steeringMode == 0 && (*both)[1].steeringMode == 7);
  CHECK(setup.vibrationOff == 1 && setup.steeringMode == 3 && setup.throttleRow == 2 && setup.brakeUpper == 9 && setup.wheelUpperRow == 5 && setup.wheelLowerRow == 4);
}

void theButtonsThatWentDownAreThisTicksAndNotLastTicks() {
  Pad pad{};
  presentPad(pad, sampleWith(2, 0x0140));
  CHECK(pad.buttons == 0x0140 && pad.lastButtons == 0 && pad.pressedButtons == 0x0140);
  presentPad(pad, sampleWith(2, 0x0140));
  CHECK(pad.lastButtons == 0x0140 && pad.pressedButtons == 0);  // held: not a press
  presentPad(pad, sampleWith(2, 0x0100));
  CHECK(pad.pressedButtons == 0);  // a release is not a press
  presentPad(pad, sampleWith(2, 0x0900));
  CHECK(pad.pressedButtons == 0x0800);
  CHECK(pad.kind == kPresentedKind && pad.connection == kPresentedMode && pad.scheme == 2 && pad.vibrationReady == kPresentedVibration);
}

void aWheelsPositionIsItsFirstTwoBytes() {
  PadSample sample = sampleWith(kWheelType, 0);
  sample.analog[0] = 0x10;
  sample.analog[1] = 0x01;
  Pad pad{};
  presentPad(pad, sample);
  CHECK(pad.wheel == 0x110);
  sample.analog[1] = 0xFF;  // the second byte is the high one, signed
  presentPad(pad, sample);
  CHECK(pad.wheel == 0x10 - 256);
  presentPad(pad, sampleWith(2, 0));
  CHECK(pad.wheel == 0x10 - 256);  // another type does not touch it
}

void aPadThatIsNotThereIsClearedWithMinusOneWords() {
  Pad pad{};
  presentPad(pad, sampleWith(1, 0x1234));
  pad.channelPeak = 77;
  clearPad(pad);
  CHECK(pad.connection == -1 && pad.scheme == 0xFFFFFFFFu && pad.buttons == 0 && pad.channelPeak == 0 && pad.kind == 0);
}

void theVibrationFallsByEightAndWalksItsPattern() {
  const PadData data = dataWithPatterns();
  Pad pad{};
  presentPad(pad, sampleWith(2, 0));
  pad.channelPeak = 20;
  stepPadEnvelope(pad, data, false);
  CHECK(pad.channelPeak == 12);  // no mode: it only falls
  stepPadEnvelope(pad, data, false);
  stepPadEnvelope(pad, data, false);
  CHECK(pad.channelPeak == 0);   // and stops at zero
  pad.channelMode = 1;
  stepPadEnvelope(pad, data, false);  // step 0: 3 ticks at 100, the count is 1
  CHECK(pad.channelPeak == 100 && pad.channelSmall == 1 && pad.channelFirstCount == 1 && pad.channelSecondCount == 0);
  stepPadEnvelope(pad, data, false);
  CHECK(pad.channelPeak == 100);  // 100 - 8 and raised to the step's level again
  stepPadEnvelope(pad, data, false);  // the third tick of the step: it moves on
  CHECK(pad.channelFirstCount == 3 && pad.channelSecondCount == 1 && pad.channelMode == 1);
  stepPadEnvelope(pad, data, false);  // step 1: the count is not reset between steps (the original's), so it is over this step's 2 ticks at once and the next step ends the pattern
  CHECK(pad.channelSecondCount == 2 && pad.channelMode == 0 && pad.channelSmall == 0 && pad.channelPeak == 0);
}

void aLevelOfEightyHexAndOverNeverRaisesThePeak() {
  const PadData data = dataWithPatterns();
  Pad pad{};
  presentPad(pad, sampleWith(2, 0));
  pad.channelMode = 2;
  stepPadEnvelope(pad, data, false);
  CHECK(pad.channelPeak == 0 && pad.channelSmall == 1);  // 0x96 is read as a signed byte, negative: the original's compare
}

void aDigitalPadAndAPlayerWhoTurnedItOffHoldNoLevel() {
  const PadData data = dataWithPatterns();
  Pad digital{};
  presentPad(digital, sampleWith(0, 0));
  digital.channelMode = 1;
  stepPadEnvelope(digital, data, false);
  CHECK(digital.channelPeak == 0 && digital.channelSmall == 0);
  Pad off{};
  presentPad(off, sampleWith(2, 0));
  off.channelMode = 1;
  stepPadEnvelope(off, data, true);
  CHECK(off.channelPeak == 0 && off.channelSmall == 0);
}

void aModeBeyondThePatternsIsRefused() {
  Pad pad{};
  presentPad(pad, sampleWith(2, 0));
  pad.channelMode = 5;
  bool refused = false;
  try {
    stepPadEnvelope(pad, dataWithPatterns(), false);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

// A digital setup: input 5 (the button 0x4000) is the throttle, input 6 (0x8000) the brake.
PadSetup digitalSetup() {
  PadSetup setup{};
  setup.schemes[0] = {0, 5, 6, 0, 0, 0, 0, 0};
  return setup;
}

void theDriverMakesThePadWordAndTheThrottleFlags() {
  auto state = std::make_unique<SimState>();
  const PadData data = dataWithPatterns();
  PadSetups setups{digitalSetup(), digitalSetup()};
  PadSamples samples;
  samples[0] = sampleWith(0, 0x4000);
  stepPadDriver(*state, data, setups, samples);
  CHECK(state->words.padWord[0] != 0 && state->words.livePad[0] == state->words.padWord[0]);
  CHECK(state->pads[1].connection == -1 && state->words.padWord[1] == 0);  // the second player has no pad: nothing is made for it
  CHECK(state->race.throttleHeld[0] == 1 && state->race.throttlePressed[0] == 1);  // the throttle went down this tick
  stepPadDriver(*state, data, setups, samples);
  CHECK(state->race.throttleHeld[0] == 1 && state->race.throttlePressed[0] == 0);   // held: no new press
  samples[0] = sampleWith(0, 0);
  stepPadDriver(*state, data, setups, samples);
  CHECK(state->race.throttleHeld[0] == 0 && state->words.padWord[0] == 0);
}

void heldPadsLeaveTheLivePadWordAlone() {
  auto state = std::make_unique<SimState>();
  const PadData data = dataWithPatterns();
  PadSetups setups{digitalSetup(), digitalSetup()};
  PadSamples samples;
  samples[0] = sampleWith(0, 0x4000);
  state->race.padsHeld = 1;
  stepPadDriver(*state, data, setups, samples);
  CHECK(state->words.padWord[0] != 0 && state->words.livePad[0] == 0);
}

void withNoTableOfSoundsARequestIsNoVoice() {
  auto state = std::make_unique<SimState>();
  auto data = std::make_unique<SimData>();
  data->course.ring = 100;
  data->atanTable.assign(16384, 0.0f);
  data->course.nodes.resize(1);
  data->course.segments.resize(1);
  data->course.lanes.resize(1);
  data->course.flags.resize(1);
  Events events;
  CHECK(!data->sound.hasTable());
  const SimState before = *state;
  BoundTree tree(*state, *data, events);
  tree.requestSound(0x1F47);  // an id of the table of sounds: with a table this asks the channel to restart; with none it must neither fail nor change anything
  tree.requestSound(0x10E);   // a sound below it: with a table a voice starts
  CHECK(sameBytes(*state, before) && events.sound.empty());
  // The run has sound when its data says so, not when it has entries: the demo's loader table has groups and zero entries, an image's has entries and no groups (K4 Q2, D624).
  data->sound.entries.resize(16);
  CHECK(!data->sound.hasTable());
  data->sound.entries.clear();
  data->sound.groups.assign(3, SoundGroup{});
  data->sound.enabled = true;
  CHECK(data->sound.hasTable());
  data->sound.entries.resize(16);
  CHECK(data->sound.hasTable());
  // The request restarts the announcer's slot, which the game's set-up of the streams opens (a slot that is not open ignores a restart: a zero state has none); a state of the run has it open.
  for (StreamSlot& slot : state->sound.streams.slots) slot.open = 1;   // the fixture: what the restart asks of a slot is that it is open
  BoundTree withTable(*state, *data, events);
  withTable.requestSound(0x1F47);
  CHECK(!events.sound.empty());  // the same request, with the table: the channel is asked to restart
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPadDriverUnit() {
  aSampleRoundTripsAndABadOneIsRefused();
  aSetupRecordIsReadFieldByField();
  theButtonsThatWentDownAreThisTicksAndNotLastTicks();
  aWheelsPositionIsItsFirstTwoBytes();
  aPadThatIsNotThereIsClearedWithMinusOneWords();
  theVibrationFallsByEightAndWalksItsPattern();
  aLevelOfEightyHexAndOverNeverRaisesThePeak();
  aDigitalPadAndAPlayerWhoTurnedItOffHoldNoLevel();
  aModeBeyondThePatternsIsRefused();
  theDriverMakesThePadWordAndTheThrottleFlags();
  heldPadsLeaveTheLivePadWordAlone();
  withNoTableOfSoundsARequestIsNoVoice();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

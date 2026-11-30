// The sound flush (src/sim/sound_flush.h, sound_flush_stage.h; docs/behaviour/fields-sound.md 15 to 17): what it hands out by meaning, the order of the events, how the levels,
// the reverb depth and the ramps move, how a voice that the mixer no longer plays is let go, and how the mixer's report comes in. The generated 0x294F08 is v0_sound_flush's.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "assets/sound/sound_envelope.h"
#include "check.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/sound_flush.h"
#include "sim/sound_flush_stage.h"
#include "sim/sound_flush_step.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

struct Run {
  std::unique_ptr<SimState> state = std::make_unique<SimState>();
  SoundData data;
  SoundReport report;
  std::vector<SoundEvent> events;

  Run() {
    for (SoundVoice& v : state->sound.voices) v.slot = kVoiceSlotFree;
  }
  void flush() {
    events.clear();
    StateSoundTables tables(state->sound, data);
    flushSound(tables, report, [](std::uint32_t) { return std::uint16_t{0x4000}; }, [&](const SoundEvent& e) { events.push_back(e); });
  }
  template <class T>
  std::vector<T> of() const {
    std::vector<T> out;
    for (const SoundEvent& e : events)
      if (const T* p = std::get_if<T>(&e)) out.push_back(*p);
    return out;
  }
};

void armVoice(Run& run, std::int32_t voice) {
  SoundVoice& v = run.state->sound.voices[static_cast<std::size_t>(voice)];
  v.updateBits = 0x600E3;
  v.pitch = 0x3B44;
  v.baseNote = 0x3D00;
  v.sample = {3, 7};
  v.envelope = kamata::assets::decodeEnvelopeWords(0x80FF, 0x5FC9);
  v.key = kKeyOn;
  v.slot = kVoiceSlotUsed;
  v.panMode = 1;
  v.targetLeft = v.givenLeft = 0x1000;
  v.targetRight = v.givenRight = 0x800;
  v.flag = 1;
  run.state->sound.voiceStates[static_cast<std::size_t>(voice)].word = kStatusOn;
}

void testStart() {
  Run run;
  armVoice(run, 25);
  run.flush();
  const kamata::core::SampleRef sevenOfThree{3, 7};
  const VoiceFields allFields{true, true, true, true, true, true, true}, levelsOnly{true, true, false, false, false, false, false};
  const auto changes = run.of<VoiceChange>();
  const auto keys = run.of<VoiceKey>();
  CHECK(changes.size() == 1 && changes[0].voice == 25 && changes[0].fields == allFields);
  CHECK(changes[0].note == 0x3B44 && changes[0].baseNote == 0x3D00 && changes[0].sample == sevenOfThree && changes[0].envelope == kamata::assets::decodeEnvelopeWords(0x80FF, 0x5FC9));
  CHECK(keys.size() == 1 && keys[0].voice == 25 && keys[0].on);
  const SoundVoice& v = run.state->sound.voices[25];
  CHECK(v.key == 0 && v.updateBits == 0 && v.slot == 0);                              // consumed
  const VoiceStateWord& status = run.state->sound.voiceStates[25];
  CHECK(status.word == kStatusOn && status.age == 1);                                  // the flush set it and aged it once
  // the key is not sent again, and the levels are (a voice in use sends its levels every tick: the slot is 1 again after the follow)
  run.state->sound.voices[25].slot = kVoiceSlotUsed;
  run.report.voices[25] = kReportOn;
  run.flush();
  CHECK(run.of<VoiceKey>().empty() && run.of<VoiceChange>().size() == 1 && run.of<VoiceChange>()[0].fields == levelsOnly);
  CHECK(run.state->sound.voiceStates[25].word == kStatusOn && run.state->sound.voiceStates[25].age == 2);
  run.flush();  // age 2: from now the mixer's byte is the word
  CHECK(run.state->sound.voiceStates[25].word == kReportOn);
  run.report.voices[25] = kReportOn | kReportKeyDisagrees;
  run.flush();
  CHECK(run.state->sound.voiceStates[25].word == 3);
}

void testReleaseAndOrder() {
  Run run;
  armVoice(run, 2);
  armVoice(run, 5);
  armVoice(run, 30);
  run.state->sound.voices[5].key = kKeyOff;  // released: its fields are not sent
  run.state->sound.voices[2].key = kKeyOff;
  run.state->sound.voices[2].updateBits = 0;
  run.flush();
  // half 0: fields of voice 2 are none (no bits), of voice 5 none (a release); keys off 2 and 5 in order; half 1: the fields of voice 30, then its key on
  CHECK(run.events.size() == 4);
  CHECK(std::holds_alternative<VoiceKey>(run.events[0]) && std::get<VoiceKey>(run.events[0]).voice == 2 && !std::get<VoiceKey>(run.events[0]).on);
  CHECK(std::get<VoiceKey>(run.events[1]).voice == 5);
  CHECK(std::holds_alternative<VoiceChange>(run.events[2]) && std::get<VoiceChange>(run.events[2]).voice == 30);
  CHECK(std::get<VoiceKey>(run.events[3]).voice == 30 && std::get<VoiceKey>(run.events[3]).on);
  CHECK(run.state->sound.voiceStates[2].word == kStatusEnded && run.state->sound.voiceStates[2].age == 1);
}

void testReverb() {
  Run run;
  SoundReverb& reverb = run.state->sound.reverbs[1];
  reverb.flags = 1;
  reverb.mode = 3;
  reverb.delay = 0x1D;
  reverb.feedback = 0x40;
  reverb.depthLeft = 0;
  reverb.targetLeft = 0x5000;
  reverb.depthRight = 0x100;
  reverb.targetRight = 0x100;
  reverb.voicesOn = (1u << 3) | (1u << 4);
  reverb.voicesOff = (1u << 4) | (1u << 5);
  run.flush();
  const auto modes = run.of<ReverbMode>();
  CHECK(modes.size() == 1 && modes[0].half == 1 && modes[0].mode == 3 && modes[0].delay == 0x1D && modes[0].feedback == 0x40);
  const auto depths = run.of<ReverbDepth>();
  CHECK(depths.size() == 1 && depths[0].left == 0x2000 && depths[0].right == 0x100);  // at most 0x2000 a tick; the right is on target but the left changed
  const auto reverbs = run.of<VoiceReverb>();
  CHECK(reverbs.size() == 3 && reverbs[0].voice == 24 + 5 && !reverbs[0].on && reverbs[1].voice == 27 && reverbs[1].on && reverbs[2].voice == 28 && reverbs[2].on);
  CHECK(reverb.flags == 0 && reverb.voicesOn == 0 && reverb.voicesOff == 0);
  run.flush();
  CHECK(run.of<ReverbDepth>().size() == 1 && run.of<ReverbDepth>()[0].left == 0x4000);  // the left is still short of its target: the change bit is raised again
  run.state->sound.reverbs[1].depthLeft = 0x5000;
  run.flush();
  CHECK(run.of<ReverbDepth>().empty() && run.of<ReverbMode>().empty());
  CHECK(steppedDepth(0, -0x9000) == -0x2000 && steppedDepth(5, 5) == 5);
}

void testMasterVolume() {
  Run run;
  run.state->sound.common = {0x1003, 0x3FFF, 0x3FFF};
  run.flush();
  const auto volumes = run.of<MasterVolume>();
  CHECK(volumes.size() == 2 && volumes[0].half == 0 && volumes[1].half == 1 && volumes[1].left == 0x3FFF && volumes[1].fields == 0x1003);
  CHECK(run.state->sound.common.fields == 0);  // cleared after the second half's
  run.state->sound.common.fields = 0x10;
  bool refused = false;
  try {
    run.flush();
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

void testLevelsFollow() {
  CHECK(followedVolume(0, 0x6000, 0, false) == 0x1FFF);       // at most 0x1FFF a tick
  CHECK(followedVolume(0x1000, 0x0800, 0, false) == 0x0800);
  CHECK(followedVolume(0x5000, 0x6000, 0, true) == 0x5000 - 0x1FFF);  // muted: toward zero
  CHECK(followedVolume(0, 0x4000, 44000, false) == 0x1FFF && followedVolume(0x1000, 0x4000, 44000, false) == 0x1000 + 0x1000);  // over 22000: the target halved
  CHECK(followedLevel(0xFFF0, 0x0010, false) == 0x0010 && followedLevel(0x0100, 0x7000, true) == 0x0100 - 0x0100);
  const GivenLevels pair = followedGivenLevels({0, 0x0100}, {0x7000, 0x0010}, false);
  CHECK(pair.left == 0x1FFF && pair.right == 0x0010);
  Run run;
  armVoice(run, 3);
  SoundVoice& v = run.state->sound.voices[3];
  v.panMode = 1;
  v.givenLeft = 0;
  v.targetLeft = 0x3000;
  v.givenRight = 0;
  v.targetRight = 0;
  run.flush();
  CHECK(run.state->sound.voices[3].givenLeft == 0x1FFF);
}

void testRamps() {
  SoundRamp ramp{};
  ramp.active = 1;
  ramp.current = 100;
  ramp.step = 25;
  ramp.counter = 3;
  ramp.target = 200;
  stepRamp(ramp);
  CHECK(ramp.current == 125 && ramp.counter == 2 && ramp.active == 1);
  stepRamp(ramp);
  stepRamp(ramp);
  CHECK(ramp.active == 0 && ramp.current == 200);  // the end: the target exactly
  SoundRamp idle{};
  idle.step = 5;
  stepRamp(idle);
  CHECK(idle.current == 0);
  Run run;
  run.state->sound.ramps[15].active = 1;
  run.state->sound.ramps[15].counter = 5;
  run.state->sound.ramps[15].step = 2;
  run.flush();
  CHECK(run.state->sound.ramps[15].current == 2 && run.state->sound.ramps[15].counter == 4);  // the 16th ramp is stepped too
}

void testEnd() {
  CHECK(voiceEndStep(false, 0, false, false, 0, 0).silentTicks == 1);
  CHECK(voiceEndStep(false, 0, true, true, 0, 5).silentTicks == 0);       // its owner plays: not counted
  CHECK(voiceEndStep(false, 0, true, false, 0, 5).silentTicks == 6);
  CHECK(voiceEndStep(false, 1, true, true, 1, 5).silentTicks == 0);       // on: reset
  CHECK(voiceEndStep(false, 3, true, true, 1, 5).silentTicks == 6);       // on and ended, a flag 1 voice: counted
  CHECK(voiceEndStep(false, 3, true, true, 0, 5).silentTicks == 0);
  CHECK(voiceEndStep(true, 0, false, false, 0, 5).silentTicks == 0);      // locked
  const VoiceEnd late = voiceEndStep(false, 3, false, false, 1, kSilentTicksLimit);
  CHECK(late.release && late.keyOff && late.silentTicks == 0);
  const VoiceEnd lateSilent = voiceEndStep(false, 0, false, false, 0, kSilentTicksLimit);
  CHECK(lateSilent.release && !lateSilent.keyOff);

  // a voice the mixer reports silent, with no owner, is let go after 17 flushes, and its slot is free
  Run run;
  SoundVoice& v = run.state->sound.voices[10];
  v.slot = 0;
  v.owner = 0;
  for (int i = 0; i < 16; ++i) {
    run.flush();
    CHECK(run.state->sound.voices[10].slot == 0 && run.state->sound.voices[10].silentTicks == static_cast<std::uint32_t>(i) + 1);
  }
  run.flush();
  CHECK(run.state->sound.voices[10].slot == kVoiceSlotFree && run.state->sound.voices[10].silentTicks == 0);

  // its owner, which holds it, lets go: the playing bit and the holding bit are cleared; a handle that holds another voice is left alone
  Run owned;
  SoundVoice& w = owned.state->sound.voices[4];
  w.slot = 0;
  w.owner = 5;  // the handle of voice 4 (reference = voice + 1)
  owned.state->sound.handles[4].word = kHandleHolds | (4u << kHandleVoiceShift);
  for (int i = 0; i < 17; ++i) owned.flush();
  CHECK(owned.state->sound.voices[4].slot == kVoiceSlotFree && owned.state->sound.voices[4].owner == 0 && (owned.state->sound.handles[4].word & kHandleHolds) == 0);
}

void testRefusals() {
  Run run;
  armVoice(run, 3);
  run.state->sound.voices[3].updateBits = 1u << 4;  // the pitch bit: no field of the flush's
  bool refused = false;
  try {
    run.flush();
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  Run reverb;
  reverb.state->sound.reverbs[0].voicesOn = 1u << 24;  // beyond its half
  refused = false;
  try {
    reverb.flush();
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  Run bad;
  bad.report.voices[9] = kReportMax + 1;
  refused = false;
  try {
    bad.flush();
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
}

void testDriverOffAndNoTable() {
  Run run;
  armVoice(run, 1);
  run.state->sound.globals.driverOff = 1;
  run.flush();
  CHECK(run.events.empty() && run.state->sound.voices[1].key == kKeyOn);
  Events events;
  const auto simData = std::make_unique<SimData>();
  stepSoundFlush(*run.state, *simData, run.report, events);  // no table of sounds: nothing runs
  CHECK(events.sound.empty() && run.state->sound.voices[1].key == kKeyOn);
}

}  // namespace

int main() {
  testStart();
  testReleaseAndOrder();
  testReverb();
  testMasterVolume();
  testLevelsFollow();
  testRamps();
  testEnd();
  testRefusals();
  testDriverOffAndNoTable();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("sound flush: all checks passed\n");
  return 0;
}

#include "host/demo_race.h"
#include "core/race_mode.h"

#include "host/controller_sample.h"
#include "host/default_race.h"
#include "load/race_selection.h"

namespace kamata::host {

// What is here and where it comes from (flow.md 5.3, demo-selector.md 3, D544, D810). Code constants of the demo's script: the mode (8) and direction 0. The group, the sub and the sound ramp word are the selector's
// pick (`sim::DemoSelector`), the cars' entries and specifications are read from the executable by the loader's mode-8 path (`load::specification_load`); the cars' count is the class count of the group's class table (`load::DiscGame::demoCars`), and the saved seed and
// the frame word are the plan's rules ([measured] on the oracle's four demos, each labelled in demo_plan.h). The library's random state is a stand-in the flow's stream replaces.
RaceStart demoRaceStart(const DemoPlan& plan) {
  RaceStart start;
  load::RaceSelection& s = start.selection;   // the hub's words after the demo script's menu: all zero but these
  s.mode = core::RaceMode::Demo;
  s.group = plan.pick.group;
  s.courseSub = plan.pick.sub;
  s.carCount = plan.cars;
  s.computerCars = plan.cars;
  s.classWord = plan.classWord;   // 1: the music player's preview (its class table and its clock)

  sim::RaceConfig& c = start.config;
  c.mode = core::RaceMode::Demo;
  c.surfaceWord = static_cast<std::uint32_t>(plan.pick.group);   // the same word as the loader's group (D502)
  c.courseSub = plan.pick.sub;                                    // and the same word as its sub
  c.carCount = plan.cars;
  c.classWord = plan.classWord;
  c.trackChoice = plan.pick.ramp;
  c.libraryRandom = 1;   // replaced by the flow's stream at the demo's first tick
  start.seed = plan.seed;
  start.frameWordStart = plan.frameWord;
  return start;
}

sim::TickInput demoTickInput(std::uint32_t tick, std::uint32_t firstFrameWord) {
  sim::TickInput input;
  input.pads = idlePadSamples();
  input.frameWord = firstFrameWord + tick;
  return input;
}

core::Outcome<bool> stepHeardDemo(RaceSession& session, RaceSound* sound, std::uint32_t tick, std::uint32_t firstFrameWord, bool start) {
  sim::TickInput input = demoTickInput(tick, firstFrameWord);
  const SoundReadBack readBack = sound != nullptr ? sound->readBack() : SoundReadBack{};
  input.soundReport = readBack.report;
  input.streamProgress = readBack.progress;
  auto stepped = session.stepDemo(input, start);
  if (stepped.ok() && sound != nullptr) sound->step(session.events());
  return stepped;
}

sim::PadSetups demoPadSetups() { return defaultPadSetups(); }

}  // namespace kamata::host

#pragma once
// The callees and views of the race's rules and mode machine over the state, shared by the two handlers that run them: the race's frame handler (race_step.cpp, 0x212748) and the replay's
// tick handler (replay_step.cpp, 0x216620). Both call the one mode machine (0x212118) and the rules over the same hub, so they take the same bindings. Not a public interface:
// only those two files include it.
#include <cstdint>

#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/events.h"
#include "sim/pause_choice.h"
#include "sim/race_flow_stage.h"
#include "sim/race_music_stage.h"
#include "sim/race_setup.h"
#include "sim/race_mode_rules.h"
#include "sim/random.h"
#include "sim/rules_view.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/sound_start_stage.h"
#include "sim/start_countdown_sound.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim::race_step_detail {

using bound::fail;

inline constexpr std::int32_t kExtensionGroup = 7, kExtensionVolume = 48000, kExtensionPan = 0x20, kExtensionFlag = 1;   // the sound group and arguments of the time extension's voice

// The callees of the rules over the state: the draw of the game's first stream, a voice request and the clutches through the bound tree, a player's car.
class RulesBinding final {
 public:
  RulesBinding(SimState& state, const SimData& data, Events& events) : state_(state), data_(data), tree_(state, data, events) {}

  std::uint32_t draw() {
    const RandomStep step = nextRandom(state_.words.randomFirst);
    state_.words.randomFirst = step.state;
    return step.value;
  }
  void requestSound(std::int32_t id) { tree_.requestSound(id); }
  // The checkpoint race's time extension's voice (0x2149E0's end: 0x2963F0(7, -1, 48000, 0x20, 1, 0, 0), group 7, pan 0x20). A run with no table of sounds starts none.
  void startExtensionVoice() {
    if (!data_.sound.hasTable()) return;
    StateSoundTables tables(state_.sound, data_.sound);
    LibraryRandomView random(state_.libraryRandom);
    startSound(tables, kExtensionGroup, kNoGivenPitch, kExtensionVolume, kExtensionPan, kExtensionFlag, HandleRef{0}, 0, random, tables.panTable());
  }
  void carsSoundTheirMarks() { state_.sound.carSound.marksEverywhere = 1; }
  void engageClutches() {
    if (!engageAllClutches(state_.race, [this](std::uint32_t ref) -> Car& { return bound::poolCar(state_, ref); })) fail("the rules", "the count of cars is beyond the list of the hub");
  }
  std::uint16_t padWordOf(std::int32_t index) { return tree_.playerPadWord(static_cast<std::uint32_t>(index)); }
  void setExitCode(std::int32_t code) { state_.end.exitCode = code; }
  Car& playerCar(std::int32_t index) {
    if (index < 0 || static_cast<std::size_t>(index) >= std::size(state_.race.playerList)) fail("the rules", "a player beyond the hub's list");
    return bound::poolCar(state_, static_cast<std::uint32_t>(state_.race.playerList[static_cast<std::size_t>(index)]));
  }

 private:
  SimState& state_;
  const SimData& data_;
  BoundTree tree_;
};
static_assert(RulesCallees<RulesBinding>);

inline RulesView viewOf(const SimState& state, const SimData& data) {
  const CourseView course(data.course);
  if (course.ring() <= 0 || course.count() <= 0) fail("rules", "a course with no nodes or no key ring");
  return {data.rules, {course.ring(), course.count(), state.race.reverse != 0, data.startGrid.gates}, data.constants.rules.lapClockStep, data.constants.timeStep};
}

// What the mode machine asks of the music this tick (0x212118's calls), read from the state before the machine counts: a run with no table of sounds has no music.
inline void stepRaceMusic(SimState& state, const SimData& data, Events& events) {
  if (!data.sound.hasTable()) return;
  StateSoundTables tables(state.sound, data.sound);
  applyRaceMusic(tables, data.sound.rampLevels, data.sound.streams, state.race, raceMusicCalls(state.race, state.end), tables.panTable(),
                 [&events](const SoundEvent& event) { events.sound.push_back(event); });
}

// The pause menu's music in a paused tick (`0x212748`, docs/behaviour/race-flow.md 1; the menu's own sound is the host's), decided here from `Race::musicPause` (0x1DC0B78) and the game mode. Case 16 (`SoundPage`,
// every tick the menu is on its sound page): while `musicPause` is 0, it becomes 2 when the game mode is below 2 (nothing was playing) and otherwise the music is stopped, `0x2A13A0`, and it becomes 1. The resume (code 0) when
// `musicPause` is not 0 writes the race's track `0x1DC0B74` from the menu's music word `0x1DC0040` (carried by the resume; a resume with no word leaves the track) and, when the music was stopped (`musicPause` 1) with a
// track, starts its stream again, `0x2A1118(track + 6, 0)` (not paused: the race's own start asks for it paused). The pause byte of a replay carries the choice and the word, so a replay reproduces it.
inline void stepPauseMusic(SimState& state, const SimData& data, Events& events, const PauseInput& input) {
  Race& race = state.race;
  bool stops = false, restarts = false;
  if (input.choice() == PauseChoice::SoundPage && race.musicPause == 0) {
    stops = race.gameMode >= 2;
    race.musicPause = stops ? 1 : 2;
  } else if (input.choice() == PauseChoice::Resume && race.musicPause != 0) {
    if (input.musicWord()) race.trackChoice = *input.musicWord();
    restarts = race.musicPause == 1 && race.trackChoice >= 0;
  }
  if (!data.sound.hasTable() || (!stops && !restarts)) return;
  StateSoundTables tables(state.sound, data.sound);
  const auto sink = [&events](const SoundEvent& event) { events.sound.push_back(event); };
  if (stops) stopMusicStream(tables, sink);
  else restartMusic(tables, data.sound.streams, trackMusicId(race.trackChoice), false, tables.panTable(), sink);
}

}  // namespace kamata::sim::race_step_detail

// `sim::setup`: the order of 0x213D58 over a state and the data (docs/behaviour/setup-and-seed.md 5, 6, 7 and 9.5).
#include "sim/setup.h"

#include <algorithm>
#include <cstddef>
#include <string>
#include <tuple>
#include <vector>

#include "core/race_mode.h"
#include "sim/bound_tree.h"
#include "sim/car_creation.h"
#include "sim/car_placement.h"
#include "sim/cars_by_ref.h"
#include "sim/computer_plan.h"
#include "sim/demo_sound_stage.h"
#include "sim/events.h"
#include "sim/line_up.h"
#include "sim/node_state.h"
#include "sim/race_setup.h"
#include "sim/random.h"
#include "sim/segment_locate.h"
#include "sim/sim_fault.h"
#include "sim/race_music_ids.h"
#include "sim/race_music_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_state_open.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_stream_init.h"
#include "sim/car_sound_handles.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

namespace {

[[noreturn]] void refuse(const std::string& why) { throw SimFault("set-up: " + why); }

// The three functions of the tree the placement calls (car_placement.h), over the bound tree and the course.
class PlacementCallees {
 public:
  PlacementCallees(BoundTree& tree, const SimState& state, const SimData& data) : tree_(tree), state_(state), data_(data), course_(data.course) {}

  float heightAt(const core::Vec4& position, std::int32_t node) { return tree_.lookUpHeight(position, node); }
  std::int32_t locate(const core::Vec4& point, std::int32_t node, std::int32_t limit) {
    return walkToSegment(point.x, point.z, node, limit, course_.count(), data_.constants.locate, [this](std::int32_t at) { return course_.searchNode(at); });
  }
  void slopeFrames(Car& car) { tree_.slopeFrames(poolCarRef(static_cast<std::size_t>(&car - state_.cars.data()))); }

 private:
  BoundTree& tree_;
  const SimState& state_;
  const SimData& data_;
  CourseView course_;
};

static_assert(std::tuple_size_v<decltype(SimState::cars)> == std::tuple_size_v<decltype(SimData::carBodies)>, "a body for each car of the pool");

// Everything the steps of the set-up share: the state being built, the data and configuration, and the tree and the placement that the creation binds to.
struct Setup {
  SimState& state;
  const SimData& data;
  const RaceConfig& config;
  BoundTree& tree;
  PlacementCallees callees;
  CourseView course;

  Car& carOfRef(std::uint32_t ref, const char* list) {
    if (ref == 0 || ref > state.cars.size()) refuse(std::string("the ") + list + " names a car outside the pool");
    return state.cars[ref - 1];
  }

  // The car of the list entry `ref` that is the car number `index`, and its body. The data keeps a body for each number and the state a car for each pool slot, and
  // they are the same car only when the lists name the cars in pool order (`lineUp` does): the set-up refuses a list that does not.
  Car& carOfNumber(std::uint32_t ref, std::int32_t index, const char* list, const CarBody*& body) {
    Car& car = carOfRef(ref, list);
    if (poolIndexOfRef(ref) != static_cast<std::size_t>(index)) refuse(std::string("the ") + list + " names a car out of pool order");
    body = &data.carBodies[static_cast<std::size_t>(index)];
    return car;
  }

  // 0x219C18 for the car and the slot, with the placement of the start line and the callees above.
  bool place(Car& car, const CarBody& body, std::int32_t slot) {
    const PlacementWorld world{course.count(), state.race.reverse != 0, state.race.startNode};
    return placeCar(
        car, body, slot, data.startGrid, world, kGamePlacementConstants, [this](std::int32_t node) { return course.start(node); },
        [this](std::int32_t node) { return course.lengthWord(node); }, callees);
  }
  std::uint32_t nodeBits(std::int32_t node) { return nodeBitsFromFlags(state.race.courseSub, course.flagWord(node)); }
};

// The race record as the hub and the world record hold it after the loader and the first steps of 0x213D58: the words the menu and the loader store, and the
// ones the set-up stores from them (the slipstream strength, the time limit, the mode word of the world, the start line's first node), then the line-up.
void startRace(SimState& state, const SimData& data, const RaceConfig& config) {
  Race& race = state.race;
  race.raceMode = core::word(config.mode);
  race.reverse = config.reverse;
  race.surfaceWord = config.surfaceWord;
  race.courseSub = config.courseSub;
  race.startNode = data.startGrid.firstWord;
  race.lapThreshold = config.lapThreshold;
  race.carCount = config.carCount;
  race.rampWord = config.rampWord;
  race.rubberBandSwitch = config.rubberBandSwitch;
  race.checkpointRace = config.checkpointRace;
  race.trackChoice = config.trackChoice;
  race.slipstreamStrength = slipstreamStrengthFor(config.mode, config.difficulty, data.constants.slipstreamFirst, data.constants.slipstreamSecond, data.constants.slipstreamOther);
  race.timeLimit = raceTimeLimit(config.mode, config.classWord, data.timeLimitMinutes);
  race.bonusIndex = raceTimeFromTable(config.mode, config.classWord) ? 1 : 0;   // 0x213D58 counts it up after taking the table's first byte
  state.libraryRandom = config.libraryRandom;
  startWorldRecord(race, config.mode);
  race.timeShown = raceClockMilliseconds(race.timeLimit, data.constants.timeStep);  // 0x214700, stored at world +0x8E8
  race.bestLap = config.bestLap;
  for (std::size_t k = 0; k < std::size(race.bestLapSections); ++k) race.bestLapSections[k] = race.bestLapSectionsBefore[k] = config.bestSections[k];  // 0x27FCD8, then the copy
  if (!lineUp(race, {config.mode, config.classWord, data.classCount})) refuse("the line-up does not fit the lists of the hub");
}

// The streams (0x211A68, 0x211A88, 0x211AA0): the first from the seed, the second from the race's two words or, in the demo, from a draw of the first.
void seedStreams(GlobalWords& words, const RaceConfig& config, std::uint16_t seed) {
  words.savedSeed = seed;
  words.randomFirst = seed;
  if (config.mode == core::RaceMode::Demo) {
    const RandomStep draw = nextRandom(words.randomFirst);
    words.randomFirst = draw.state;
    seedSecondStream(words, draw.value);
  } else {
    seedSecondStream(words, secondStreamSeed(config.surfaceWord, config.classWord));
  }
}

// The players' status table as the loader leaves it (0x22C298 ends the list at every record, 0x22C730's registration of each car's model stores the car's model number, its `carClass`, as the index of
// the car's record): the index is the lamp class (the lamps' place, the pop-up lamps' ceiling, the trails' channel) and ends the list of slots 0x2289F8 steps (D1090). [observed] In the oracle's demo
// snapshots the ten records' indices are the ten cars' classes in order, and -1 after them.
void registerStatusIndices(SimState& state, const SimData& data) {
  for (PlayerStatus& status : state.status) status.index = -1;
  for (std::int32_t i = 0; i < state.race.carCount && static_cast<std::size_t>(i) < state.cars.size(); ++i) {
    const CarBody& body = data.carBodies[static_cast<std::size_t>(i)];
    if (body.player >= state.status.size() || body.carClass > 127) refuse("a car's record or class does not fit the players' status table");
    state.status[body.player].index = static_cast<std::int8_t>(body.carClass);
  }
}

// What the first tree tick finds in the players' second records (D448): the flag of player 0 that the sound's race init sets (0x29B858) and player 1's cleared (0x216408,
// 0x29A4A0); the nodes are the stale word the oracle shows before the first tree call (0), which cannot start a burst (the intro's speeds are far under the spark limit).
void startListeners(SimState& state) {
  for (PlayerSecondRecord& second : state.playerSeconds) second.restart = 0xFF;  // nothing noted for the cars' sound (it clears the marker to this after it reads it)
  state.playerSeconds[0].listenerSet = 1;
  state.playerSeconds[1].listenerSet = 0;  // and both nodes stay 0, from the zeroed state
}

// What the cars' sound's own start leaves for its first tick (the sound's race init, 0x29B858: assumed from the recordings' first call): no engine has sounded, and the handles
// of the cars' voices have their places. The cars that sound and their model and class bytes, and the row of the table of ranges, are what the loader left (0x217528, D690).
void startCarSound(SoundState& sound, const SoundData& data) {
  for (auto& listener : sound.engineVoices)
    for (EngineVoiceSlots& slots : listener) slots.set = -1;
  for (CarEffectVoices& voices : sound.carEffects.cars) voices.markNode = voices.markDelay = -1;
  for (PassingVoice& place : sound.carEffects.passing) place.car = -1;
  bindCarHandles(sound.engineVoices, sound.carEffects);
  for (std::size_t car = 0; car < sound.carRecords.size(); ++car) {
    sound.carRecords[car].active = data.carSounds[car].active;
    sound.carRecords[car].model = data.carSounds[car].model;
    sound.carRecords[car].carClass = data.carSounds[car].carClass;
  }
  sound.course.rangeSelector = data.rangeSelector;
}

// The sound the race starts with, for a run that has any (a table of sounds): the groups the sound loader made (0x295490, run by 0x2998D0 during the load) are in the table the
// update tree reads, which is zero where no bank made a group, and no voice is in use (the stop-all `0x2965D8`, `openStreams`, frees them: slot -1, as the driver's start leaves them). The voices the original has running at its
// first tick (the engines, the ambience) are the cars' sound code's to start (K4 Q3); the streamed slots are opened by `openStreams`.
void startSound(SimState& state, const SimData& data) {
  if (!data.sound.hasTable()) return;
  openSoundState(state.sound, data.sound);   // the groups, the stereo word, the ramps and the streams (sound_state_open.h), then the cars'
  startCarSound(state.sound, data.sound);
}

// The race's music, the end of 0x213D58 in the modes below the demo's: the music is stopped and the stream of the course starts paused; the flow (race_music_stage.h) tells it to go.
// The id is the course group's word twice, the direction's word and 0x18 (the original reads the hub's words, which are `config`'s).
void startRaceMusic(SimState& state, const SimData& data, const RaceConfig& config, Events& events) {
  const std::int32_t course = raceMusicIds(config).course;
  if (!data.sound.hasTable() || course == 0) return;
  StateSoundTables tables(state.sound, data.sound);
  const auto sink = [&events](const SoundEvent& event) { events.sound.push_back(event); };
  restartMusic(tables, data.sound.streams, course, true, tables.panTable(), sink);
}

// The demo's music, 0x218FA8's after 0x213D58 (demo_sound_stage.h): the title's demo starts the selector's track, tells it to go and raises the ramps 2 and 1.
void startDemoMusic(SimState& state, const SimData& data, const RaceConfig& config, Events& events) {
  if (!data.sound.hasTable()) return;
  StateSoundTables tables(state.sound, data.sound);
  const auto sink = [&events](const SoundEvent& event) { events.sound.push_back(event); };
  startDemoSound(tables, data.sound.rampLevels, data.sound.streams, config, tables.panTable(), sink);
}

// The players' cars (0x219FF8), slot 14 + i - players.
void createPlayers(Setup& s) {
  const Race& race = s.state.race;
  for (std::int32_t i = 0; i < race.playerCount; ++i) {
    const auto at = static_cast<std::size_t>(i);
    const CarBody* body = nullptr;
    Car& car = s.carOfNumber(race.playerList[at], i, "list of players", body);
    if (body->player != static_cast<std::uint32_t>(i) || body->spec != specRef(kClassSpecCount + at)) refuse("the body of a player's car is not the one the loader made for it");
    RandomStream stream{s.state.words.randomFirst, s.data.constants.streamDrawDivisor};
    const CarOrder order{i, kGridSlots - race.playerCount + i};
    const bool built = createPlayerCar(
        car, order, *body, s.data.carModels[at], stream,
        [&s](Car& placed, const CarBody& placing, std::int32_t slot) { return s.place(placed, placing, slot); }, [&s](std::int32_t node) { return s.nodeBits(node); });
    s.state.words.randomFirst = stream.state;
    if (!built) refuse("a player's car cannot be placed on the course");
  }
}

// The computer-driven cars (0x21A150) by the mode's plan.
void createComputers(Setup& s) {
  const Race& race = s.state.race;
  const CreationConstants& creation = s.data.constants.creation;
  GlobalWords& words = s.state.words;
  const ComputerPlan plan = planComputers(s.config.mode, s.config.classWord, race.playerCount, race.computerCount, [&words] {
    const RandomStep step = nextRandom(words.randomFirst);
    words.randomFirst = step.state;
    return step.value;
  });
  if (plan.count == 0 && race.computerCount > 0) refuse("the plan of the computer-driven cars does not fit the lists of the hub");
  for (std::int32_t i = 0; i < plan.count; ++i) {
    const auto at = static_cast<std::size_t>(i);
    const auto index = static_cast<std::size_t>(race.playerCount + i);
    if (index >= s.state.cars.size()) refuse("more cars than the pool holds");
    const CarBody* body = nullptr;
    Car& car = s.carOfNumber(race.computerList[at], static_cast<std::int32_t>(index), "list of computer-driven cars", body);
    if (body->player != static_cast<std::uint32_t>(index) || body->launchTuning != specRef(static_cast<std::size_t>(plan.places[at].specIndex))) refuse("the body of a computer-driven car is not the one the loader made for it");
    RandomStream stream{words.randomSecond, s.data.constants.streamDrawDivisor};
    const CarOrder order{static_cast<std::int32_t>(index), plan.places[at].slot};
    const bool built = createComputerCar(
        car, order, *body, s.data.carModels[index], s.data, race, creation, stream,
        [&s](Car& placed, const CarBody& placing, std::int32_t slot) { return s.place(placed, placing, slot); }, [&s](std::int32_t node) { return s.nodeBits(node); });
    words.randomSecond = stream.state;
    if (!built) refuse("a computer-driven car cannot be placed on the course");
  }
}

}  // namespace

void setup(SimState& state, const SimData& data, const RaceConfig& config, std::uint16_t seed, Events& setUpEvents) {
  state = SimState{};
  if (data.course.count() <= 0) refuse("the course has no nodes");
  startRace(state, data, config);
  seedStreams(state.words, config, seed);
  startListeners(state);
  startSound(state, data);

  Events events;  // the set-up spawns nothing the renderer needs; the tree is only asked for the height, the frames and the clear of the restarts
  BoundTree tree(state, data, events);
  Setup s{state, data, config, tree, PlacementCallees(tree, state, data), CourseView(data.course)};
  createPlayers(s);
  createComputers(s);
  registerStatusIndices(state, data);   // after the creations: they have checked that each body's player is its place

  const auto carAt = [&s](std::uint32_t ref) -> Car& { return s.carOfRef(ref, "list of cars"); };
  tree.clearRestarts();  // 0x20C840
  if (config.mode == core::RaceMode::Demo) {  // 0x212098 after 0x213D58: 0x218FA8
    if (!engageAllClutches(state.race, carAt)) refuse("the count of cars is beyond the list of the hub");
    startDemoWorld(state.race);
    state.end.exitCode = demoExitCode(config.classWord);  // 0x218FA8's last words: what the demo leaves with, by the demo's class word (hub +0xC)
  }
  startRaceMusic(state, data, config, setUpEvents);  // the last of 0x213D58: the sound events the set-up makes are the host's to give the driver before the first tick
  if (config.mode == core::RaceMode::Demo) startDemoMusic(state, data, config, setUpEvents);   // 0x218FA8's calls on the sound, after 0x213D58's
}

}  // namespace kamata::sim

// The player's sound and the countdown, and the requests they make of the sound (docs/behaviour/simstate.md 8.9, 9.9).
#include <cstddef>
#include <cstdint>

#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/countdown_stage.h"
#include "sim/player_snapshot_stage.h"
#include "sim/player_sound_stage.h"
#include "sim/race_calls.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_request_stage.h"
#include "sim/state_sound_tables.h"

namespace kamata::sim {

using bound::fail;

namespace {

// The callees of the player's sound over the tree: the stage's names.
struct PlayerSoundCallees {
  BoundTree& tree;
  void snapshot(std::uint32_t player) { tree.playerSnapshot(player); }
  void requestSound(std::int32_t id) { tree.requestSound(id); }
  void startRamp(std::int32_t ramp, std::int32_t frames) { tree.startRamp(ramp, frames); }
};

// The callees of the countdown: the store of the pad driver's word and the beep.
struct CountdownCallees {
  BoundTree& tree;
  void setRecordWord(std::uint32_t index, std::uint32_t value) { tree.setRecordWord(index, value); }
  void requestSound(std::int32_t sound) { tree.requestSound(sound); }
};

}  // namespace

void BoundTree::playerSound(std::uint32_t player) {
  if (player >= state_.playerSounds.size() || player >= state_.playerSeconds.size()) fail("playerSound", "a player beyond the tables of the players' records");
  switch (stepPlayerSound(state_.race, player, state_.playerSounds[player], state_.playerSeconds[player], data_.constants.playerSound, course_.count(), [this](std::uint32_t ref) -> const Car& { return carAt(ref); },
                          PlayerSoundCallees{*this})) {
    case PlayerSoundOutcome::Done: return;
    case PlayerSoundOutcome::PlayerOutsideList: fail("playerSound", "the player is beyond the race's list of players");
    case PlayerSoundOutcome::CourseHasNoNodes: fail("playerSound", "the course has no nodes");
  }
}

void BoundTree::carCountdown(std::uint32_t car) {
  if (stepCarCountdown(carAt(car), bodyAt(car), state_.race, CountdownCallees{*this}) == CountdownOutcome::SlotOutsideRace)
    fail("carCountdown", "the car's variant is beyond the run of the race's countdown slots");
}

void BoundTree::playerSnapshot(std::uint32_t player) {
  const std::optional<std::uint32_t> ref = snapshotRef(state_.race, player);
  if (!ref || player >= state_.playerSounds.size()) fail("playerSnapshot", "asks for an entry beyond the race's list");
  stepCarSnapshot(carAt(*ref), state_.playerSounds[player], data_.constants.excursionMark.levelThreshold);
}

void BoundTree::requestSound(std::int32_t id) {
  if (!data_.sound.hasTable()) return;  // a run with no sound: a request is no voice (SoundData::hasTable)
  StateSoundTables tables(state_.sound, data_.sound);
  StateSoundCourse course(state_.sound.course, state_.playerSeconds[1].listenerSet != 0, data_.sound, state_.race.reverse, course_.count());
  LibraryRandomView random(state_.libraryRandom);
  // Whether a slot was free is not read by the callers (the original ignores the result).
  requestSoundQueued(tables, course, id, kRequestVolume, kRequestRamp, random,
                     tables.panTable(),
                     [this, &tables](const ChannelCall& call) { applyChannelCall(tables, call, [this](const SoundEvent& event) { events_.sound.push_back(event); }); });
}

void BoundTree::startRamp(std::int32_t ramp, std::int32_t frames) {
  StateSoundTables tables(state_.sound, data_.sound);
  fadeSoundRamp(tables, ramp, frames);
}

void BoundTree::setRecordWord(std::uint32_t index, std::uint32_t value) { events_.padRecordWords.push_back({index, value}); }

}  // namespace kamata::sim

#pragma once
// 0x216CC8 over the race, the player's car and the player's two records: what the race writes for the player's sound (the marks, the surface, the
// strength, the ratio and the lift: player_sound.h has the arithmetic) and the calls the game makes about the player's place and the halfway
// (race_calls.h). The player's car is the one its entry of the race's list names; the records are the player's sound record (player_sound_record.h)
// and the player's second record (player_second_record.h).
//
// The functions of the tree it calls are the members of `Callees`, in the order called:
//   snapshot(player)            0x216920   the snapshot of the car into the player's sound record (group C's: the other members of the record), first
//   requestSound(id)            0x2A0A50   asks for a sound; the volume and the ramp are the game's constants (kRequestVolume, kRequestRamp)
//   startRamp(ramp, frames)     0x299418   the ramp after the final call: the original jumps into it and nothing follows
// A callee may write the race, the car and the records, so the stage reads them again after it (simstate.md 7.3): the adapter reloads them in place.
// The words of the calls are re-read after each request and the original does the same; a request is assumed to write none of them (the kernel
// returns the requests as values).
//
// `carOf(ref)` resolves a ref of the race's list of the players' cars (simstate.md 3.4) to the car, read-only here.
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>

#include "sim/car_record.h"
#include "sim/player_second_record.h"
#include "sim/player_sound.h"
#include "sim/player_sound_record.h"
#include "sim/race.h"
#include "sim/race_calls.h"
#include "sim/race_mode_rules.h"
#include "sim/race_record.h"
#include "sim/wheel.h"
#include "sim/constants/player.h"

namespace kamata::sim {

// What the stage did: it ran, or it stopped (before a callee that would index past the list of the players' cars, or at the original's `break 7`: the
// course has no nodes; the thunk traps in both, with what was stored before it left stored: simstate.md 7.4).
enum class PlayerSoundOutcome { Done, PlayerOutsideList, CourseHasNoNodes };

static_assert(std::size(Race{}.playerList) == std::size(Race{}.steadyTicks) && std::size(Race{}.playerList) == kPlayerSecondRecords,
              "the race's lists of players, their steady counts and the players' second records have the same length");

namespace player_sound_detail {

inline RaceCallInputs callInputs(const Race& race, const Car& car, std::int32_t nodeCount) {
  RaceCallInputs in{};
  in.raceMode = raceModeOf(race);
  in.gameMode = race.gameMode;
  in.silenced = race.silence != 0;
  in.place = static_cast<std::int32_t>(car.rank);
  in.lastPlace = static_cast<std::int32_t>(car.previousRank);
  in.gap = car.aheadGaps[0];
  in.lap = static_cast<std::int32_t>(car.lap);
  in.standing = static_cast<std::int32_t>(car.standing);
  in.otherStanding = static_cast<std::int32_t>(car.otherStanding);
  in.lapsTotal = race.lapThreshold;
  in.finishedLaps = static_cast<std::int32_t>(car.finishedLaps);
  in.finalCrossingCalled = static_cast<std::int32_t>(race.finalCrossingCalled);
  in.rampWanted = race.rampWord != 0;
  in.startNode = race.startNode;
  in.firstNode = static_cast<std::int32_t>(car.previousNode);
  in.secondNode = static_cast<std::int32_t>(car.node);
  in.ascending = race.reverse != 0;
  in.nodeCount = nodeCount;
  return in;
}

// The marks, the surface, the strength, the ratio and the lift of the car, written into the player's records.
inline void writeRecords(const Race& race, const Car& car, const PlayerSoundConstants& constants, PlayerSoundRecord& record, PlayerSecondRecord& second) {
  PlayerMarkInputs mark{};
  mark.pulseMode = car.pulseMode;
  mark.overRevRemaining = car.overRevRemaining;
  mark.slipRate = car.slipRate;
  mark.lateral = car.velocityBearing;
  mark.excursionAllowed = car.excursionFlag != 0;
  mark.overRevScale = constants.overRevScale;
  mark.excursion = constants.excursion;
  const PlayerMark played = playerMark(mark);
  if (played.written) record.kind = played.kind;
  if (played.hasAmount) {
    record.bodyVolume = played.amount;
    record.bodyPitch = played.extent;
  }
  if (const std::optional<std::uint8_t> restart = restartByte(race.silence != 0, race.gameMode, car.restart, car.againstEdge != 0,
                                                              race.playerCount == 1))
    second.restart = *restart;
  if (const std::optional<std::uint8_t> strength = strengthByte(car.dumpStrength)) record.mark = *strength;
  if (const std::optional<float> ratio = recordRatio(raceModeOf(race), car.slipstream, race.slipstreamStrength)) record.damp = *ratio;
  second.lift = liftFraction(car.roomLeft, car.acrossOverWidth, car.movingAlong != 0);
  const std::array<std::int32_t, kWheelCount> contacts = {car.wheels[0].contact, car.wheels[1].contact, car.wheels[2].contact, car.wheels[3].contact};
  record.wheels = surfaceMask(static_cast<std::int32_t>(car.wheelCounts.wheelsDown), contacts, static_cast<std::int32_t>(race.surfaceWord));
}

}  // namespace player_sound_detail

// `player` indexes the race's list of players, its steady counts and the two tables the records come from; the caller has taken the records of this
// player, so it has checked `player` against the list first (the root's stage does, update_stage.h), and the guard here is for a caller that has not.
// `carOf` is not asked for the ref 0 (none): the list of players is full while the race runs.
template <class CarOf, class Callees>
[[nodiscard]] PlayerSoundOutcome stepPlayerSound(Race& race, std::uint32_t player, PlayerSoundRecord& record, PlayerSecondRecord& second, const PlayerSoundConstants& constants,
                                   std::int32_t nodeCount, CarOf&& carOf, Callees&& callees) {
  using namespace player_sound_detail;
  if (std::size(race.playerList) <= player) return PlayerSoundOutcome::PlayerOutsideList;
  callees.snapshot(player);
  const Car& car = carOf(race.playerList[player]);
  writeRecords(race, car, constants, record, second);

  const RaceCallState before{static_cast<std::int32_t>(race.firstPlaceCalled), static_cast<std::int32_t>(race.secondPlaceCalled),
                             static_cast<std::int32_t>(race.halfwayStage), static_cast<std::int32_t>(race.steadyTicks[player])};
  const RaceCalls calls = placeAndHalfwayCalls(callInputs(race, car, nodeCount), before);
  if (calls.trapped) return PlayerSoundOutcome::CourseHasNoNodes;
  race.firstPlaceCalled = static_cast<std::uint32_t>(calls.state.firstPlaceCalled);
  race.secondPlaceCalled = static_cast<std::uint32_t>(calls.state.secondPlaceCalled);
  race.halfwayStage = static_cast<std::uint32_t>(calls.state.halfwayStage);
  race.steadyTicks[player] = static_cast<std::uint32_t>(calls.state.steadyTicks);
  for (std::size_t i = 0; i < calls.count; ++i) callees.requestSound(calls.ids[i]);

  const FinalCall final = finalCall(callInputs(race, car, nodeCount));
  if (final.trapped) return PlayerSoundOutcome::CourseHasNoNodes;
  if (!final.request) return PlayerSoundOutcome::Done;
  callees.requestSound(kSoundFinal);
  race.finalCrossingCalled = 1;
  if (final.ramp) callees.startRamp(kRampAfterFinal, kRampFramesAfterFinal);
  return PlayerSoundOutcome::Done;
}

}  // namespace kamata::sim

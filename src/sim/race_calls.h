#pragma once
// The calls the game makes about a player's race (0x216CC8, second half): a request for a sound when the player takes second or first place
// near the end, gains or loses a place, passes the halfway of the course or nears the end, and the ramp that follows the last call. The roles
// of the sound ids and of the words are assumed from the arithmetic. Pure functions of values (the requests are values, to be made in order by
// the caller); the stage that makes them is stepPlayerSound (player_sound_stage.h; docs/behaviour/fields-sound.md 12).
#include <array>
#include <cassert>
#include <cstddef>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/course.h"
#include "sim/node_crossing.h"

namespace kamata::sim {

// The words the calls keep, for the game (the first three) and for the player (the last).
struct RaceCallState {
  std::int32_t firstPlaceCalled;   // first place in the last lap was called
  std::int32_t secondPlaceCalled;  // second place near the end was called
  std::int32_t halfwayStage;       // kStageNone, then the stage of the halfway calls made
  std::int32_t steadyTicks;        // how long the player has kept the place
};

// What the calls look at: the race and game words, the car's place and nodes, and the course.
struct RaceCallInputs {
  core::RaceMode raceMode;
  std::int32_t gameMode;
  bool silenced;
  std::int32_t place, lastPlace;
  std::int32_t gap;                  // to the place ahead or behind
  std::int32_t lap;
  std::int32_t standing;
  std::int32_t otherStanding;
  std::int32_t lapsTotal;
  std::int32_t finishedLaps;
  std::int32_t finalCrossingCalled;  // the final call was made (the game's word)
  bool rampWanted;                   // the game's word that asks for the ramp after the final call is not zero
  std::int32_t startNode;
  std::int32_t firstNode, secondNode;  // the nodes the car was at and is at
  bool ascending;                    // the car drives up the node numbers (the reverse word is nonzero)
  std::int32_t nodeCount;            // positive on any course (zero is the original's break 7; a negative count never happens)
};

inline constexpr std::int32_t kSoundSecondPlaceNear = 0x1F44, kSoundFirstPlaceNear = 0x1F43, kSoundGainedOdd = 0x1F49, kSoundGainedEven = 0x1F4A;
inline constexpr std::int32_t kSoundLostOdd = 0x1F4B, kSoundLostEven = 0x1F4C, kSoundHalfwayFirst = 0x1F4E, kSoundHalfwaySecond = 0x1F4D;
inline constexpr std::int32_t kSoundFinal = 0x139;
// What every one of these requests passes beside the id: the volume and the ramp.
inline constexpr std::uint32_t kRequestVolume = 0xFFFF, kRequestRamp = 0;
inline constexpr std::int32_t kGapForCall = 2500;        // the first and second place calls need a gap under this
inline constexpr std::int32_t kPlaceFirst = 1, kPlaceSecond = 2;
inline constexpr std::int32_t kSecondCallForgottenAt = 4;  // the second place call is forgotten at this place or worse
inline constexpr std::int32_t kFirstCallForgottenAt = 3;
inline constexpr std::int32_t kPlacesCalled = 4;         // the gained call only for a place better than this
inline constexpr std::int32_t kGameModeInPlay = 3;
inline constexpr std::int32_t kStageNone = 0, kStageFirstCalled = 1, kStageSecondCalled = 2;
inline constexpr std::int32_t kFirstLap = 1;
inline constexpr std::int32_t kStandingFirst = 1, kStandingSecond = 2;
inline constexpr std::int32_t kSteadyTicksForSecond = 0x259;
inline constexpr std::int32_t kFinalOffsetNodes = 200;   // the final call looks this far behind the start node (ahead, for the other direction)
inline constexpr std::int32_t kRampAfterFinal = 2;
inline constexpr std::int32_t kRampFramesAfterFinal = 0x1A4;

// The requests (sound ids, in order: at most one from each of the three kinds of call) and the state after.
inline constexpr std::size_t kMostRaceRequests = 3;

struct RaceCalls {
  std::array<std::int32_t, kMostRaceRequests> ids;
  std::size_t count;
  RaceCallState state;
  bool trapped;  // the ring has no nodes where the original divides by its count (break 7)

  void request(std::int32_t id) {
    assert(count < ids.size());
    ids[count++] = id;
  }
};

// With the race at its start, the game in play and not silenced the player's place is called.
inline bool placeCallsAllowed(const RaceCallInputs& in) { return in.raceMode == core::RaceMode::GrandPrix && in.gameMode == kGameModeInPlay && !in.silenced; }

// Second place, or first place in the last lap, with a small gap: called once, forgotten when the place is lost.
inline void nearEndCalls(const RaceCallInputs& in, RaceCalls& out) {
  RaceCallState& s = out.state;
  if (in.place == kPlaceSecond) {
    if (s.secondPlaceCalled == 0 && in.gap < kGapForCall) {
      out.request(kSoundSecondPlaceNear);
      s.secondPlaceCalled = 1;
    }
  } else if (in.place == kPlaceFirst && in.lap == in.lapsTotal) {
    if (s.firstPlaceCalled == 0 && in.gap < kGapForCall) {
      out.request(kSoundFirstPlaceNear);
      s.firstPlaceCalled = 1;
    }
  }
  if (s.secondPlaceCalled != 0 && !(in.place < kSecondCallForgottenAt)) s.secondPlaceCalled = 0;
  if (s.firstPlaceCalled != 0 && !(in.place < kFirstCallForgottenAt)) s.firstPlaceCalled = 0;
}

// A better place than the last (called for the places under four) or a worse one, by the parity of the place.
inline void placeChangeCalls(const RaceCallInputs& in, RaceCalls& out) {
  const bool even = (in.place & 1) == 0;
  if (in.place < in.lastPlace && in.place < kPlacesCalled) out.request(even ? kSoundGainedEven : kSoundGainedOdd);
  if (in.lastPlace < in.place) out.request(even ? kSoundLostEven : kSoundLostOdd);
}

// How long the player has kept the place: reset when the standing differs from the other one or the place changed, else one more.
inline std::int32_t nextSteadyTicks(const RaceCallInputs& in, std::int32_t ticks) {
  if (in.otherStanding != in.standing) ticks = 0;
  if (in.lastPlace != in.place) return 0;
  return static_cast<std::int32_t>(static_cast<std::uint32_t>(ticks) + 1u);
}

// The halfway calls: first, in the first lap, when the car crosses the node half way round from the start; then, once past half the laps in
// first standing and with the place kept long enough, the second. A course with no nodes is the original's break 7.
inline void halfwayCalls(const RaceCallInputs& in, RaceCalls& out) {
  RaceCallState& s = out.state;
  if (s.halfwayStage == kStageNone) {
    if (in.nodeCount == 0) {
      out.trapped = true;
      return;
    }
    const std::int32_t node = ringOffset(in.startNode, in.nodeCount / 2, true, in.nodeCount);
    if (in.lap == kFirstLap && crossedNode(node, in.firstNode, in.secondNode, in.ascending, in.nodeCount)) {
      out.request(kSoundHalfwayFirst);
      s.halfwayStage = kStageFirstCalled;
    }
  } else if (s.halfwayStage == kStageFirstCalled) {
    const std::int32_t pastHalf = in.lapsTotal / 2 + 1;
    if (!(in.lap < pastHalf) && in.standing == kStandingFirst && !(s.steadyTicks < kSteadyTicksForSecond)) {
      out.request(kSoundHalfwaySecond);
      s.halfwayStage = kStageSecondCalled;
    }
  }
}

// 0x216CC8 from 0x217044 to 0x2172FC: the calls about the player's place and the halfway, in the original's order.
inline RaceCalls placeAndHalfwayCalls(const RaceCallInputs& in, const RaceCallState& before) {
  RaceCalls out{};
  out.state = before;
  if (!placeCallsAllowed(in)) return out;
  nearEndCalls(in, out);
  placeChangeCalls(in, out);
  out.state.steadyTicks = nextSteadyTicks(in, out.state.steadyTicks);
  halfwayCalls(in, out);
  return out;
}

// 0x216CC8 from 0x2172FC: the final call, once, in the last lap when the player is second and has crossed the node 200 behind the start node (200
// ahead of it for the other direction); the ramp that follows is wanted when the game's word for it is not zero.
struct FinalCall {
  bool request;  // ask for kSoundFinal and set the state word to 1
  bool ramp;     // then a ramp (kRampAfterFinal, kRampFramesAfterFinal) is started
  bool trapped;
};

inline FinalCall finalCall(const RaceCallInputs& in) {
  FinalCall out{};
  if (in.raceMode == core::RaceMode::FreeRun || in.gameMode != kGameModeInPlay || in.silenced || in.finalCrossingCalled != 0) return out;
  if (in.lapsTotal != static_cast<std::int32_t>(static_cast<std::uint32_t>(in.finishedLaps) + 1u) || in.standing != kStandingSecond) return out;
  if (in.nodeCount == 0) {
    out.trapped = true;
    return out;
  }
  const std::int32_t node = ringOffset(in.startNode, kFinalOffsetNodes, !in.ascending, in.nodeCount);
  if (!crossedNode(node, in.firstNode, in.secondNode, in.ascending, in.nodeCount)) return out;
  out.request = true;
  out.ramp = in.rampWanted;
  return out;
}

}  // namespace kamata::sim

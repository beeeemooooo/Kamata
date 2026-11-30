#pragma once
// The words of the data section the replay's free view 3 reads and no code writes (free_view_track.h; the game's 0x21EFA8 and 0x21ED90): the block 0x332DEC .. 0x332EC0 (54 floats: gp - 0x7884 .. gp - 0x77B0;
// gp is 0x33A670, the decompile's `fGpffffXXXX` is address 0x33A670 + int16(0xXXXX), so 0x877C is 0x332DEC and 0x8850 is 0x332EC0), then the quad lane scale 0x333270 and the drift step's word at load, 0x333B60.
// They are the game's own, from the executable's data section (`load::loadCameraConstants`). The stock values in the comments are the ones the camera's notes give; the loader reads the file's words.
#include <array>
#include <cstddef>

namespace kamata::sim {

// A value brought back by one turn, four words in the game's address order: the lower bound and what a value below it gains, the upper bound and what a value above it loses. The game tests the lower bound
// first (`WrapBounds` in wrap_bounds.h has the other order and tests the upper bound first: not the same words).
struct TrackWrap {
  float low = 0.0f;       // stock -pi
  float lowBy = 0.0f;     // stock 2 pi
  float high = 0.0f;      // stock pi
  float highBy = 0.0f;    // stock 2 pi
};

inline float wrapTurn(float value, const TrackWrap& wrap) {
  if (value < wrap.low) return value + wrap.lowBy;
  if (wrap.high < value) return value - wrap.highBy;
  return value;
}

// The first 54 members (up to and including `pitchWrap`) are the block in address order, one float each (a `TrackWrap` is four): `freeTrackBlock` below is the mapping.
struct FreeTrackConstants {
  float edgeScaleNegative = 0.0f;     // 0x332DEC (gp - 0x7884): 0x21ED90 scales the lane point of the negative side by this (stock 0.01)
  float edgeScalePositive = 0.0f;     // 0x332DF0 (gp - 0x7880): and the positive side's (stock 0.01)
  float focal = 0.0f;                 // 0x332DF4 (gp - 0x787C): the focal length the view sets, 0x1DE0CB0 (stock 530)
  float startSpread = 0.0f;           // 0x332DF8 (gp - 0x7878): the cut's start drift in a demo is (n * this + n * this) / 16 - this, n the car's node mod 16 (stock pi)
  float driftStepPositive = 0.0f;     // 0x332DFC (gp - 0x7874): the cut gives the drift step this when it was negative (stock pi / 1024)
  float driftStepNegative = 0.0f;     // 0x332E00 (gp - 0x7870): and this when it was not (stock -pi / 1024)
  float distanceScale = 0.0f;         // 0x332E04 (gp - 0x786C): the cut's distance is the wheel base times this (stock 1.02)
  float digitalRise = 0.0f;           // 0x332E08 (gp - 0x7868): the drift the digital pad gives while button 4 is held (stock pi / 128)
  float digitalFall = 0.0f;           // 0x332E0C (gp - 0x7864): and while button 8 is (stock -pi / 128)
  float stickRiseRate = 0.0f;         // 0x332E10 (gp - 0x7860): the analog stick's turn rate while button 4 is held (stock pi)
  float stickFallRate = 0.0f;         // 0x332E14 (gp - 0x785C): and while button 8 is held; also the wheel's turn rate (stock pi)
  float axisRate = 0.0f;              // 0x332E18 (gp - 0x7858): scheme 4's turn rate (stock pi)
  float axisUpper = 0.0f;             // 0x332E1C (gp - 0x7854): the upper bound of scheme 4's drift (stock pi / 4)
  float axisLower = 0.0f;             // 0x332E20 (gp - 0x7850): and the lower bound (stock -pi / 4)
  float driftStepAfterRise = 0.0f;    // 0x332E24 (gp - 0x784C): the drift step after a pad turn upward (stock pi / 1024)
  float driftStepAfterFall = 0.0f;    // 0x332E28 (gp - 0x7848): and after a pad turn downward (stock -pi / 1024)
  TrackWrap driftWrap;                // 0x332E2C .. 0x332E38 (gp - 0x7844 .. gp - 0x7838): the drift (stock -pi, 2 pi, pi, 2 pi)
  float headingTurnReverse = 0.0f;    // 0x332E3C (gp - 0x7834): the course's heading is negated and this added on a reverse course (stock pi / 2)
  float headingTurnForward = 0.0f;    // 0x332E40 (gp - 0x7830): and this taken off on a forward course (stock pi / 2)
  TrackWrap headingWrap;              // 0x332E44 .. 0x332E50 (gp - 0x782C .. gp - 0x7820): that turned heading
  TrackWrap aimedWrap;                // 0x332E54 .. 0x332E60 (gp - 0x781C .. gp - 0x7810): the heading with the drift added
  TrackWrap followWrap;               // 0x332E64 .. 0x332E70 (gp - 0x780C .. gp - 0x7800): the aimed heading less the smoothed one
  float followLimit = 0.0f;           // 0x332E74 (gp - 0x77FC): above this the smoothed heading is put this far behind the aimed one (stock pi / 2)
  float followLimitNegative = 0.0f;   // 0x332E78 (gp - 0x77F8): below this it is put this (the word above) ahead (stock -pi / 2)
  TrackWrap smoothedWrap;             // 0x332E7C .. 0x332E88 (gp - 0x77F4 .. gp - 0x77E8): the smoothed heading
  float lateralLow = 0.0f;            // 0x332E8C (gp - 0x77E4): the camera's lateral place on the course is held to this (stock -0.98)
  float lateralHigh = 0.0f;           // 0x332E90 (gp - 0x77E0): and this (stock 0.98)
  float demoAimLift = 0.0f;           // 0x332E94 (gp - 0x77DC): in a demo the aim's height difference gets this added (stock 4.8)
  TrackWrap pitchFollowWrap;          // 0x332E98 .. 0x332EA4 (gp - 0x77D8 .. gp - 0x77CC): the new pitch less the smoothed one
  float pitchLimitNegative = 0.0f;    // 0x332EA8 (gp - 0x77C8): below this the pitch is put `pitchSnapIn` ahead of the new one (stock -pi / 8)
  float pitchSnapIn = 0.0f;           // 0x332EAC (gp - 0x77C4): (stock pi / 8)
  float pitchLimit = 0.0f;            // 0x332EB0 (gp - 0x77C0): above this the pitch is put this far behind the new one (stock pi / 8)
  TrackWrap pitchWrap;                // 0x332EB4 .. 0x332EC0 (gp - 0x77BC .. gp - 0x77B0): the smoothed pitch
  // Not in the block:
  float quadLaneScale = 0.0f;         // 0x333270 (gp - 0x7400, the decompile's `uGpffff8c00`): the scale of the lane points 0x242038 uses for the quad around a node (stock 0.16)
  float driftStepAtLoad = 0.0f;       // 0x333B60's word in the executable (0x3B490FDB, pi / 1024): `FreeViewTrackState::driftStep` starts as this
};

inline constexpr std::size_t kFreeTrackBlockWords = 54;

// The one table of the block's 54 words, the members in address order (word `index` is at 0x332DEC + 4 * index): pointers to the members of `t` (to const ones when `t` is const).
template <class Constants>
auto freeTrackBlock(Constants& t) {
  return std::array<decltype(&t.focal), kFreeTrackBlockWords>{
      &t.edgeScaleNegative, &t.edgeScalePositive, &t.focal, &t.startSpread, &t.driftStepPositive, &t.driftStepNegative, &t.distanceScale, &t.digitalRise, &t.digitalFall, &t.stickRiseRate,
      &t.stickFallRate, &t.axisRate, &t.axisUpper, &t.axisLower, &t.driftStepAfterRise, &t.driftStepAfterFall,
      &t.driftWrap.low, &t.driftWrap.lowBy, &t.driftWrap.high, &t.driftWrap.highBy, &t.headingTurnReverse, &t.headingTurnForward,
      &t.headingWrap.low, &t.headingWrap.lowBy, &t.headingWrap.high, &t.headingWrap.highBy, &t.aimedWrap.low, &t.aimedWrap.lowBy, &t.aimedWrap.high, &t.aimedWrap.highBy,
      &t.followWrap.low, &t.followWrap.lowBy, &t.followWrap.high, &t.followWrap.highBy, &t.followLimit, &t.followLimitNegative,
      &t.smoothedWrap.low, &t.smoothedWrap.lowBy, &t.smoothedWrap.high, &t.smoothedWrap.highBy, &t.lateralLow, &t.lateralHigh, &t.demoAimLift,
      &t.pitchFollowWrap.low, &t.pitchFollowWrap.lowBy, &t.pitchFollowWrap.high, &t.pitchFollowWrap.highBy, &t.pitchLimitNegative, &t.pitchSnapIn, &t.pitchLimit,
      &t.pitchWrap.low, &t.pitchWrap.lowBy, &t.pitchWrap.high, &t.pitchWrap.highBy};
}

// Fills the block's members from `readWord(index)`, the float of the block's word `index`. The loader and the tests' memory reader both fill the members through this.
template <class ReadWord>
void readFreeTrackBlock(FreeTrackConstants& t, ReadWord readWord) {
  const auto block = freeTrackBlock(t);
  for (std::size_t index = 0; index < block.size(); ++index) *block[index] = readWord(index);
}

}  // namespace kamata::sim

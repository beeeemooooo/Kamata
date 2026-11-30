#pragma once
// The data words the race camera's modes 1 to 3 of 0x200518 read and no code writes (camera_modes.h): the block 0x3326B4 .. 0x332768 (46 floats; gp is 0x33A670, the decompile's `fGpffffXXXX` is address
// 0x33A670 + int16(0xXXXX)), one named member each, in address order, and the one word of the block's neighbourhood that code does write (0x333B04, the mode 2's height: only its value at load is a constant).
// They are the game's own, from the executable's data section (`load::loadCameraConstants`). The stock values in the comments are the executable's.
#include <array>
#include <cstddef>

#include "sim/wrap_bounds.h"

namespace kamata::sim {

// The first member of the block is 0x3326B4. A `WrapBounds` is four words in the game's order (the upper bound and what a value above it loses, the lower bound and what a value below it gains): the address order
// of every wrap of this block, tested upper bound first like `wrapBy` does.
struct RaceCameraConstants {
  // Mode 1, the chase camera (0x200600).
  float chaseFocal = 0.0f;           // 0x3326B4: the focal length the mode sets, before the look-back test (stock 530)
  WrapBounds chaseTurnX{};           // 0x3326B8 .. 0x3326C4: the car's angle about x less the filter's, wrapped once by the library's pi and then by these (stock pi, 2 pi, -pi, 2 pi)
  WrapBounds chaseTurnY{};           // 0x3326C8 .. 0x3326D4: the same for the angle about y
  float chaseTurnYScale = 0.0f;      // 0x3326D8: the y turn is scaled by this (stock 0.166), the x turn by the immediate 0.125
  WrapBounds filterX{};              // 0x3326DC .. 0x3326E8: the filter's first angle after the step (stock pi, 2 pi, -pi, 2 pi)
  WrapBounds filterY{};              // 0x3326EC .. 0x3326F8: its second
  WrapBounds filterZ{};              // 0x3326FC .. 0x332708: its third
  float chaseBehind = 0.0f;          // 0x33270C: how far behind the car's rear footprint corner the eye stands (stock 2.7), also the word the first offset subtracts
  float chaseProbeExtra = 0.0f;      // 0x332710: the probe point's offset is that much further behind (stock 0.3)
  float chaseProbeDrop = 0.0f;       // 0x332714: the probe point's offset along y (stock -1.2)
  float chaseDepthPull = 0.0f;       // 0x332718: the eye is pulled in by the ground's depth times this when a depth of the probe is below zero (stock 1.4)
  float chaseEyeDrop = 0.0f;         // 0x33271C: the eye's offset along y (stock -1.2)
  // Mode 2, the camera above the car (0x2009c4; nothing writes the mode word 2).
  float aboveFocal = 0.0f;           // 0x332720 (stock 530)
  float abovePitchTurn = 0.0f;       // 0x332724: read by the original into a stack word nothing reads: no effect (stock pi / 2)
  float abovePitch = 0.0f;           // 0x332728: the camera's angle about x, the word as it is (stock -pi / 2)
  WrapBounds aboveYaw{};             // 0x33272C .. 0x332738: the car's heading negated, brought back by these (stock pi, 2 pi, -pi, 2 pi)
  WrapBounds aboveRoll{};            // 0x33273C .. 0x332748: the angle about z, which is zero, put through these (stock pi, 2 pi, -pi, 2 pi; the comparison runs on the words, a fuzzed one can change the zero)
  // Mode 3, the mirror view (0x200b18; the second view of the single-player race, gated by the option word 0x333B34).
  float mirrorFocal = 0.0f;          // 0x33274C (stock 530)
  float mirrorBack = 0.0f;           // 0x332750: the eye's offset along z, times the position scale (stock 1.2)
  WrapBounds mirrorYaw{};            // 0x332754 .. 0x332760: the car's heading plus the first word, brought back by these (stock pi, 2 pi, -pi, 2 pi)
  float mirrorDrop = 0.0f;           // 0x332764: the eye is raised by the position scale times this (stock 0.35)
  // Mode 4, the follow camera (0x200c8c): not ported (its arctangent is the library's double one, 0x2CB4C8, whose generated body is a host call).
  float followFocal = 0.0f;          // 0x332768 (stock 530)
  // Not in the block:
  float aboveHeightAtLoad = 0.0f;    // 0x333B04's word in the executable (stock 320): mode 2's height starts as this (`RaceCameraModeState::aboveHeight`)
};

inline constexpr std::size_t kRaceCameraBlockWords = 46;

// The block is the 46 contiguous floats from the first member to the last, in the order of the table below (no padding: a `WrapBounds` is four floats).
static_assert(sizeof(WrapBounds) == 4 * sizeof(float), "a WrapBounds is four words");
static_assert(offsetof(RaceCameraConstants, followFocal) - offsetof(RaceCameraConstants, chaseFocal) == (kRaceCameraBlockWords - 1) * sizeof(float), "the block 0x3326B4 .. 0x332768 is 46 words");

// The one table of the block's 46 words, the members in address order (word `index` is at 0x3326B4 + 4 * index): pointers to the members of `t` (to const ones when `t` is const).
template <class Constants>
constexpr auto raceCameraBlock(Constants& t) {
  return std::array<decltype(&t.chaseFocal), kRaceCameraBlockWords>{
      &t.chaseFocal, &t.chaseTurnX.high, &t.chaseTurnX.highBy, &t.chaseTurnX.low, &t.chaseTurnX.lowBy,
      &t.chaseTurnY.high, &t.chaseTurnY.highBy, &t.chaseTurnY.low, &t.chaseTurnY.lowBy, &t.chaseTurnYScale,
      &t.filterX.high, &t.filterX.highBy, &t.filterX.low, &t.filterX.lowBy,
      &t.filterY.high, &t.filterY.highBy, &t.filterY.low, &t.filterY.lowBy,
      &t.filterZ.high, &t.filterZ.highBy, &t.filterZ.low, &t.filterZ.lowBy,
      &t.chaseBehind, &t.chaseProbeExtra, &t.chaseProbeDrop, &t.chaseDepthPull, &t.chaseEyeDrop,
      &t.aboveFocal, &t.abovePitchTurn, &t.abovePitch, &t.aboveYaw.high, &t.aboveYaw.highBy, &t.aboveYaw.low, &t.aboveYaw.lowBy,
      &t.aboveRoll.high, &t.aboveRoll.highBy, &t.aboveRoll.low, &t.aboveRoll.lowBy,
      &t.mirrorFocal, &t.mirrorBack, &t.mirrorYaw.high, &t.mirrorYaw.highBy, &t.mirrorYaw.low, &t.mirrorYaw.lowBy, &t.mirrorDrop,
      &t.followFocal};
}

// Every entry of the table names a member (none is left null by a short list) and no two name the same one: with the size check above, the table is the block, one member a word.
constexpr bool raceCameraBlockIsComplete() {
  RaceCameraConstants t;
  const auto block = raceCameraBlock(t);
  for (std::size_t i = 0; i < block.size(); ++i) {
    if (block[i] == nullptr) return false;
    for (std::size_t j = 0; j < i; ++j)
      if (block[i] == block[j]) return false;
  }
  return true;
}
static_assert(raceCameraBlockIsComplete(), "the block's table has an empty or a repeated entry");

// Fills the block's members from `readWord(index)`, the float of the block's word `index`. The loader and the tests' memory reader both fill the members through this.
template <class ReadWord>
void readRaceCameraBlock(RaceCameraConstants& t, ReadWord readWord) {
  const auto block = raceCameraBlock(t);
  for (std::size_t index = 0; index < block.size(); ++index) *block[index] = readWord(index);
}

}  // namespace kamata::sim

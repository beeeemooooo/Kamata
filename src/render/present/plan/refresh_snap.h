#pragma once
// Which refresh of the compositor's grid a picture is predicted to appear at (docs/behaviour/render-present.md 3; K10 deck pacing, docs/status/k10/deck-pacing.md 2). The rule is the grid's:
// the first refresh after the picture's start. It is exact where the grid is the display's own (DXGI's frame statistics), and the pictures start a little after a refresh, well inside a cell.
// Under Proton the grid is synthetic (exact multiples of the period from the clock's zero, unrelated to the real flips): its edges sit anywhere against the pictures' starts, a start that
// jitters across an edge picture after picture gives a step of 0 periods and then of 2 (a picture with no game time, then a "dropped" one that loses a period), and the phase drifts
// across the cell so that it stays near an edge for hundreds of pictures.
//
// So a start within a quarter of a period of an edge (either side of it) is ambiguous, and there the refresh is the one that continues the pictures' own cadence: the last picture's refresh
// plus the whole number of periods between the two starts (at least one). Anywhere else, and with no earlier picture, the grid's rule holds, bit for bit. The result is always a refresh of
// the grid, so on a grid that is real the predictions stay on the real flips. Pure and integer.
#include "core/clock.h"

namespace kamata::render {

// What the last picture was timed with (`valid` false: none, or the timing is not continuous with it).
struct RefreshSnapHistory {
  bool valid = false;
  core::Nanoseconds start = 0;     // the clock when the picture started
  core::Nanoseconds refresh = 0;   // the refresh it was predicted at, without the compositor's latency
  core::Nanoseconds period = 0;    // the grid's period then
};

// `next` is the grid's first refresh after `start` (`rhi::DisplayTiming::nextRefreshAfter`) and `period` its period, positive.
core::Nanoseconds snapToRefresh(core::Nanoseconds next, core::Nanoseconds period, core::Nanoseconds start, const RefreshSnapHistory& last);

}  // namespace kamata::render

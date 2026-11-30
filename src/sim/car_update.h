#pragma once
// The decisions of the glue that runs the per-car update (0x207268, 0x2045E8, 0x204520): which of two sequences a car's update takes by the
// game's mode word, when the player step starts, and how a cursor round a table of cars wraps. The sequences themselves are calls of the
// original's functions and stay in tests/v1/thunks. The roles are assumed. Pure functions of values.
#include <cstdint>

namespace kamata::sim {

// The game's mode word: 2 or more takes the longer sequence of 0x207268 (assumed: the computer drivers'), under 2 the short one.
inline bool computerDriven(std::int32_t mode) { return 2 <= mode; }

// 0x2045E8 starts a car's player step only while the mode word is not negative.
inline bool playerStepRuns(std::int32_t mode) { return 0 <= mode; }

// The cursor after one car of a table of `count`: zero when it has gone past the last.
inline std::int32_t wrapCursor(std::int32_t cursor, std::int32_t count) { return count - 1 < cursor ? 0 : cursor; }

}  // namespace kamata::sim

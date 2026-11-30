#pragma once
// The icon set of a saved career (docs/formats/SAVE.md section 6): the game's slot save (`0x2ABC18`, state 2) compares the career's `gp_progress` with the data file's icon flag (file 0x69D0) and, when the
// set the progress asks for is not the one the flag names, flips the flag and rewrites the folder's four icon files before it writes the data file. Pure rules: the stores and the memory card screen share them.
#include <cstdint>

namespace kamata::career {

inline constexpr std::int8_t kIconSetProgress = 5;   // `gp_progress` from which the second icon set belongs to the career

// `0x2ABC18` state 2: the icon set changes when a career below class 5 meets flag 1, or a career from class 5 meets flag 0. Any other flag value (the game compares with 1 and 0 only) leaves it as it is.
constexpr bool iconSetChanges(std::int8_t gpProgress, std::uint8_t flag) {
  return gpProgress < kIconSetProgress ? flag == 1 : flag == 0;
}

// The flag after the slot save: flipped when the set changes (the set the progress asks for), else kept as it was.
constexpr std::uint8_t iconFlagAfterSave(std::int8_t gpProgress, std::uint8_t flag) {
  return iconSetChanges(gpProgress, flag) ? (gpProgress < kIconSetProgress ? 0 : 1) : flag;
}

}  // namespace kamata::career

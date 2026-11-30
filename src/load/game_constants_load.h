#pragma once
// `sim::GameConstants` from the executable's data section: the floats and tables the stages read and no code writes (docs/behaviour/simstate.md 7.6),
// each at the place the game's code reads it (a word below the global pointer, or a table of the read-only data). The words the game's boot code
// makes are the release row's (`assets::LoaderRelease`). The tables of tests/v1/thunks/*_globals.h name the same words from the snapshot's side; the test
// `v1_load_check` holds the two to be equal.
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "sim/game_constants.h"

namespace kamata::load {

// The table of the status slots' ceilings (`0x2288F8` and `0x2289F8` index it by a record's first byte; `GameConstants::statusCeilings`). The menus read its first entry too (the status report's car lamps are record 0).
inline constexpr std::uint32_t kStatusCeilingTable = 0x2F55F0;

// Fails, naming the address, if a word the loader reads is not in the bytes the executable's file holds.
core::Outcome<sim::GameConstants> loadGameConstants(const assets::ExecutableImage& image, const assets::LoaderRelease& release);

}  // namespace kamata::load

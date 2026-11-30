#pragma once
// Reads from the user's executable what the new-record initialiser `0x27A3E8` copies and makes its values of (docs/status/k8/c3.md): the tables at the addresses of `RecordInitialiserRelease` and the constants of the
// code words it names. The function's logic is `career::initialise_slot`; nothing of the game's data is in the program. No code is run: a table is bytes of the file, a constant is the 16 bits (or the `lui`/`ori`
// pair) of one instruction.
//
// An executable that is not the release's is refused before any value is read: the function's bytes (its place, its length) must hash to the row's value, and its return must be where the row's length puts it.
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "core/record_initialiser_source.h"

namespace kamata::assets {

core::Outcome<core::RecordInitialiserSource> readRecordInitialiserSource(const ExecutableImage& image, const RecordInitialiserRelease& row);

}  // namespace kamata::assets

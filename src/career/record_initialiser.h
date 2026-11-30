#pragma once
// The game's new-record initialiser `0x27A3E8`, ported (K8 C3; docs/status/k8/c3.md). New Entry stores the difficulty at slot offset 0x1D and calls it: it writes the career slot's defaults over the record the menus held.
// This is the function's logic (loops, the switch on the difficulty, the counters it reads back, the string copies); what it takes from the game's data is `core::RecordInitialiserSource`, which `assets` fills from
// the user's executable (tables by address, value constants by the code words that hold them): no value of the game's is written in this source. Pure function of its arguments, no state.
//
// The bytes of the slot the function does not store keep the value they had in `slot` (the options, the pad); `written` marks (1) every byte it stores. The one input it reads that it did not store is the
// difficulty byte; every other slot byte it reads (the flags it counts) it stored earlier in the same run.
#include <array>
#include <cstdint>

#include "career/new_record.h"
#include "career/record.h"
#include "core/outcome.h"
#include "core/record_initialiser_source.h"
#include "core/status.h"

namespace kamata::career {

static_assert(kDifficultyCount == core::kInitialiserDifficulties);

// Runs the initialiser over `slot` (its byte 0x1D is the difficulty, 0 to 2) and marks the bytes it stores in `written` (zeroed first). Fails for a difficulty outside 0..2 and for a name text that holds a
// `%` (the game's formatted copy would read it as a conversion: not modelled).
core::Status initialise_slot(const core::RecordInitialiserSource& source, std::array<std::uint8_t, kSlotSize>& slot, std::array<std::uint8_t, kSlotSize>& written);

// The defaults of all three difficulties: `initialise_slot` over a zero slot with the difficulty set, decoded, with the masks. `fresh_record` joins one with the record the menus held.
core::Outcome<RecordDefaults> make_record_defaults(const core::RecordInitialiserSource& source);

}  // namespace kamata::career

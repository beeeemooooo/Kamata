#pragma once
// The replay file (docs/formats/REPLAY.md) that an oracle run's pad map makes.
#include <cstddef>
#include <string>

#include "core/replay.h"
#include "oracle_import/pad_map.h"

namespace kamata::oracle_import {

// The record layout of this importer, "oracle-import v0": bytes of one replay record, 32 per port: u8 connected,
// u8 analog sticks, u16 0, u32 buttons, six f32 axes. It is Fukami's admitted host sample, not the game's pad record;
// K1 defines the real record, bumps kReplayVersion, and from then on a replay written here is refused, not guessed.
constexpr std::size_t kPadRecordBytes = 32;
constexpr const char* kImportBuildTag = "oracle-import v0";

// Two ports per tick. The seed is 0 (the oracle does not record it yet), the maths hash is this build's, and
// `build_id` is kImportBuildTag followed by `source` (where the run came from).
core::Replay makeReplay(const OracleTrace& trace, const PadMap& map, const std::string& source);

}  // namespace kamata::oracle_import

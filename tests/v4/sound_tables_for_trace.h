#pragma once
// The sound loader's tables for the race an oracle sound trace holds, from the user's disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD): the cars' engines are the ones the first
// entry of the cars' sound in a tick of the race holds (the bytes at +0, +1 and +2 of each car's sound record: whether it sounds, its model and its class). Shared by the V4 tests
// that need the real tables (v4_sound_cars, v4_sound_chain).
#include <cstdint>
#include <optional>
#include <string>

#include "oracle_import/oracle_sound.h"
#include "sim/sim_data.h"

namespace kamata::v4 {

struct TraceSoundTables {
  std::optional<sim::SoundData> data;
  std::string skip;   // why there are none, when that is no error (no disc named): the test is skipped
  std::string error;  // the disc or the loader failed
};

TraceSoundTables soundTablesForTrace(const oracle_import::OracleSoundTrace& trace, std::int32_t mode);

}  // namespace kamata::v4

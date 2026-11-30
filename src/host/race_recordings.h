#pragma once
// Where each race of a run is recorded (race-flow-host.md 3; host-race.md 4d): one file a race. `--record f.krpl` names the first race and the later ones are `f.2.krpl`, `f.3.krpl`, and so on; `last_race.krpl` of the user's
// data folder is the last race that ended or was left. Either may be empty (no recording of that kind).
#include <cstdint>
#include <string>
#include <vector>

#include "core/outcome.h"

namespace kamata::host {

struct RaceRecordings {
  std::string explicitPath;   // `--record`: the first race's file; a failure to write it is an error
  std::string lastRace;       // the rolling "last race" file: a failure to write it is a warning

  bool any() const { return !explicitPath.empty() || !lastRace.empty(); }
};

// The file of race number `number` (1 for the first) under `--record base`: `base` itself for the first, else the number before the extension (`f.krpl`, `f.2.krpl`, `f.3.krpl`); a name with no extension takes `.N`.
std::string recordingPathOf(const std::string& base, std::uint32_t number);

// What writing a race's recording did, for the caller to report: the files written, the error of the explicit file (a failure of it is an error exit) and the warnings of the last-race file (a courtesy: it only warns).
struct RecordingReport {
  std::vector<std::string> written;
  std::string error;
  std::vector<std::string> warnings;
};

// Writes the bytes of race number `number` to its files (`recordingPathOf` of the explicit path, and the last-race file). Failed `bytes` (the race could not be encoded) are reported the same way. No output of its own.
RecordingReport writeRecording(const RaceRecordings& recordings, std::uint32_t number, const core::Outcome<std::vector<std::uint8_t>>& bytes);

}  // namespace kamata::host

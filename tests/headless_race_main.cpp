// `kamata --race ... --headless` without the windowed program: the same parse, environment and headless run (host/race_command.h), for the hash tests where `kamata` is not built
// (macOS until K13 phase 3). The disc comes from KAMATA_DISC_FOLDER or KAMATA_DISC_CHD (resolveEnvironment); exit 77 (skipped) without one. Test-only: nothing ships it.
#include <cstdio>
#include <string_view>
#include <vector>

#include "host/options.h"
#include "host/prepared_race.h"
#include "host/race_command.h"

int main(int argc, char** argv) {
  using namespace kamata::host;
  const std::vector<std::string_view> args(argv + 1, argv + argc);
  auto line = parseCommandLine(args);
  if (!line.ok()) {
    std::fprintf(stderr, "kamata_headless_race: %s\n", line.error.c_str());
    return kRaceExitError;
  }
  RaceOptions run = line.value.options;
  if (!run.headless) {
    std::fprintf(stderr, "kamata_headless_race: runs --headless only\n");
    return kRaceExitError;
  }
  if (const auto environment = resolveEnvironment(run); !environment.ok()) {
    std::fprintf(stderr, "kamata_headless_race: %s\n", environment.error.c_str());
    return kRaceExitError;
  }
  if (const auto refused = checkDebugOptions(run); !refused.ok()) {
    std::fprintf(stderr, "kamata_headless_race: %s\n", refused.error.c_str());
    return kRaceExitError;
  }
  if (discPath(run).empty()) {
    std::printf("no disc (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD): skipped\n");
    return 77;
  }
  return runHeadlessRace(run);
}

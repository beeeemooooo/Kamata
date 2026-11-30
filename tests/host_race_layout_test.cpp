// The designed default race, run from the disc by the host's own session, hashed by the fields of the state and not by its bytes (tests/v1/layout_hash.h): each tick's field hash and
// events hash chained, as the replay hash is. It is the stored number of docs/BASELINES.md ("K3 G slice 3") and does not move when a record gets a member or its layout changes;
// a field added by a pull request is left out below until its own change reads it, as the walker's `skip` says. Skipped (77) without the disc: KAMATA_DISC_CHD or KAMATA_DISC_FOLDER.
//   host_race_layout_test [--expect <16 hex digits>] [--ticks N]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "core/hash.h"
#include "host/hash_chain.h"
#include "host/options.h"
#include "host/prepared_race.h"
#include "host/race_source.h"
#include "layout_hash.h"
#include "sim/events.h"

using namespace kamata;

int main(int argc, char** argv) {
  std::string expect;
  std::uint64_t ticks = host::kDefaultRaceTicks;
  for (int i = 1; i + 1 < argc; i += 2) {
    const std::string_view a = argv[i];
    if (a == "--expect") expect = argv[i + 1];
    else if (a == "--ticks") ticks = std::strtoull(argv[i + 1], nullptr, 10);
  }
  host::RaceOptions options;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto race = host::prepareRace(options, disc, clock);
  if (!race.ok()) {
    std::fprintf(stderr, "%s\n", race.error.c_str());
    return 1;
  }
  host::HashChain chain;
  for (std::uint64_t tick = 0; tick < ticks && tick < race.value.source.ticks(); ++tick) {
    const auto input = race.value.source.input(tick, std::nullopt);
    if (!input.ok()) {
      std::fprintf(stderr, "tick %llu: %s\n", static_cast<unsigned long long>(tick), input.error.c_str());
      return 1;
    }
    const auto hashes = race.value.session->step(input.value);
    if (!hashes.ok()) {
      std::fprintf(stderr, "%s\n", hashes.error.c_str());
      return 1;
    }
    // `Race::musicPause` (K3b B4) is left out for this reason: the designed race never pauses, so the field stays 0 for all 3,600 ticks, and its four bytes in the chain would move the stored number without saying anything
    // about the baseline's fields (the number stays what it was before the field came). The field is pinned where it is set: `host_race_pause_music`, `host_race_pause_oracle` and the replay hashes of the pausing races.
    chain.add(v1::layoutIndependentHash(race.value.session->state(), [](std::string_view label, std::string_view field) { return label == "race" && field == "musicPause"; }));
    chain.add(hashes.value.events);
  }
  const std::string hex = core::toHex16(chain.value());
  std::printf("layout-independent replay hash over %llu ticks: %s\n", static_cast<unsigned long long>(ticks), hex.c_str());
  if (!expect.empty() && expect != hex) {
    std::fprintf(stderr, "expected %s\n", expect.c_str());
    return 1;
  }
  return 0;
}

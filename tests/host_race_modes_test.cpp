// The races the host starts from its table (src/host/race_modes.h; K6 H1b): the first mode is the default race; every mode's start words are the oracle's recording's (the numbers below are read
// from the start blocks of the `k6-*` recordings, BASELINES "K6 H1b"); the direction, the time of day and the laps are where the mode's screen lets them be; and every mode (and the direction and times of day) is accepted by the
// loader and runs for 60 ticks in the simulation. Needs the user's disc for the runs (skipped after the words are checked, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER: exit code 77).
#include <array>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

#include "check.h"
#include "core/race_mode.h"
#include "host/default_race.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/race_modes.h"
#include "host/tick_step.h"
#include "load/race_selection.h"
#include "sanitizer_budget.h"

int g_failures = 0;

using namespace kamata;

namespace {

bool runsFor60Ticks(const host::RaceStart& start, const host::RaceOptions& options, const core::Clock& clock) {
  CHECK(load::validateSelection(start.selection).ok());
  CHECK(host::decodeRaceStart(host::encodeRaceStart(start)).ok());   // the two copies of the hub's words agree
  auto race = host::prepareRaceOf(start, host::Vibration::Off, options, host::discPath(options), clock);
  CHECK(race.ok());
  if (!race.ok()) {
    std::printf("the race of the choice did not load: %s\n", race.error.c_str());
    return false;
  }
  host::HashChain chain;
  for (std::uint64_t tick = 0; tick < 60; ++tick) {
    const host::TickResult stepped = host::stepTick(*race.value.session, race.value.source, tick, chain, std::nullopt, race.value.sound.get());
    CHECK(stepped.kind == host::TickKind::Stepped);
    if (stepped.kind != host::TickKind::Stepped) return false;
  }
  return true;
}

// What a recording's start block holds of a mode: the hub's words and the records.
struct Recorded {
  std::string_view slug;
  bool reverse;
  int timeOfDay;
  int mode, classWord, group, sub, cars, computers, players, laps, checkpoint, bestLap;
  std::array<int, 3> sections;
};

constexpr int kNone = 0x7FFFFFFF;
// From `k6-gp`, `k6-reverse`, `k6-evening`, `k6-night`, `k6-oval`, `k6-duel`, `k6-battle`, `k6-ta`, `k6-ta-reverse`, `k6-free`, `k6-trial99`, `k6-pacman`, `k6-two` and `k6-two-cw` (laps: the start block's 3, which the picker keeps
// where the mode lets the player choose them).
const Recorded kRecorded[] = {
    {"grand-prix", false, 0, 0, 0, 2, 0, 14, 13, 1, 3, 0, 59765, {kNone, kNone, kNone}},
    {"grand-prix", true, 0, 0, 0, 2, 0, 14, 13, 1, 3, 0, 59765, {kNone, kNone, kNone}},
    {"grand-prix", false, 1, 0, 0, 2, 1, 14, 13, 1, 3, 0, 59765, {kNone, kNone, kNone}},
    {"grand-prix", false, 2, 0, 0, 2, 2, 14, 13, 1, 3, 0, 59765, {kNone, kNone, kNone}},
    {"oval", false, 0, 0, 2, 5, 1, 14, 13, 1, 3, 1, 59765, {kNone, kNone, kNone}},
    {"duel", false, 0, 1, 0, 4, 0, 2, 1, 1, 3, 0, 75765, {kNone, kNone, kNone}},
    {"battle-royal", false, 0, 1, 4, 3, 1, 5, 4, 1, 3, 0, 75765, {kNone, kNone, kNone}},
    {"time-attack", false, 0, 2, 0, 2, 0, 1, 0, 1, 3, 0, 54765, {17733, 19222, 17810}},
    {"time-attack", true, 0, 2, 0, 2, 0, 1, 0, 1, 3, 0, 55765, {19188, 18905, 17672}},
    {"free-run", false, 0, 3, 0, 2, 0, 1, 0, 1, 3, 0, 54765, {kNone, kNone, kNone}},
    {"trial-99", false, 0, 4, 4, 0, 0, 14, 13, 1, 99, 1, 599999, {kNone, kNone, kNone}},
    {"pac-man", false, 0, 5, 4, 2, 0, 5, 4, 1, 3, 0, 55765, {kNone, kNone, kNone}},
    {"two-players", false, 0, 6, 0, 2, 0, 2, 0, 2, 3, 0, 54765, {kNone, kNone, kNone}},
    {"two-players-cars", false, 0, 6, 1, 2, 0, 6, 4, 2, 3, 0, 54765, {kNone, kNone, kNone}},
};

host::RaceStart startOf(const Recorded& r, int laps) { return host::raceStartOfMode(host::raceModes()[*host::raceModeIndexOf(r.slug)], r.reverse, r.timeOfDay, laps); }

void everyModeIsTheRecordingsStartBlock() {
  CHECK(host::raceModes().size() == 10);
  for (const host::RaceModeEntry& e : host::raceModes()) CHECK(e.cars == e.computerCars + e.players);   // the table's positional fields agree
  for (const Recorded& r : kRecorded) {
    CHECK(host::raceModeIndexOf(r.slug).has_value());
    const host::RaceStart s = startOf(r, 3);
    CHECK(core::word(s.selection.mode) == r.mode && core::word(s.config.mode) == r.mode);
    CHECK(s.selection.classWord == r.classWord && s.config.classWord == r.classWord);
    CHECK(s.selection.group == r.group && static_cast<int>(s.config.surfaceWord) == r.group && s.selection.courseSub == r.sub && s.config.courseSub == r.sub);
    CHECK(s.selection.reverse == r.reverse && (s.config.reverse != 0) == r.reverse);
    CHECK(s.selection.carCount == r.cars && s.config.carCount == r.cars && s.selection.computerCars == r.computers && s.selection.playerCount == r.players);
    CHECK(s.config.lapThreshold == r.laps && static_cast<int>(s.config.checkpointRace) == r.checkpoint && s.config.bestLap == r.bestLap);
    CHECK(s.config.bestSections[0] == r.sections[0] && s.config.bestSections[1] == r.sections[1] && s.config.bestSections[2] == r.sections[2]);
    CHECK(s.selection.difficulty == 1 && s.config.difficulty == 1 && s.selection.menuClass == 0 && s.selection.menuRound == 0);
    CHECK(load::validateSelection(s.selection).ok());
    CHECK(host::decodeRaceStart(host::encodeRaceStart(s)).ok());
  }
}

// What a mode's screen does not let the player choose is the mode's, whatever is asked; the laps stay in the mode's range.
void whatTheModeFixesIsTheModes() {
  const auto start = [](std::string_view slug, bool reverse, int timeOfDay, int laps) { return host::raceStartOfMode(host::raceModes()[*host::raceModeIndexOf(slug)], reverse, timeOfDay, laps); };
  CHECK(!start("duel", true, 2, 3).selection.reverse && start("duel", true, 2, 3).selection.courseSub == 0);
  CHECK(start("battle-royal", false, 0, 3).selection.courseSub == 1 && start("oval", false, 2, 9).selection.courseSub == 1 && start("oval", false, 2, 9).config.lapThreshold == 3);
  CHECK(start("trial-99", false, 0, 5).config.lapThreshold == 99 && start("free-run", false, 0, 7).config.lapThreshold == 3);
  CHECK(start("grand-prix", false, 0, 50).config.lapThreshold == 9 && start("pac-man", false, 0, 0).config.lapThreshold == 1);
  CHECK(start("time-attack", true, 1, 2).selection.reverse && start("time-attack", true, 1, 2).selection.courseSub == 1);
  CHECK(!host::raceModeIndexOf("pylon-challenge"));
  // A configuration the record table has no entry for (the reverse free run) starts from the named default, best lap 0 (register D1100); the forward one has the recording's word.
  CHECK(start("free-run", true, 0, 3).config.bestLap == 0 && start("free-run", false, 0, 3).config.bestLap == 54765);
}

}  // namespace

int main() {
  const host::RaceStart first = host::raceStartOfMode(host::raceModes()[0], false, 0, host::defaultRaceStart().config.lapThreshold);
  CHECK(host::encodeRaceStart(first) == host::encodeRaceStart(host::defaultRaceStart()));   // the first mode is the default race, word for word
  CHECK(host::raceModes()[0].slug == "grand-prix" && host::raceModes()[0].reverseAllowed && host::raceModes()[0].timeOfDayAllowed);
  everyModeIsTheRecordingsStartBlock();
  whatTheModeFixesIsTheModes();

  host::RaceOptions options;
  options.threads = 8;
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return g_failures == 0 ? 77 : 1;
  }
  const core::CounterClock clock;
  // Each run is a load (11 s under ASan) and 60 ticks. Under ASan the first row of each mode runs and the variants of a mode (the reverse course, the time of day, the other lap counts) are left out:
  // they load the same code with other words, which the release presets run.
  std::string_view lastSlug;
  for (const Recorded& r : kRecorded) {
    if (test::kSanitized && r.slug == lastSlug) continue;
    lastSlug = r.slug;
    runsFor60Ticks(startOf(r, 3), options, clock);
  }
  if (!test::kSanitized) {
    runsFor60Ticks(host::raceStartOfMode(host::raceModes()[0], false, 0, 1), options, clock);
    runsFor60Ticks(host::raceStartOfMode(host::raceModes()[0], false, 0, 9), options, clock);
  }
  test::announceShortForm("host_race_modes", "the first row of each of the ten modes runs; the reverse, time-of-day and lap-count variants are left out");
  return g_failures == 0 ? 0 : 1;
}

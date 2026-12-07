// The pause of the playable race at the oracle's own ticks, through the host (src/host/race_stage.h, tick_step.h; docs/behaviour/race-flow.md 1; docs/BASELINES.md "K5-A"): the recording of r4 (`KAMATA_R4_REPLAY`, the
// oracle's race of the course the game's owner drove) (3,470 ticks, carried on with idle pads to tick 3770) with a Start press written into its pad records at ticks 3600 and 3760 is the pad stream `k5-pause-a` was recorded from. Stepped by the stage (the host's rule for a race with no
// menu: a new Start press while paused resumes), the race pauses in tick 3600, holds for 159 ticks and resumes in tick 3760, and every word of `docs/research/k5-pause-trace.tsv` (the pause word, the wait, the pause's tick
// count, who paused, the three sound ramps' mutes) is the oracle's at each of the 172 ticks from 3599. Skipped, never passed, without the disc or the variable (exit code 77). No window, no device.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "check.h"
#include "core/replay.h"
#include "host/file_bytes.h"
#include "host/headless_run.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/pad_sample.h"

#ifndef KAMATA_K5_PAUSE_COUNTER
#error "the counter table's path is a compile definition of this test (tests/CMakeLists.txt)"
#endif
#ifndef KAMATA_K5_PAUSE_TABLE
#error "the table's path is a compile definition of this test (tests/CMakeLists.txt)"
#endif

int g_failures = 0;

using namespace kamata;

namespace {

struct Row {
  std::uint32_t tick, pressed, padsHeld, modeWait, pausedTicks, pauser, strength, mute[3];
};

std::vector<Row> readTable() {
  std::vector<Row> rows;
  std::ifstream in(KAMATA_K5_PAUSE_TABLE);
  std::string line;
  std::getline(in, line);   // the header
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    Row r{};
    fields >> r.tick >> r.pressed >> r.padsHeld >> r.modeWait >> r.pausedTicks >> r.pauser >> r.strength >> r.mute[0] >> r.mute[1] >> r.mute[2];
    if (fields) rows.push_back(r);
  }
  return rows;
}

// The oracle's tick counter 0x334AC0 per tick (docs/research/k5-pause-counter.tsv: tick, counter, tree): by tick.
std::vector<std::int32_t> readCounters(std::uint32_t first) {
  std::vector<std::int32_t> counters;
  std::ifstream in(KAMATA_K5_PAUSE_COUNTER);
  std::string line;
  std::getline(in, line);
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    std::uint32_t tick = 0;
    std::int32_t counter = 0;
    fields >> tick >> counter;
    if (fields && tick >= first) counters.push_back(counter);
  }
  return counters;
}

// The view facts hash of the pressed race over its 3,771 ticks (see the end of `main`).
constexpr std::uint64_t kPausingFactsHash = 0x24771b7804bc9ce2ull;   // 2026-12-07 (PR 616's pause-tick fix: the views run on the tick that begins the pause, as the game's frame handler does; the 172 oracle pause ticks still match): moved from 0xe2c95a46f309aa12 (msvc-release; docs/BASELINES.md "Pause-tick views"). Before: playtest 6 (2026-11-27): cars always at level 0 moved it from 0xe5ba28dd65acce91 to 0x5c61d8944498090d, then the scenery path jumps cut (not blended) to this (msvc-release; docs/BASELINES.md "Playtest 6"); before: ViewFacts 34 (D75: the version and one mix moved it; 0x08f0a6c9d459b8a1 at 32 and 33, same ticks, same replay; value at 34 measured on msvc-release, clang-cl and v0, see docs/BASELINES.md); version 32 first measured 2026-11-25 (msvc-release), also checked on clang-cl and in v0 (the facts do not depend on the compiler)

constexpr std::uint16_t kStart = 0x800;   // the pad word's Start bit

// The recording, carried on with idle pads (the last record with no button down: the oracle's workload went on past the recording the same way) to `length` ticks, with Start down in the records of the given ticks (player 0's pad),
// written to `path`.
bool withStartAt(const std::string& source, const std::vector<std::size_t>& ticks, std::size_t length, const std::string& path) {
  const auto bytes = host::readFileBytes(source);
  CHECK(bytes.ok());
  if (!bytes.ok()) return false;
  auto replay = core::decodeReplay(bytes.value);
  CHECK(replay.ok());
  if (!replay.ok()) return false;
  while (replay.value.tickCount() < length) {
    std::vector<std::uint8_t> last(replay.value.inputs.end() - static_cast<std::ptrdiff_t>(replay.value.tickBytes()), replay.value.inputs.end());
    const std::size_t first = replay.value.header.tick_record_size;   // the tick's own record (the pause byte) comes first
    for (std::size_t i = 0; i < first; ++i) last[i] = 0;
    for (std::size_t port = 0; port < replay.value.header.port_count; ++port) last[first + port * replay.value.header.record_size + 2] = last[first + port * replay.value.header.record_size + 3] = 0;
    replay.value.inputs.insert(replay.value.inputs.end(), last.begin(), last.end());
  }
  for (const std::size_t tick : ticks) {
    if (tick >= replay.value.tickCount()) return false;
    std::uint8_t* record = replay.value.inputs.data() + tick * replay.value.tickBytes() + replay.value.header.tick_record_size;   // port 0
    const std::uint16_t buttons = static_cast<std::uint16_t>(record[2] | (record[3] << 8)) | kStart;
    record[2] = static_cast<std::uint8_t>(buttons & 0xFF);
    record[3] = static_cast<std::uint8_t>(buttons >> 8);
  }
  // The file says each tick's pause choice (format 3, authoritative on replay): the second Start is a Resume, the one choice the oracle's menu made.
  if (replay.value.header.tick_record_size == 1) replay.value.inputs[ticks.back() * replay.value.tickBytes()] = 1;   // sim::PauseChoice::Resume
  const auto encoded = core::encodeReplay(replay.value);
  CHECK(encoded.ok());
  return encoded.ok() && host::writeFileBytes(path, encoded.value).ok();
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const char* r4 = std::getenv("KAMATA_R4_REPLAY");
  if (host::discPath(options).empty() || r4 == nullptr || *r4 == 0) {
    std::printf("no disc or no KAMATA_R4_REPLAY: skipped\n");
    return 77;
  }
  const std::vector<Row> rows = readTable();
  CHECK(rows.size() == 181);
  const std::vector<std::int32_t> counters = readCounters(3590);   // from tick 3590, as the rows
  CHECK(counters.size() == 182);
  std::int32_t counterBase = 0;
  const std::string pressed = (std::filesystem::temp_directory_path() / "kamata_r4_pause.krpl").string();
  if (!withStartAt(r4, {3600, 3760}, 3771, pressed)) return 1;
  options.replay = pressed;
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  host::RaceStage stage(std::move(prepared.value), nullptr, false);

  // Every tick from the start: the race runs unpaused to 3599, and from the oracle's first row its words are the table's.
  std::size_t compared = 0;
  for (std::uint64_t tick = 0; tick <= 3770; ++tick) {
    const host::TickResult stepped = stage.tick(std::nullopt, std::nullopt);
    CHECK(stepped.kind == host::TickKind::Stepped);
    if (stepped.kind != host::TickKind::Stepped) return 1;
    CHECK(stepped.paused == (tick >= 3600 && tick <= 3759));
    if (tick < 3590) continue;
    const Row& r = rows[static_cast<std::size_t>(tick - 3590)];
    CHECK(r.tick == tick);
    const sim::SimState& state = stage.session().state();
    if (tick >= 3599) {   // the first row the recording's race is running, unpaused, with no wait
      CHECK(state.race.padsHeld == r.padsHeld && state.race.modeWait == static_cast<std::int32_t>(r.modeWait) && state.race.pausedTicks == static_cast<std::int32_t>(r.pausedTicks) &&
            state.race.pauser == static_cast<std::int32_t>(r.pauser));
      for (std::size_t k = 0; k < 3; ++k) CHECK(state.sound.ramps[k].mutes == r.mute[k]);
      // The tick counter (a pause's first tick steps it, the frozen ticks and the resume tick do not) moves as the oracle's from the tick before the pause.
      const std::int32_t counter = stage.session().startSignal().counter;
      if (tick == 3599) counterBase = counter - counters[static_cast<std::size_t>(tick - 3590)];
      CHECK(counter - counterBase == counters[static_cast<std::size_t>(tick - 3590)]);
      ++compared;
    }
  }
  CHECK(compared == 172);
  std::printf("%zu ticks of the pause compared with the oracle's trace\n", compared);

  // The view facts of the same race through the headless run (the pause is 3600 to 3759: the start signal is not stepped while paused, so the animated props' choice is held), pinned: a change to the
  // paused signal (K3b B4) moves this number if it moves the facts of a pausing race.
  {
    auto fresh = host::prepareRace(options, host::discPath(options), clock);
    CHECK(fresh.ok());
    if (fresh.ok()) {
      const auto report = host::runHeadless(*fresh.value.session, *fresh.value.frames, fresh.value.source, 3771, clock);
      CHECK(report.ok());
      if (report.ok()) {
        CHECK(report.value.refusal.empty() && report.value.ticks == 3771);
        std::printf("the pausing race's view facts hash %016llx over %llu ticks\n", static_cast<unsigned long long>(report.value.factsHash), static_cast<unsigned long long>(report.value.ticks));
        CHECK(report.value.factsHash == kPausingFactsHash);
      }
    }
  }
  std::filesystem::remove(pressed);
  return g_failures == 0 ? 0 : 1;
}

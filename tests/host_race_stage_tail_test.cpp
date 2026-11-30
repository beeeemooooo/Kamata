// The race stage's tick tail on its worker (src/host/race_stage.h, tick_step.h; K10 deck pacing): a race stepped through `RaceStage::tick` (the critical part on the caller, the hashes and the sound's block on the
// worker) ends with the replay hash and the audio hash of the same race stepped by `stepTick` on one thread, and the joins hold: `replay()`, `sound()`, `close()` and the next tick see the tail of the last tick.
// Needs the user's disc (the designed default race, 90 ticks); skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER (exit code 77). No window and no device.
#include <cstdint>
#include <cstdio>
#include <optional>

#include "check.h"
#include "core/clock.h"
#include "host/prepared_race.h"
#include "host/race_failure.h"
#include "host/race_stage.h"
#include "host/tick_step.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint64_t kTicks = 90;

struct Ends {
  std::uint64_t replay = 0, audio = 0, soundTicks = 0, ticks = 0;
  bool hasSound = false;
};

std::optional<host::PreparedRace> prepare() {
  host::RaceOptions options;
  options.threads = 8;
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return std::nullopt;
  return std::move(prepared.value);
}

// The reference: every tick whole, on this thread.
bool runSynchronous(Ends& ends) {
  std::optional<host::PreparedRace> prepared = prepare();
  if (!prepared) return false;
  host::PreparedRace& race = *prepared;
  host::HashChain chain;
  for (std::uint64_t tick = 0; tick < kTicks; ++tick) CHECK(host::stepTick(*race.session, race.source, tick, chain, std::nullopt, race.sound.get()).kind == host::TickKind::Stepped);
  ends = {.replay = chain.value(), .audio = race.sound ? race.sound->hash() : 0, .soundTicks = race.sound ? race.sound->ticks() : 0, .ticks = kTicks, .hasSound = race.sound != nullptr};
  return true;
}

// The stage: the tail of each tick on its worker. `readEarly` reads the chain after every tick (a join each), else only at the end.
bool runStage(Ends& ends, bool readEarly) {
  std::optional<host::PreparedRace> prepared = prepare();
  if (!prepared) return false;
  host::RaceStage stage(std::move(*prepared), nullptr, false);
  for (std::uint64_t tick = 0; tick < kTicks; ++tick) {
    CHECK(stage.tick(std::nullopt, std::nullopt).kind == host::TickKind::Stepped);
    if (readEarly) CHECK(stage.replay().value() != 0);
  }
  stage.close();   // joins the last tick's tail
  ends = {.replay = stage.replay().value(), .audio = stage.sound() ? stage.sound()->hash() : 0, .soundTicks = stage.sound() ? stage.sound()->ticks() : 0, .ticks = stage.ticks(),
          .hasSound = stage.sound() != nullptr};
  return true;
}

}  // namespace

int main() {
  if (host::discPath({}).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  Ends sync, async, joined;
  if (!runSynchronous(sync) || !runStage(async, false) || !runStage(joined, true)) return 1;
  std::printf("host_race_stage_tail: %llu ticks, replay hash %016llx, audio hash %016llx (%llu blocks)%s\n", static_cast<unsigned long long>(sync.ticks), static_cast<unsigned long long>(sync.replay),
              static_cast<unsigned long long>(sync.audio), static_cast<unsigned long long>(sync.soundTicks), sync.hasSound ? "" : " (no sound in this race)");
  CHECK(sync.replay != 0 && sync.ticks == kTicks);
  CHECK(async.replay == sync.replay && async.audio == sync.audio && async.soundTicks == sync.soundTicks && async.ticks == kTicks);
  CHECK(joined.replay == sync.replay && joined.audio == sync.audio && joined.soundTicks == sync.soundTicks);
  CHECK(async.hasSound == sync.hasSound && (!sync.hasSound || sync.soundTicks == kTicks));
  return g_failures == 0 ? 0 : 1;
}

#include "host/race_command.h"

#include <algorithm>
#include <cstdio>
#include <string>

#include "core/hash.h"
#include "host/headless_run.h"
#include "host/prepared_race.h"
#include "host/steady_clock.h"
#include "host/view_presses.h"

namespace kamata::host {

namespace {

double seconds(core::Nanoseconds ns) { return static_cast<double>(ns) / 1e9; }

int fail(const std::string& message) {
  std::fprintf(stderr, "kamata: %s\n", message.c_str());
  return kRaceExitError;
}

void printReport(const HeadlessReport& r, const RaceSource& source, const RaceOptions& options) {
  const double perTick = r.ticks == 0 ? 0.0 : 1e3 / static_cast<double>(r.ticks);
  std::printf("%llu ticks run from the disc and %s; replay hash %s\n", static_cast<unsigned long long>(r.ticks), source.fromReplay() ? "the replay" : "the designed default race with idle pads",
              core::toHex16(r.replayHash).c_str());
  std::printf("view facts hash %s, %u frames built at %ux%u (alpha 1; %u ticks with no camera, the intro's), command stream hash %s\n", core::toHex16(r.factsHash).c_str(), r.frames,
              options.width, options.height, r.framesSkipped, core::toHex16(r.streamHash).c_str());
  std::printf("time per tick: simulation and facts %.3f ms, frame %.3f ms\n", seconds(r.simulationTime) * perTick, seconds(r.frameTime) * perTick);
}

}  // namespace

int runHeadlessRace(const RaceOptions& options) {
  const SteadyClock clock;
  auto race = prepareRace(options, discPath(options), clock);
  if (!race.ok()) return fail(race.error);
  std::printf("%s\n", describeLoad(race.value, options.threads).c_str());
  if (const core::Status presses = checkViewPresses(options.viewPressTicks, race.value.source, std::min(race.value.source.ticks(), options.maxTicks)); !presses.ok()) return fail(presses.error);

  const auto report = runHeadless(*race.value.session, *race.value.frames, race.value.source, options.maxTicks, clock, race.value.sound.get());
  if (!report.ok()) return fail(report.error);
  printReport(report.value, race.value.source, options);
  if (race.value.sound) std::printf("%s\n", race.value.sound->summary().c_str());
  return raceExitCode({report.value.refusal, false, report.value.ticks, report.value.replayHash, report.value.outcome}, options.expect);
}

int raceExitCode(const RaceVerdict& verdict, const std::string& expect) {
  if (!verdict.refusal.empty()) {
    std::fprintf(stderr, "kamata: the race stopped early: %s\n", verdict.refusal.c_str());
    return kRaceExitDifferent;
  }
  if (verdict.stoppedByUser) {
    std::fprintf(stderr, "kamata: stopped by the user after %llu ticks\n", static_cast<unsigned long long>(verdict.ticks));
    if (!expect.empty()) {
      std::fprintf(stderr, "kamata: the replay hash of a run that was ended early cannot be compared with the expected %s\n", expect.c_str());
      return kRaceExitDifferent;
    }
    return kRaceExitSame;
  }
  if (!expect.empty() && expect != core::toHex16(verdict.replayHash)) {
    std::fprintf(stderr, "kamata: the replay hash is %s, not the expected %s\n", core::toHex16(verdict.replayHash).c_str(), expect.c_str());
    return kRaceExitDifferent;
  }
  return kRaceExitSame;
}

}  // namespace kamata::host

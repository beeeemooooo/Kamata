#include "host/tick_step.h"

#include <string>

#include "sim/race_pause_stage.h"

namespace kamata::host {

std::optional<std::string> introEndMismatch(std::uint32_t declared, bool ended, std::uint64_t tick) {
  const std::uint64_t computed = tick + 1;   // the countdown starts with the tick after the one whose clock ended the flyover
  if ((ended && computed != declared) || (!ended && declared != 0 && computed == declared))
    return "the replay says the race starts its countdown at record " + std::to_string(declared) + ", the simulation " +
           (ended ? "starts it at record " + std::to_string(computed) : std::string("has not ended the flyover there"));
  return std::nullopt;
}

SoundReadBack soundReadBackFor(const RaceSource& source, std::uint64_t tick, const RaceSound* sound) {
  if (const std::optional<sim::SoundReport> given = source.soundReport(tick)) return {*given, {}};   // the driver's reply is the source's whole account of the sound: no progress of the streams
  return sound != nullptr ? sound->readBack() : SoundReadBack{};
}

sim::PauseInput pauseChoiceOfTick(const RaceSource& source, std::uint64_t tick, const sim::Race& race, const std::array<sim::Pad, sim::kPadCount>& pads, const sim::PadSamples& samples) {
  if (const std::optional<sim::PauseInput> recorded = source.pauseChoice(tick)) return *recorded;
  return sim::pauseChoiceFromPads(race, pads, samples);
}

TickResult stepTickCritical(RaceSession& session, const RaceSource& source, std::uint64_t tick, std::optional<ControlState> live, const RaceSound* sound, std::optional<sim::PauseInput> pause, std::optional<core::LiveSoundSteps> steps) {
  if (const sim::RaceOutcome outcome = session.outcome(); outcome != sim::RaceOutcome::Running) return {.kind = TickKind::Ended, .message = "the race ended", .outcome = outcome};
  auto input = source.input(tick, live);
  if (!input.ok()) return {.kind = TickKind::BadInput, .message = input.error};
  const SoundReadBack readBack = soundReadBackFor(source, tick, sound);
  input.value.soundReport = readBack.report;
  input.value.streamProgress = readBack.progress;
  input.value.pause = pause ? *pause : pauseChoiceOfTick(source, tick, session.state().race, session.state().pads, input.value.pads);
  std::optional<core::LiveSoundSteps> changed;   // the volumes the tick puts in force: the menu's, else the replay's record; the same tick on a replay as in the live race
  if (const std::optional<core::LiveSoundSteps> wanted = steps ? steps : source.soundSteps(tick); wanted && *wanted != session.soundSteps()) {
    if (const core::Status heard = session.useSoundSteps(*wanted); !heard.ok()) return {.kind = TickKind::Refused, .message = "the race's volumes: " + heard.error};
    changed = wanted;
  }
  const core::Status stepped = session.stepUnhashed(input.value);
  if (!stepped.ok()) return {.kind = TickKind::Refused, .message = stepped.error};
  if (source.fromReplay())
    if (auto mismatch = introEndMismatch(source.start().introTicks, session.introEnded(), tick)) return {.kind = TickKind::BadInput, .message = std::move(*mismatch)};
  const bool paused = sim::raceIsPaused(session.state().race);
  return {.kind = TickKind::Stepped,
          .pads = input.value.pads,
          .rumble = paused ? RumbleLevels{} : rumbleOf(session.state().pads[0]),
          .pause = input.value.pause,
          .soundSteps = changed,
          .paused = paused,
          .introEnded = session.introEnded()};
}

void runTickTail(const RaceSession& session, HashChain& replay, RaceSound* sound) {
  if (sound != nullptr) sound->step(session.events());
  const TickHashes hashes = session.hashes();
  replay.add(hashes.state);
  replay.add(hashes.events);
}

TickResult stepTick(RaceSession& session, const RaceSource& source, std::uint64_t tick, HashChain& replay, std::optional<ControlState> live, RaceSound* sound, std::optional<sim::PauseInput> pause, std::optional<core::LiveSoundSteps> steps) {
  TickResult result = stepTickCritical(session, source, tick, std::move(live), sound, pause, steps);
  if (result.kind == TickKind::Stepped) runTickTail(session, replay, sound);
  return result;
}

}  // namespace kamata::host

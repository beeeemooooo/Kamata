#include "host/race_source.h"

#include <utility>

#include "core/race_mode.h"

#include "host/control_script.h"
#include "host/controller_sample.h"
#include "host/default_race.h"
#include "host/file_bytes.h"

namespace kamata::host {

RaceSource RaceSource::designed(const RaceStart& start, const sim::PadSetups& setups) {
  RaceSource source;
  source.start_ = start;
  source.setups_ = setups;
  return source;
}

core::Outcome<RaceSource> RaceSource::open(const std::string& replayPath, Vibration vibration, const std::optional<RaceStart>& designed) {
  using Result = core::Outcome<RaceSource>;
  RaceSource source;
  if (replayPath.empty()) {
    source.start_ = designed ? *designed : defaultRaceStart();
    source.setups_ = defaultPadSetups(vibration);
    source.ticks_ = kDefaultRaceTicks;
    return Result::success(std::move(source));
  }
  const auto bytes = readFileBytes(replayPath);
  if (!bytes.ok()) return Result::failure("replay: " + bytes.error);
  auto opened = openPadDriverReplay(bytes.value);
  if (!opened.ok()) return Result::failure(replayPath + ": " + opened.error);
  source.start_ = opened.value.start;
  source.setups_ = opened.value.setups;
  source.ticks_ = opened.value.replay.tickCount();
  source.replay_ = std::make_shared<const PadDriverReplay>(std::move(opened.value));
  return Result::success(std::move(source));
}

RaceSource RaceSource::withSoundReports(std::vector<sim::SoundReport> reports) const {
  RaceSource out = *this;
  out.reports_ = std::make_shared<const std::vector<sim::SoundReport>>(std::move(reports));
  return out;
}

RaceSource RaceSource::withViewPresses(std::span<const std::uint64_t> ticks) const {
  RaceSource out = *this;
  out.viewPresses_.assign(ticks.begin(), ticks.end());
  return out;
}

bool RaceSource::viewHeld(std::uint64_t tick) const {
  for (const std::uint64_t press : viewPresses_)
    if (tick >= press && tick < press + kPressTicks) return true;
  return false;
}

RaceSource RaceSource::withCameraCycle(bool on) const {
  RaceSource out = *this;
  out.cameraCycle_ = on && replay_ == nullptr;   // never for a race that runs from a replay file: it must behave the same with and without the option
  return out;
}

RaceSource RaceSource::withExtraChaseCamera(bool on) const {
  RaceSource out = *this;
  if (replay_ == nullptr) out.start_.extraChaseCamera = on;
  return out;
}

std::optional<sim::PauseInput> RaceSource::pauseChoice(std::uint64_t tick) const { return replay_ != nullptr ? recordedPauseChoice(*replay_, static_cast<std::size_t>(tick)) : std::nullopt; }

std::optional<core::LiveSoundSteps> RaceSource::soundSteps(std::uint64_t tick) const { return replay_ != nullptr ? recordedSoundSteps(*replay_, static_cast<std::size_t>(tick)) : std::nullopt; }

std::optional<sim::SoundReport> RaceSource::soundReport(std::uint64_t tick) const {
  if (!reports_ || tick >= reports_->size()) return std::nullopt;
  return (*reports_)[static_cast<std::size_t>(tick)];
}

core::Outcome<sim::TickInput> RaceSource::input(std::uint64_t tick, std::optional<ControlState> live) const {
  const bool held = viewHeld(tick);   // a scripted press of the view button (none: false)
  if (replay_) {
    auto recorded = tickInputOf(*replay_, static_cast<std::size_t>(tick));
    if (recorded.ok() && held) pressViewButton(recorded.value.pads[0]);   // on top of the file's own pads
    return recorded;
  }
  ControlState controls = live.value_or(ControlState{});
  controls.triangle = controls.triangle || held;
  return core::Outcome<sim::TickInput>::success(liveInput(tick, controls));
}

sim::TickInput RaceSource::liveInput(std::uint64_t tick, std::optional<ControlState> live) const {
  return tickInput(start_, controllerSamples(live.value_or(ControlState{}), start_.config.mode == core::RaceMode::TwoPlayers), tick);
}

}  // namespace kamata::host

#include "sim/dev_win.h"

#include <algorithm>
#include <cstdint>

#include "core/race_mode.h"
#include "sim/bound_support.h"
#include "sim/lap_clock.h"
#include "sim/lap_times_stage.h"
#include "sim/race_flow_stage.h"
#include "sim/race_mode_rules.h"
#include "sim/race_outcome.h"
#include "sim/course_data.h"
#include "sim/rules_view.h"

namespace kamata::sim {

namespace {

bool endsByLaps(core::RaceMode mode) {
  return mode == core::RaceMode::GrandPrix || mode == core::RaceMode::Duel || mode == core::RaceMode::TimeAttack;
}

// The frames each lap the car has not driven is given: its completed laps' average, never below a minute.
std::int32_t paceFrames(const Race& race, std::int32_t completedLaps) {
  if (completedLaps <= 0) return kDevWinLapFrames;
  std::int64_t sum = 0;
  for (std::int32_t lap = 0; lap < completedLaps; ++lap) sum += race.lapFrames[lap_times_detail::lapSlot(lap + 1)];
  return std::max(kDevWinLapFrames, static_cast<std::int32_t>(sum / completedLaps));
}

}  // namespace

std::optional<std::string_view> devWinRace(SimState& state, const SimData& data) {
  Race& race = state.race;
  if (raceHasLeft(state)) return "the race has ended";
  if (raceIsPaused(race)) return "the race is paused";
  if (race.gameMode != kModeRacing || race.modeSeen != kModeRacing) return "the race is not running (the flyover, the countdown or the finish)";
  if (!endsByLaps(raceModeOf(race))) return "this mode has no finish by laps to win (Free Run, the 99 trial, the two-player race, Pac-Man)";
  if (race.playerCount != 1) return "the race has no single first player";

  Car& car = bound::poolCar(state, static_cast<std::uint32_t>(race.playerList[0]));
  const auto lap = static_cast<std::int32_t>(car.lap);
  const std::int32_t laps = race.lapThreshold;
  if (laps < 1) return "the race has no laps to finish";
  if (lap > laps) return "the car has finished its laps";
  if (static_cast<std::size_t>(laps) + 1 > lap_times_detail::lapLimit(race)) return "the race has more laps than the tables hold";

  const std::int32_t ring = CourseView(data.course).ring();
  if (ring <= 0) return "the course has no key ring";
  const float lapClockStep = data.constants.rules.lapClockStep;

  // The lap tables: the laps from the car's own to the last, so that the finish tick (which counts one frame to the last lap, then sums the laps) gives a race time of the laps' times.
  // (A car that has not crossed the start line has lap 0 and no frame counted: the first lap is its first.)
  const std::int32_t first = std::max(lap, 1);
  const std::int32_t pace = paceFrames(race, first - 1);
  for (std::int32_t each = first; each <= laps; ++each) {
    const std::size_t slot = lap_times_detail::lapSlot(each);
    std::int32_t frames = each == first ? std::max(race.lapFrames[slot], pace) : pace;
    if (each == laps) --frames;
    race.lapFrames[slot] = frames;
    race.lapMilliseconds[slot] = displayMilliseconds(frames, lapClockStep, 0);
  }

  // The key: whole rings forward (the same place on the course), to the last lap's line and a whole ring past every other car's key (one that has finished already moves in the same tick), so that the place is the first.
  std::int64_t need = static_cast<std::int64_t>(laps) * ring;
  for (std::int32_t each = 0; each < race.carCount; ++each) {
    const Car& other = bound::poolCar(state, race.allCars[static_cast<std::size_t>(each)]);
    if (&other != &car) need = std::max<std::int64_t>(need, static_cast<std::int64_t>(static_cast<std::int32_t>(other.trackKey)) + ring);
  }
  const std::int64_t have = std::min(static_cast<std::int32_t>(car.segmentKey), static_cast<std::int32_t>(car.trackKey));
  const std::int64_t rings = need > have ? (need - have + ring - 1) / ring : 0;
  const auto shift = static_cast<std::int32_t>(rings * ring);
  car.segmentKey = static_cast<std::uint32_t>(static_cast<std::int32_t>(car.segmentKey) + shift);
  car.trackKey = static_cast<std::uint32_t>(static_cast<std::int32_t>(car.trackKey) + shift);
  car.lap = static_cast<std::uint32_t>(laps);   // the last lap: the checkpoint step takes the car over the line in the next tick (its key is past it)
  return std::nullopt;
}

}  // namespace kamata::sim

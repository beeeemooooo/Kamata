#include "load/car_body_load.h"

#include <string>

#include "core/race_mode.h"
#include "sim/car_body.h"
#include "sim/computer_plan.h"
#include "sim/line_up.h"

namespace kamata::load {

core::Status loadCarBodies(const RaceSelection& selection, const GridEntries& entries, sim::SimData& data) {
  sim::Race race{};
  race.carCount = selection.carCount;
  if (!sim::lineUp(race, {selection.mode, selection.classWord, data.classCount})) return core::failed("the line-up of mode " + std::to_string(core::word(selection.mode)) + " does not fit the lists of the hub");
  if (race.playerCount != selection.playerCount)
    return core::failed("the hub names " + std::to_string(selection.playerCount) + " players, the line-up of mode " + std::to_string(core::word(selection.mode)) + " makes " + std::to_string(race.playerCount));
  if (race.carCount > selection.carCount || race.computerCount != selection.computerCars)
    return core::failed("the line-up of mode " + std::to_string(core::word(selection.mode)) + " makes " + std::to_string(race.carCount) + " cars with " + std::to_string(race.computerCount) + " computer cars, the hub names " + std::to_string(selection.carCount) + " and " + std::to_string(selection.computerCars) + " (the car models are loaded for the hub's count)");
  // The plan's draws only choose grid slots; the classes it names do not depend on them, so none is made here.
  const sim::ComputerPlan plan = sim::planComputers(selection.mode, selection.classWord, race.playerCount, race.computerCount, [] { return 0u; });
  if (plan.count != race.computerCount) return core::failed("the plan of the computer-driven cars makes " + std::to_string(plan.count) + ", the line-up " + std::to_string(race.computerCount));
  if (race.playerCount + plan.count > static_cast<std::int32_t>(data.carBodies.size())) return core::failed("the cars do not fit the pool");

  const auto modelOf = [&entries](std::int32_t number) { return entries[static_cast<std::size_t>(number)].model; };
  for (std::int32_t p = 0; p < race.playerCount; ++p) {
    const std::size_t at = sim::kClassSpecCount + static_cast<std::size_t>(p);
    const sim::CarBodyOrder order{p, modelOf(p), sim::specRef(at)};
    data.carBodies[static_cast<std::size_t>(p)] =
        sim::makePlayerBody(order, data.carModels[static_cast<std::size_t>(p)], data.specs[at], data.constants.creation,
        static_cast<std::uint32_t>(selection.players[static_cast<std::size_t>(p)].manual));
  }
  for (std::int32_t i = 0; i < plan.count; ++i) {
    const std::int32_t number = race.playerCount + i;
    const std::int32_t specIndex = plan.places[static_cast<std::size_t>(i)].specIndex;
    if (specIndex < 0 || static_cast<std::size_t>(specIndex) >= sim::kClassSpecCount)
      return core::failed("car " + std::to_string(number) + " is built from the class " + std::to_string(specIndex) + ", the table has " + std::to_string(sim::kClassSpecCount));
    const sim::CarBodyOrder order{number, modelOf(number), sim::specRef(static_cast<std::size_t>(specIndex))};
    data.carBodies[static_cast<std::size_t>(number)] = sim::makeComputerBody(
        order, data.carModels[static_cast<std::size_t>(number)], data.specs[static_cast<std::size_t>(specIndex)], data.constants.creation, selection.mode,
        [&data, specIndex] { return data.lineUp[static_cast<std::size_t>(specIndex)]; });
  }
  const auto bodyAt = [&data](std::uint32_t ref) -> sim::CarBody& { return data.carBodies[sim::poolIndexOfRef(ref)]; };
  if (!sim::assignRoles(race, selection.mode, bodyAt)) return core::failed("a list of the line-up names no car");
  return core::done();
}

}  // namespace kamata::load

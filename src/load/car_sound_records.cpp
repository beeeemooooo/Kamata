#include "load/car_sound_records.h"

#include <string>
#include <vector>

#include "sim/car_sound_identity.h"

namespace kamata::load {

core::Outcome<CarSoundRecords> carSoundRecordsOf(const RaceSelection& selection, const GridEntries& entries) {
  using Result = core::Outcome<CarSoundRecords>;
  if (selection.playerCount < 0 || selection.playerCount > static_cast<std::int32_t>(sim::kSoundPlayerRecords) || selection.computerCars < 0 ||
      sim::kSoundPlayerRecords + static_cast<std::size_t>(selection.computerCars) > sim::kEngineCars || static_cast<std::size_t>(selection.playerCount + selection.computerCars) > entries.size())
    return Result::failure("the cars' sound records: " + std::to_string(selection.playerCount) + " players and " + std::to_string(selection.computerCars) + " computer cars do not fit the " +
                           std::to_string(sim::kEngineCars) + " records");
  std::vector<sim::CarSoundPlayer> players;
  for (std::int32_t p = 0; p < selection.playerCount; ++p) {
    const PlayerMenu& menu = selection.players[static_cast<std::size_t>(p)];
    players.push_back({static_cast<std::uint8_t>(menu.carClass), static_cast<std::uint8_t>(menu.variant)});
  }
  std::vector<std::int32_t> models;
  for (std::int32_t c = 0; c < selection.computerCars; ++c) {
    const std::int32_t number = entries[static_cast<std::size_t>(selection.playerCount + c)].model;
    if (number < 0) return Result::failure("the cars' sound records: computer car " + std::to_string(c) + " has the model number " + std::to_string(number));
    models.push_back(number);
  }
  const auto identities = sim::carSoundIdentities(players, models);
  CarSoundRecords out;
  out.rangeSelector = static_cast<std::uint8_t>(selection.group);
  for (std::size_t car = 0; car < identities.size(); ++car) out.cars[car] = {identities[car].active != 0, identities[car].model, identities[car].carClass};
  return Result::success(out);
}

}  // namespace kamata::load

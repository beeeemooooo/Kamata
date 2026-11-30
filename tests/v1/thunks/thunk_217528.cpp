#include "car_effect_globals.h"
#include "sim/car_sound_identity.h"

namespace kamata::v1 {

// sim::carSoundIdentities (car_sound_identity.h), the part of 0x217528 that is arithmetic: the hub's player count (+0xAC) and computer count (+0xB0), the two bytes of each player's menu
// (+0xC0 and +0xC4, 0x70 a player) and the model number of each computer car's entry (+0x1A0, 0x20 a car, from the entry after the players'). The function also stores the range selector
// (the byte at the hub's +0x18, to 0x1E36810) and clears the first two records' active bytes; it stores a model and a class only for the cars that sound.
void thunk_217528(Call& call) {
  constexpr std::uint32_t kHub = 0x1DBFCE0, kRangeSelector = 0x1E36810;
  const std::int32_t players = call.readS32(kHub + 0xAC), computers = call.readS32(kHub + 0xB0);
  if (players < 0 || players > static_cast<std::int32_t>(sim::kSoundPlayerRecords) || computers < 0 || sim::kSoundPlayerRecords + static_cast<std::size_t>(computers) > sim::kEngineCars) {
    call.trap("a race of players and computer cars that the sound's 20 records do not hold");
    return;
  }
  std::array<sim::CarSoundPlayer, sim::kSoundPlayerRecords> menu{};
  for (std::int32_t p = 0; p < players; ++p) menu[static_cast<std::size_t>(p)] = {call.readU8(kHub + 0xC0 + 0x70u * static_cast<std::uint32_t>(p)), call.readU8(kHub + 0xC4 + 0x70u * static_cast<std::uint32_t>(p))};
  std::array<std::int32_t, sim::kEngineCars> models{};
  for (std::int32_t c = 0; c < computers; ++c) models[static_cast<std::size_t>(c)] = call.readS32(kHub + 0x1A0 + 0x20u * static_cast<std::uint32_t>(players + c));
  const auto identities = sim::carSoundIdentities(std::span<const sim::CarSoundPlayer>(menu.data(), static_cast<std::size_t>(players)),
                                                   std::span<const std::int32_t>(models.data(), static_cast<std::size_t>(computers)));
  call.writeU8(kRangeSelector, call.readU8(kHub + 0x18));
  for (std::size_t car = 0; car < identities.size(); ++car) {
    const std::uint32_t record = globals::kSoundRecords + static_cast<std::uint32_t>(car) * globals::kSoundRecordBytes;
    if (car < sim::kSoundPlayerRecords || identities[car].active != 0) call.writeU8(record, identities[car].active);
    if (identities[car].active == 0) continue;
    call.writeU8(record + 1, identities[car].model);
    call.writeU8(record + 2, identities[car].carClass);
  }
}

}  // namespace kamata::v1

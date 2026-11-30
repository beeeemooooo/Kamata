#include "host/menu_live_pads.h"

#include "host/default_race.h"
#include "sim/pad_setup.h"

namespace kamata::host {

core::LivePadSetups menuLivePadConfig() {
  const sim::PadSetups setups = defaultPadSetups(Vibration::Off);   // the vibration is the race's switch, not the menus'
  core::LivePadSetups bytes{};
  for (std::size_t player = 0; player < setups.size(); ++player) {
    const auto record = sim::padSetupToRecord(setups[player]);
    for (std::size_t i = 0; i < record.size(); ++i) bytes[player * sim::kPadSetupBytes + i] = record[i];
  }
  return bytes;
}

}  // namespace kamata::host

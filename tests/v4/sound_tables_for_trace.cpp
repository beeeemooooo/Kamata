#include "v4/sound_tables_for_trace.h"

#include <cstdlib>
#include <variant>

#include "load/disc_game.h"
#include "v4/captured_image.h"
#include "sim/race_mode_rules.h"

namespace kamata::v4 {
namespace {
constexpr std::uint32_t kCarsSound = 0x29F990, kTree = 0x2045E8;
}

TraceSoundTables soundTablesForTrace(const oracle_import::OracleSoundTrace& trace, std::int32_t mode) {
  TraceSoundTables out;
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty()) {
    out.skip = "no disc named (KAMATA_DISC_FOLDER or KAMATA_DISC_CHD): the cars' engines and constants come from it";
    return out;
  }
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) {
    out.error = game.error;
    return out;
  }
  load::SoundLoadRequest request{.mode = sim::checkedRaceMode(mode)};
  for (const oracle_import::OracleSoundTick& tick : trace.ticks) {
    bool found = false, inRace = false;
    for (const oracle_import::OracleSoundRecord& record : tick.records)
      if (const auto* mark = std::get_if<oracle_import::OracleSoundMark>(&record)) inRace = inRace || mark->address == kTree;
    if (!inRace) continue;
    for (const oracle_import::OracleSoundRecord& record : tick.records) {
      const auto* entry = std::get_if<oracle_import::OracleSoundEntryState>(&record);
      if (entry == nullptr || entry->function != kCarsSound) continue;
      CapturedImage image;
      if (!image.lay(*entry)) break;
      for (std::size_t car = 0; car < request.engineCars.size(); ++car) {
        const std::uint32_t at = v1::car_sound_memory::recordAt(static_cast<std::uint32_t>(car));
        request.engineCars[car] = {image.byte(at) != 0, image.byte(at + 1), image.byte(at + 2)};
      }
      found = true;
      break;
    }
    if (found) break;
  }
  auto made = game.value->soundData(request);
  if (!made.ok()) {
    out.error = "the sound tables: " + made.error;
    return out;
  }
  out.data = std::move(made.value);
  return out;
}

}  // namespace kamata::v4

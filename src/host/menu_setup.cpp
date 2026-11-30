#include "host/menu_setup.h"

#include <string>

#include "career/slot_scan.h"
#include "host/menu_record_defaults.h"

namespace kamata::host {

core::Outcome<std::unique_ptr<MenuSetup>> makeMenuSetup(const RaceOptions& options, const std::string& disc, const std::string& storePath, std::stop_token stop) {
  using Result = core::Outcome<std::unique_ptr<MenuSetup>>;
  auto data = MenuData::make(disc, options.threads, std::move(stop));   // the art's sources on the run's threads (--threads, else kamata.ini's for a run played by hand: auto, the processor's count at most 8; else 8)
  if (!data.ok()) return Result::failure(data.error);
  auto setup = std::make_unique<MenuSetup>();
  setup->data = std::move(data.value);
  const std::string& path = options.save.empty() ? storePath : options.save;
  if (!path.empty()) setup->store = std::make_unique<FileSaveStore>(path);
  setup->loaded = "a fresh record";
  const auto take = [&setup](const career::Record& record, std::string from) {   // a loaded career: the menus put it back after their first tick
    setup->record = record;
    setup->loaded = std::move(from);
    setup->recordLoaded = true;
  };
  if (!options.save.empty()) {
    auto loaded = setup->store->load(0);
    if (!loaded.ok()) return Result::failure("--save " + options.save + ": " + loaded.error);
    take(loaded.value, options.save);
  } else if (setup->store) {
    // The player's own career file: the career it continues is loaded, as if the player had loaded it, so the main menu starts on Continue (`career::careerToContinue`). One that fails to load
    // leaves a fresh record, and the log line says why (the load screen offers the repair). The new record's template stays the game's: New Entry is a fresh career.
    const career::CareerToContinue continued = career::careerToContinue(*setup->store);
    if (continued.career) take(continued.career->record, path + " (entry " + std::to_string(continued.career->slot + 1) + ")");
    else if (!continued.problem.empty()) setup->loaded = "a fresh record (" + path + ", " + continued.problem + ")";
  }
  // The new record's defaults: the game's initialiser `0x27A3E8`, ported, over the tables and constants this executable holds (K8 C3, D1444). An executable that is not the release's is refused here, not run with wrong defaults.
  const auto made = gameRecordDefaults(setup->data->image, setup->data->game->release());
  if (!made.ok()) return Result::failure(made.error);
  setup->data->tables->useRecordDefaults(menuRecordDefaults(made.value, options.save.empty() ? nullptr : &setup->record));
  return Result::success(std::move(setup));
}

}  // namespace kamata::host

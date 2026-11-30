#pragma once
// Everything a `--menus` run reads before it starts (K8 H0): the menus' data of the user's game (`MenuData`, the 18 seconds of pictures), the career record the menus show and the store it came from. The windowed run and
// the menus' shot make the same one, so what the shot shows is what the window runs.
//
// The record: `--save <file>` loads slot 0 of that Kamata career file (a preset: `kamatatool save-presets`); with no `--save`, the first saved career of the store's file (`career::careerToContinue`: the windowed run
// starts on Continue, owner playtest 6); with neither a fresh record (all zero: no entry, so Continue is refused and New Entry is the way on). The new
// record's defaults (record times, names, flags; `career::RecordDefaults`) are the game's initialiser `0x27A3E8` ported over the executable's tables (`host/menu_record_defaults.h`, K8 C3); an executable the release row does not
// match fails the setup.
// The store is a `FileSaveStore` over the save file (`--save`, else `storePath`, the user's folder); it is lent to the screens as `MenuContext::store` (K8 H1): the name entry's save question writes it when answered YES (in the windowed run that is the player's real career file, or `--save`'s file; the shot has none unless `--save`); the card screens are not ported.
#include <memory>
#include <stop_token>
#include <string>

#include "career/record.h"
#include "core/outcome.h"
#include "host/file_save_store.h"
#include "host/menu_data.h"
#include "host/options.h"

namespace kamata::host {

struct MenuSetup {
  std::unique_ptr<MenuData> data;
  career::Record record{};
  std::unique_ptr<FileSaveStore> store;
  std::string loaded;   // what the record came from, for the log: "a fresh record" or the file's path
  bool recordLoaded = false;   // `record` is a loaded career (`--save`'s, or the store's first): the menus put it back after their first tick (`MenuFlowScreen::Parts::recordLoaded`, K8 F1 D1880)
};

// `disc` is the disc path (`discPath(options)`), `storePath` the user's career file (empty: no store). Fails, saying why, for a disc the menus cannot be read from or a save file that cannot be loaded.
// `stop` ends the pictures' build early (a failure): the windowed run makes the setup on a worker while the screens before the menus run (fast boot).
core::Outcome<std::unique_ptr<MenuSetup>> makeMenuSetup(const RaceOptions& options, const std::string& disc, const std::string& storePath, std::stop_token stop = {});

}  // namespace kamata::host

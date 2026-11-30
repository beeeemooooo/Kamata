#include "load/entry_reader.h"

#include "assets/game_files.h"

namespace kamata::load {

EntryReader archiveEntryReader(assets::GameFiles& game) {
  return [&game](std::uint32_t entry) { return game.archive().readUnpacked(entry); };
}

}  // namespace kamata::load

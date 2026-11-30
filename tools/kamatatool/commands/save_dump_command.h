#pragma once
#include <span>
#include <string_view>

namespace kamata::tool {

// save-dump <file>: reads the game's 27,104-byte save or Kamata's career file and prints its structure as counts (the slots used, their progress and
// unlock counts) and whether the game's file round-trips through the codec. Never prints a name or a time: the saves are personal. Exit 0 read (and, for the game's file, byte-equal), 1 the round trip differs, 2 error.
int runSaveDump(std::span<const std::string_view> args);

// save-presets <folder>: writes the four career presets (new, mid, all, ending) as `preset-<name>.sav` (the game's file) and `preset-<name>.kcar` (Kamata's),
// with plain defaults. Exit 0 written, 2 error.
int runSavePresets(std::span<const std::string_view> args);

// save-import <game save> <career file>: writes the game's 27,104-byte save (a card's data file) as Kamata's career file (`host::importGameSave`), for a scratch career to lend `kamata --save` (K8 G1: the garage's
// pictures from the W15 walks' card). Never writes over an existing file. Exit 0 written, 2 error.
int runSaveImport(std::span<const std::string_view> args);

}  // namespace kamata::tool

#pragma once
// The menus' flat models (docs/formats/MENU_MODELS.md): the discs and rings `0x24C0D0(table, index, mode)` draws on the class and round screen (the round dots, the ring round the class name). `0x24C0D0` is a
// plain jump to `0x258CD8`, the glyph draw of the 3D letters, so a model is a mesh in the letters' layout (`MenuLetterGlyph`: untextured Gouraud triangle strips, corners in sixteenths of the model's unit);
// the table is the pack the menus' loader (`0x24C838` state 5, list `0x306C00`) stores at `0x1E30880`, the entry `MenuRelease::blockEntries[1]` names. Plain CPU data, read at load from the user's disc.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/menu/menu_letters.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::size_t kModelBlockIndex = 1;   // which of `MenuRelease::blockEntries` holds the models (the loader's second entry, stored at `0x1E30880`) [observed @ 0x24CA3C to 0x24CAA0]

struct MenuModels {
  std::uint32_t entry = 0;                   // the archive entry the meshes come from
  float verticalSqueeze = 0.0f;              // the flat draw's y factor (0.92), the word at gp - 0x725C (`kLetterSqueezeBelowGlobalPointer`), as the letters' draw uses it
  std::vector<MenuLetterGlyph> meshes;       // by the call's index (`table[index + 1]` of the relocated pack): 0 a filled disc, 1 to 3 rings (3 the thin one, radius 1421 to 1536), 4 to 7 shapes at x 2455 and beyond
};

// Reads every section of the models' entry as a mesh. Fails, saying which, for an entry that does not read.
core::Outcome<MenuModels> readMenuModels(GameFiles& game, const ExecutableImage& image);

}  // namespace kamata::assets

#pragma once
// The menus' 3D letters (docs/formats/MENU_LETTERS.md): the glyph meshes `0x259420(string, mode)` draws ("NEW  ENTRY" at the name entry, the team name, "FIARO" and "OK" at car select) and the
// advance tables its cursor moves by. A font is the mode's high half (`mode >> 16`); the menus' loader gives the fonts 0, 2 and 3 a pack of 94 meshes each (entries 511 to 513), the advance tables
// are the executable's (0x5F floats a font, five fonts). A glyph is untextured Gouraud-shaded triangle strips (no UVs), each vertex a position in sixteenths of a unit and a colour index the call's
// mode offsets into the colour table (`MenuColours`). Plain CPU data, read at load from the user's disc and executable.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "core/outcome.h"

namespace kamata::assets {

inline constexpr std::uint32_t kLetterGlyphs = 0x5E;                     // the characters `!` to `~` (character - 0x21); the space has no glyph and only advances
inline constexpr std::uint32_t kLetterAdvances = kLetterGlyphs + 1;      // character - 0x20, the space included
inline constexpr std::int32_t kLetterFontSlots = 5;                      // the advance tables (fonts 0 to 4) and the slots of the mesh table at `0x1E30B08`
inline constexpr std::uint32_t kLetterAdvanceStride = 0x17C;             // bytes from one font's advance table to the next (0x5F floats)
inline constexpr std::array<std::int32_t, 3> kLetterMeshSlots = {0, 2, 3};   // the slots state 6 stores the loaded entries in, in load order (`0x24CAAC`)
inline constexpr std::uint32_t kLetterTerminatorBack = 0x80;             // the word the width routine `0x2596B8` reads for a string's NUL: 32 words before the font's table (D352)
// Code constants of `0x259420` and `0x2589B8` [observed], for the layout that uses the tables: the cursor moves by `(advance[c] + advance[next] + constant) * scale * unit` (font 4: its own
// constant), the width routine sums `(advance + half constant) * scale / 16`. A vertex's y squeeze is a data word, `MenuLetters::verticalSqueeze`.
inline constexpr float kLetterAdvanceConstant = 180.0f, kLetterAdvanceUnit = 0.03125f;
inline constexpr std::uint32_t kLetterSqueezeBelowGlobalPointer = 0x725C;   // `0x2589B8` puts the word at gp - 0x725C in its squeeze matrix's y (0.92)

// One corner as the pack holds it: the position in sixteenths of the glyph's unit (x right, y down with the baseline at 0, z 0 in every glyph of the disc) and the colour index (64 in every glyph
// of the disc; the draw adds the mode's bits 8 to 15 and reads that word of the colour table).
struct MenuLetterCorner {
  std::int16_t x = 0, y = 0, z = 0;
  std::uint16_t colourIndex = 0;
};

// A triangle of a strip: corners i, i + 1, i + 2 of the strip, in the order the chip receives them (no culling: the winding alternates).
struct MenuLetterTriangle {
  std::array<MenuLetterCorner, 3> corners{};
};

struct MenuLetterGlyph {
  std::uint32_t strips = 0;
  std::vector<MenuLetterTriangle> triangles;   // the strips' triangles, strip after strip (the first strip at the back)
};

struct MenuLetterFont {
  std::uint32_t entry = 0;                         // the archive entry of its meshes, 0 for a slot the menus' loader leaves (1 and 4)
  std::vector<MenuLetterGlyph> glyphs;             // by character - 0x21; empty for a slot with no meshes
  std::array<float, kLetterAdvances> advance{};    // by character - 0x20
  float terminatorAdvance = 0.0f;                  // the word `0x2596B8` reads for the NUL (`kLetterTerminatorBack` before the table)
};

struct MenuLetters {
  std::array<MenuLetterFont, kLetterFontSlots> fonts{};   // by font number (`mode >> 16`)
  float verticalSqueeze = 0.0f;                            // the y of the squeeze matrix (0.92): a vertex's y is multiplied by it before the pose turns it
};

// The meshes of a pack of any count in the same layout (a section each): the letters' packs have 94, the menus' round models (menu_models.h) 8. Fails, saying which mesh and why, for a pack or a mesh that
// does not read.
core::Outcome<std::vector<MenuLetterGlyph>> readMenuMeshPack(std::span<const std::uint8_t> pack);

// The 94 glyph meshes of one letter pack (an R5 pack of `kLetterGlyphs` sections, each in the HUD's mesh layout, `readHudMesh`). Fails, saying which glyph and why, for a pack of another count or a
// mesh that does not read.
core::Outcome<std::vector<MenuLetterGlyph>> readMenuLetterGlyphs(std::span<const std::uint8_t> pack);

// The advance tables of the five fonts from `hud.meshAdvances` (and each font's terminator word), and the meshes of the entries the menus' loader stores in the slots `kLetterMeshSlots`.
core::Outcome<MenuLetters> readMenuLetters(GameFiles& game, const ExecutableImage& image);

// The glyph `0x258CD8` takes for `character` in `font`: null for the space (the routine draws nothing for it). Fails for a font with no meshes or a character outside 0x20 to 0x7E (the routine
// would index past its table).
core::Outcome<const MenuLetterGlyph*> menuLetterGlyph(const MenuLetters& letters, std::int32_t font, char character);

}  // namespace kamata::assets

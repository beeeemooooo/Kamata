#pragma once
// What the menu layer's test and the trace player share (U0b): the oracle's calls of a tick as the kit's `view::MenuCallFrame`, the art in the builder's terms from the user's executable and the pictures,
// and the text lookup over the executable. Test support: the host will own the real conversions when the screens are ported (it has the frames from the kit, not from a trace).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/menu/menu_art.h"
#include "assets/menu/menu_letters.h"
#include "menu/trace_reader.h"
#include "render/menu/menu_layer.h"
#include "render/menu/menu_layer_art.h"
#include "view/menu_calls.h"

namespace kamata::render_menu_test {

// The ticks of `trace` whose counter is in [from, to], each as one frame: the calls of the logged primitives made by the main loop, in order, with the call site as `site` and `index` counting per (primitive, site).
// A string argument that is a stack address takes the bytes of the trace's pointer read (version 2) as the frame's own text, or, in a version 1 trace that holds none, becomes a stack-copy word whose text the lookup cannot find; a fill takes its rectangle from the pointer read (none in version 1). False with a message
// when the trace cannot be read or logs a primitive the frame has no enumerator for.
bool framesOfTrace(const menutest::MenuTrace& trace, std::uint32_t from, std::uint32_t to, std::vector<view::MenuCallFrame>& frames, std::string& error);

// The sprite and font geometry from the executable alone (no pictures): every sprite and font has a texture id that stands for its picture. What the layout test needs.
bool layerArtFromExecutable(const assets::ExecutableImage& image, const assets::ReleaseInfo& release, render::menu::MenuLayerArt& art, std::string& error);

// The art with the real pictures: a sprite takes its picture from the first source that wrote it (`pictures` of `MenuArt`), `sheets` of the art are the textures `kFirstHudTexture + index`.
// `loaded` is the archive entries the screen has loaded, the most recent last (`loadedEntriesOfTrace`): of the sources that write a sprite's cell, the one whose entry was loaded last is its picture, else the first.
render::menu::MenuLayerArt layerArtFromMenuArt(const assets::MenuArt& menuArt, const std::vector<std::uint32_t>& loaded = {});

// The entries the screen's loads (`0x274120(first entry, count, heap)`) had in memory at the end of `tick`: a load into a heap replaces the earlier load into the same heap. In the order of their loads, the latest last.
bool loadedEntriesOfTrace(const menutest::MenuTrace& trace, std::uint32_t tick, std::vector<std::uint32_t>& entries, std::string& error);

// The words of the dot lattice at the end of tick `tick`: the camera blocks `0x1DE0CB0` and `0x1DE0E10`, the lattice block `*0x335030` and the colour table's entry `0x7D`, from a trace that logs them (version 4). False when the
// trace does not hold them.
// The 3D letters' art from the reader's data and the colour table's words (plain data for the builder).
render::menu::MenuLettersArt lettersArtOf(const assets::MenuLetters& letters, const assets::MenuColours& colours);

// The trace holds a 3D-letters call's string and mode but not its pose (the game's record `0x368500`, written by the screen's code before the call). For the one caller read so far, the name entry's title
// (`0x283C80`, site `0x283CF4`: centred at x 320, y 29, scale 0.5098 = the float at gp - 0x6E6C), the pose is written into the call's `extra[0..2]`; any other caller keeps none and the builder counts it.
void addTitleLettersPose(view::MenuCallFrame& frame, const render::menu::MenuLettersArt& letters, const render::menu::MenuTextLookup& lookup);

struct LatticeInputs {
  render::menu::LatticeWords words;
};
bool latticeWordsOfTrace(const menutest::MenuTrace& trace, std::uint32_t tick, render::menu::LatticeWords& words, std::string& error);

// The text of a tagged string word from the executable: an address, a stack copy of an address, an inline literal (`readInlineLabel`); a stack address of the trace has no text and gives an empty string.
render::menu::MenuTextLookup textLookup(const assets::ExecutableImage& image);

}  // namespace kamata::render_menu_test

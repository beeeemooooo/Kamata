#pragma once
// A screen's resource load (`0x274120(first entry, count, heap)`): logged by the oracle, so the call is compared; what it returns (2 started, 0 busy, 1 done) is the loader's answer, `MenuServices::loader`
// (`LoaderFn::ResourceLoad`, answered from the trace in the test module). Added by U1a under `kit/ext`, to be folded into the kit.
#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu {

int resourceLoad(MenuKit& kit, Site site, int firstEntry, int count, int heap);

// The scratchpad text word: the game draws some text from a buffer in its scratchpad (address 0x70000000), which the oracle logs as that address. The call's `extra` then carries what the buffer held: [0] the
// tagged source text (`view::text_ref`), [1] how many characters of it are in the buffer (the buffer is the source cut to that many), [2] and [3] are unused. The word of the call is the buffer's address plus `offset`:
// a text of several lines is drawn line by line from the address after each line's end (`0x24A388` passes the buffer's address moved on), so the builder takes the text from `offset` to the line's end (a byte 10) or the
// buffer's end (U1c, docs/status/k8/u1c.md section 3).
inline constexpr std::uint32_t kFastBufferText = view::text_ref::kScratchBase;
void scratchText(MenuKit& kit, Site site, int font, int x, int y, std::uint32_t sourceText, int characters, std::uint32_t colour, int offset = 0);
// The width of the scratchpad text (`0x250788(font, 0x70000000 + offset)`): the call is made and compared; the width itself needs the font table, which only the executable's own strings have a reader for, so it is 0.
int scratchTextWidth(MenuKit& kit, Site site, int font, std::uint32_t sourceText, int characters, int offset = 0);

}  // namespace kamata::ui::menu

#pragma once
// The dispatcher's prelude (`0x24EF48`'s first switch on the prelude word `0x1E3080C`, docs/behaviour/menus.md 2): the fixed picture and the text strip a screen asks for by setting the word. Cases: 1 the picture,
// 2 the help-text strip (`0x250F28`, the text id in `0x1E3083C`) then the picture, 3 the profile strip (`0x274588`) then the picture, 4 both strips then the picture; any other value draws nothing.
// Added by U1a under `kit/ext` (docs/status/k8/requests/u1a-prelude.md): the machine calls it where it used to return `Unported`. The profile strip (`MenuKit::profileStrip`, cases 3 and 4) and the picture with the
// button-hint strip (`MenuKit::picture`) are the kit's own (K3, docs/status/k8/k3.md); the help strip's packet is still one direct packet.
#include "ui/menu/kit/menu_kit.h"

#include <cstdint>

namespace kamata::ui::menu {

// The prelude word's values (the cases above).
inline constexpr std::uint8_t kPreludeNone = 0, kPreludePicture = 1, kPreludeHelpStrip = 2, kPreludeProfile = 3, kPreludeProfileAndHelp = 4;

// Draws the prelude of the current prelude word, every case 0 to 4 (any other value draws nothing). False would mean a case that is not ported: none is left.
bool drawPrelude(MenuKit& kit);

}  // namespace kamata::ui::menu

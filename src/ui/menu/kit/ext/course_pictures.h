#pragma once
// K8 U6: `0x277860(a, b, c, d, flag)`, the course pictures behind the mode pages (the duel pairing, the course list, the rankings): a dark band, the two course pictures cross-faded by the page's counter
// (`0x1E3081C`), the two time-of-day pictures, the full-screen wash and, when `flag` is 0, the 10 by 8 tiles that turn with the frame counter. A free function over `MenuKit&`, shared by the screens that call it
// (walks W23 and W24 prove its calls). The texture sends `0x21F980` it makes are not logged by the oracle: they are recorded as the layer builder's batch closers (`kit/ext/race_helpers.h`).
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"

namespace kamata::ui::menu::kit::ext {

// The five arguments of the original, signed (a negative one leaves its picture out). `site` is the call's return address in the caller (the function has no tail call: its own sites are constants).
void coursePictures(MenuKit& kit, std::int32_t courseA, std::int32_t courseB, std::int32_t timeA, std::int32_t timeB, std::int32_t withoutTiles);

}  // namespace kamata::ui::menu::kit::ext

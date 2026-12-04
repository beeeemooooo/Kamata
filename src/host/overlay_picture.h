#pragma once
// The settings menu's picture as the loop hands it to the sink (ours, docs/SETTINGS_PLAN.md 2.1, piece S3): the calls of the page (`view::MenuCallFrame`, made by the ui layer's `drawPage`), the conversion to a layer
// for the output's width (`MenuLayers`) and the recorder that draws it, all the overlay's own, so that it needs no screen and no menus loaded behind it. The loop asks the source once a picture, after the picture of the
// screen, the race or the demo is drawn, and the sink draws the page over what the target holds, on every path. This is not the race's pause overlay (`RacePicture::gameOverlay`): that one is a screen of the game.
#include <optional>

#include "view/menu_calls.h"

namespace kamata::render {
class MenuRecorder;
}

namespace kamata::host {

class MenuLayers;

struct OverlayPicture {
  const view::MenuCallFrame* frame = nullptr;
  const MenuLayers* layers = nullptr;
  render::MenuRecorder* recorder = nullptr;
  bool changed = false;   // the page differs from the last picture's: the layer is built again, else the last one is drawn again
};

class OverlaySource {
 public:
  virtual ~OverlaySource() = default;
  // The page to draw over this picture, or none (the menu is closed, or its pictures are not ready yet).
  virtual std::optional<OverlayPicture> overlay() = 0;
};

}  // namespace kamata::host

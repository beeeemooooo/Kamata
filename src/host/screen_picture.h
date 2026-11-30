#pragma once
// The picture of the screen in front, as the loop hands it from the screen to the sink (register D522; it replaces the logo's own hand-over of D496, which said a third screen with a picture would make
// this a pattern): which screen it is and its last tick as plain data (`view::LogoFrame`, `view::TitleFrame`, `view::LoadingFrame`, `view::CinematicFrame`), which the renderer draws. A screen that draws implements `ScreenPictureSource`; the
// lead-in asks the one of the mode in front, the loop passes what it gets to `FrameSink::drawScreen`, and neither knows the screen that made it. A new screen with a picture adds its frame to the variant (the demo's is facts of a race, not a frame of a screen's own: `race_picture.h`).
#include <variant>

#include "view/cinematic_frame.h"
#include "view/loading_frame.h"
#include "view/logo_frame.h"
#include "view/menu_calls.h"
#include "view/title_frame.h"

namespace kamata::host {

class MenuLayers;

// The game's menus (K8 H0): the calls of the tick (`view::MenuCallFrame`) and the conversion to a layer for the output's width (`MenuLayers`), both owned by the menu screen.
struct MenuScenePicture {
  const view::MenuCallFrame* frame = nullptr;
  const MenuLayers* layers = nullptr;
  bool overlay = false;   // the race's pause (K8 H3): drawn over what the target holds, with no scene and no band
};

using ScreenPicture =
    std::variant<const view::LogoFrame*, const view::TitleFrame*, const view::LoadingFrame*, const view::CinematicFrame*, const MenuScenePicture*>;

// Whether the picture is drawn over what the target holds (the race's pause, the replay's overlay) and so is not a picture of a screen of its own.
inline bool isOverlay(const ScreenPicture& picture) {
  const auto* game = std::get_if<const MenuScenePicture*>(&picture);
  return game != nullptr && (*game)->overlay;
}

class ScreenPictureSource {
 public:
  virtual ~ScreenPictureSource() = default;
  // The screen's last tick (before its first tick, a frame that draws nothing). The frame lives as long as the screen.
  virtual ScreenPicture picture() const = 0;
};

}  // namespace kamata::host

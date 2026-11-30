#pragma once
// A race in front of the loop (register D541, D1040): not a screen's picture (`screen_picture.h`: the sink's screen passes draw those) but the facts of a race, of which the loop builds a frame in the race's own way with
// the builder of the scene it names. The demo race of the attract and the player's race are both this.
#include <cstdint>

#include "view/view_facts.h"

namespace kamata::host {

class FrameBuilder;
struct MenuScenePicture;

// Which scene a stream was built for: the player's race, or the attract's demo race (its own course and cars, D541). A scene is on the GPU once, in a recorder of its own.
enum class SceneId : std::uint8_t { Race, Demo };

// The facts of a race's last two ticks, of which the loop builds a frame with the pacer's alpha (`FrameBuilder::build`, `frames`'s), drawn by the sink's recorder of the scene `scene`. Both lie in the race's session, which outlives
// the picture; before its first tick they have no camera and the picture is of nothing.
struct RacePicture {
  const view::FrameFacts* previous = nullptr;
  const view::FrameFacts* current = nullptr;
  FrameBuilder* frames = nullptr;
  SceneId scene = SceneId::Race;
  const MenuScenePicture* gameOverlay = nullptr;   // a race-side screen of the game over the picture: the pause (K8 H3) over the frozen race, the replay's overlay (K8 RP) over the replay; null: none
};

// A race in front: the source of its `RacePicture`.
class RacePictureSource {
 public:
  virtual ~RacePictureSource() = default;
  virtual RacePicture race() const = 0;
};

}  // namespace kamata::host

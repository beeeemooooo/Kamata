#pragma once
// The cinematic's screen: `CinematicMachine` and the picture's facts made from what it says (docs/behaviour/cinematic.md 3). On a main tick of a 3D shot the camera's row becomes the pose and heading
// (`cinematic_camera.h`), the view's depth-of-field record the depth of field (its planes the cinematic's near and the far) and its grade record the grade; the machine's other facts pass through.
// Pure logic over `core` and the view's plain data, like `TitleScreen`; the host steps it once a tick and hands the frame to the renderer.
#include "ui/cinematic/cinematic_machine.h"
#include "ui/cinematic/cinematic_plan.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

class CinematicScreen {
 public:
  // `plan` must have passed `checkCinematicPlan` and outlive the screen.
  explicit CinematicScreen(const CinematicPlan& plan) : plan_(plan), machine_(plan) {}

  // One tick. The frame is valid until the next call.
  const view::CinematicFrame& step(const CinematicInput& input, CinematicServices& services);

  const view::CinematicFrame& frame() const { return frame_; }
  const CinematicMachine& machine() const { return machine_; }

 private:
  const CinematicPlan& plan_;
  CinematicMachine machine_;
  view::CinematicFrame frame_;
};

}  // namespace kamata::ui

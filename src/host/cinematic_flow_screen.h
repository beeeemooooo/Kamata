#pragma once
// The opening cinematic as a screen of the flow (docs/behaviour/cinematic.md 3.4, register D871): `ui::CinematicScreen` behind `flow::Screen`. The flow knows Start, L1, R1 and the end of a screen; the ui layer knows the cinematic;
// this host-side adapter is the one place that knows both, as `TitleFlowScreen` is for the title. Each entry into the mode starts the cinematic from its set-up (the attract loop plays it again). Start ends it in the tick
// it is held (the game's skip, cinematic.md 2.3); the End step ends it at its own tick; either way the screen says Done and the title follows. The picture of the last tick is kept for the renderer (`picture()`).
#include <optional>

#include "flow/screen.h"
#include "host/cinematic_stream.h"
#include "host/screen_picture.h"
#include "ui/cinematic/cinematic_plan.h"
#include "ui/cinematic/cinematic_screen.h"
#include "view/cinematic_frame.h"

namespace kamata::host {

class CinematicFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  // `plan` has passed `ui::checkCinematicPlan` and outlives the screen. `stream` receives the music stream's events (null: none do, as in a silent run, and the stream is ready at once either way, D900) and outlives the screen.
  explicit CinematicFlowScreen(const ui::CinematicPlan& plan, CinematicStreamSink* stream = nullptr) : plan_(plan), stream_(stream) {}

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;

  const view::CinematicFrame& frame() const { return frame_; }
  ScreenPicture picture() const override { return &frame_; }

 private:
  const ui::CinematicPlan& plan_;
  CinematicStreamSink* stream_;
  std::optional<ui::CinematicScreen> screen_;   // made on the first tick of each entry
  std::uint32_t ticks_ = 0;                     // this entry's ticks so far: the field's parity
  view::CinematicFrame frame_;
};

}  // namespace kamata::host

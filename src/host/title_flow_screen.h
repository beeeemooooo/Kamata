#pragma once
// The title as a screen of the flow (docs/behaviour/flow.md 3.3b, docs/behaviour/title-screen.md 7): `ui::TitleScreen` behind `flow::Screen`. The flow knows the pad's Start and the end of a screen; the ui layer
// knows the title; this host-side adapter is the one place that knows both, so neither includes the other. The picture of the last tick is kept for the renderer to read (`picture()`).
//
// Its sound (playtest 1.3): with a `ScreenSound` given (a `--menus` run: the menus' sound) the title renders its block each tick on it, as the menus' screen does, and plays its calls there: at an entry's
// first tick the sound starts again and the title's bank comes in (`0x29A018`: the game polls the load over the build state's ticks; here at once), then the cues and the release (`view::TitleSound`). The
// game plays no music over the title (r4's sound trace `snd-r4-e`: the cinematic's stream stops before the title and the menus' dispatcher starts the next), only these. Without one the calls are dropped.
#include "flow/screen.h"
#include "host/attract_scenes.h"
#include "host/screen_picture.h"
#include "host/screen_sound.h"
#include "ui/title/title_screen.h"
#include "view/title_frame.h"

namespace kamata::host {

class TitleFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  // `sound` (null: silent) outlives the screen.
  explicit TitleFlowScreen(const ui::TitleConstants& constants, ScreenSound* sound = nullptr) : title_(constants), sound_(sound) {}

  bool rendersSound() const { return sound_ != nullptr; }
  // The attract's scenes (null: none): told when an entry begins which turn its time-out is (it drops the other turn's scene) and when its Start leaves the attract (`AttractScenes`). Not owned; outlives the screen.
  void useAttract(AttractScenes* attract) { attract_ = attract; }

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override;

  const view::TitleFrame& frame() const { return frame_; }
  ScreenPicture picture() const override { return &frame_; }

 private:
  void play(view::TitleSound sound);

  ui::TitleScreen title_;
  view::TitleFrame frame_;
  ScreenSound* sound_ = nullptr;
  AttractScenes* attract_ = nullptr;
  bool entered_ = false;   // this entry's first tick has run
};

}  // namespace kamata::host

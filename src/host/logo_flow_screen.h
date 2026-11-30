#pragma once
// The Namco logo as the mode machine's screen (src/flow, register D489; docs/behaviour/flow.md 3): `ui::LogoScreen` stepped once a tick, its picture kept for the renderer. The logo cannot be skipped
// (the game's handler stores Start in a word nothing reads, docs/behaviour/logo-screen.md 5, D486), so Start does nothing here; it draws no random number (D485), so the library's random state passes
// through it unchanged. The screen is done on the last of its ticks, when the game's handler asks for the next mode.
// Its sound (playtest 1.3): with a `ScreenSound` given (a `--menus` run: the menus' sound) the logo renders its block each tick on it and plays its calls there (`view::LogoSound`: the jingle's bank and
// pair at the install step, their release at state 2); at an entry's first tick the sound starts again. Without one the calls are dropped.
// The first cinematic's city loads behind it (`useCinematic`, owner 2026-11-24: load when the original game does it; the game's background load runs it during the logo, logo-screen.md): each tick polls the
// load on, and the last tick puts the scene in place before the cinematic's first. A late load holds the logo's last picture (a run played by hand) or is joined (a reproducible run); one that cannot be loaded is a
// failure of the run.
#include <vector>

#include "flow/screen.h"
#include "host/cinematic_source.h"
#include "host/race_failure.h"
#include "host/screen_picture.h"
#include "host/screen_sound.h"
#include "load/disc_game.h"
#include "ui/logo/logo_screen.h"
#include "view/logo_frame.h"

namespace kamata::host {

class LogoFlowScreen final : public flow::Screen, public ScreenPictureSource {
 public:
  // `sound` (null: silent) outlives the screen.
  explicit LogoFlowScreen(const load::LogoData& data, ScreenSound* sound = nullptr);

  bool rendersSound() const { return sound_ != nullptr; }
  // The cinematic's scene, loaded during the logo (null: none); `failure` says why it could not be put in place. Both outlive the screen.
  void useCinematic(CinematicSource* cinematic, RaceFailure& failure) {
    cinematic_ = cinematic;
    failure_ = &failure;
  }

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  ScreenPicture picture() const override { return &frame_; }
  const view::LogoFrame& frame() const { return frame_; }

 private:
  static std::vector<ui::LogoDot> dotsOf(const assets::LogoFile& file);
  static ui::LogoConstants constantsOf(const assets::LogoWords& words);
  void play(view::LogoSound sound);

  ui::LogoScreen screen_;
  view::LogoFrame frame_;
  ScreenSound* sound_ = nullptr;
  CinematicSource* cinematic_ = nullptr;
  RaceFailure* failure_ = nullptr;
  bool entered_ = false;   // this entry's first tick has run
  bool holding_ = false;   // the logo is over and the cinematic's scene is not ready: the last picture is held
};

}  // namespace kamata::host

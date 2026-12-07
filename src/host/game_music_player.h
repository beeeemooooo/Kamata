#pragma once
// The options' music player (docs/behaviour/menus/music_player_room.md, docs/status/k8/music-player.md): the flow's `Mode::MusicPlayer`, the game's handler `0x20005` (the demo wrapper `0x2191F8` with hub +0xC = 1).
// Each tick: one tick of the preview race (the attract's source holds it, put in place behind screen 0B's poll: `MusicPlayerPreview`), with no race sound of its own (the game loads none for it); then the player's
// row `music_room` over the menus' own state, services and sound (`MenuFlowScreen::stepMusicRoom`), whose picture is drawn over the race. The player's answer -99 starts the demo's fade out (0x78 ticks); at its
// count 10 the music stops; at its end the screen is done and the menus, entered from it, drop the preview and go on in the options' state -1 (`MenuFlowScreen::endMusicPlayer`). Made with the flow, attached when the menus are made.
//
// The preview's race is made with no cars' sound tables (`RaceKind::Preview`, as the game's preview skips the sound load `0x2998D0`): no car is heard and no car sound draws from the library's generator.
#include <cstdint>
#include <set>
#include <string>

#include "core/status.h"
#include "flow/screen.h"
#include "host/demo_source.h"
#include "host/race_picture.h"
#include "host/screen_picture.h"

namespace kamata::host {

class MenuFlowScreen;
class MenuLayers;

class GameMusicPlayer final : public flow::Screen, public RacePictureSource {
 public:
  explicit GameMusicPlayer(DemoSource& source, bool quiet = false) : source_(source), quiet_(quiet) {}
  void attach(MenuFlowScreen* menus, MenuLayers* layers);

  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override;
  flow::ScreenExit exit() const override { return flow::ScreenExit::Next; }
  RacePicture race() const override;
  // Whether the screen renders its tick's sound block (the menus' sound, bracketing each tick).
  bool rendersSound() const { return menusHaveSound_; }

 private:
  flow::ScreenStatus finish();
  core::Status carryIn(RaceSession& session, flow::ScreenContext& context);
  void stepRoom(RaceSession& session, const flow::ScreenInput& input, bool soundEnd, flow::ScreenContext& context);
  void note(const std::string& line);

  DemoSource& source_;
  MenuFlowScreen* menus_ = nullptr;
  MenuLayers* layers_ = nullptr;
  std::size_t row_ = 0;
  bool hasRow_ = false;   // the registry has the player's row (`attach`)
  std::uint32_t ticks_ = 0;
  bool quiet_ = false;
  bool menusHaveSound_ = true;
  bool shown_ = false;
  MenuScenePicture picture_;
};

}  // namespace kamata::host

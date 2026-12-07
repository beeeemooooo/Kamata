#include "host/game_music_player.h"

#include <cstdio>

#include "host/demo_race.h"
#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "sim/demo_sound_stage.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/music_room/music_room.h"

namespace kamata::host {

void GameMusicPlayer::note(const std::string& line) {
  if (!quiet_) std::fprintf(stderr, "kamata: the music player: %s\n", line.c_str());
}

void GameMusicPlayer::attach(MenuFlowScreen* menus, MenuLayers* layers) {
  menus_ = menus;
  layers_ = layers;
  const int row = ui::menu::findScreenByName("music_room");
  hasRow_ = row >= 0;
  row_ = hasRow_ ? static_cast<std::size_t>(row) : 0;
  menusHaveSound_ = menus != nullptr && menus->sound() != nullptr;
  picture_.layers = layers;
  picture_.overlay = true;   // drawn over the race's frame, with no scene and no band
}

// 0x2191F8 with hub +0xC = 1: the demo's tick (its clock with the preview's rules), then 0x2A5C70 (`music_room`) with the pad.
// A failure ends the screen at once, with no fade and no music stop: the menus, entered from it, drop the preview and reload (`MenuFlowScreen::endMusicPlayer`), which stops what the player started.
flow::ScreenStatus GameMusicPlayer::step(const flow::ScreenInput& input, flow::ScreenContext& context) {
  if (menus_ == nullptr || layers_ == nullptr || !hasRow_) {
    note("the menus are not there; back to them");
    return finish();
  }
  RaceSession& session = source_.session();
  if (ticks_ == 0) {
    note("the preview of course group " + std::to_string(source_.plan().pick.group) + " at time " + std::to_string(source_.plan().pick.sub) + " with " + std::to_string(source_.plan().cars) + " cars");
    if (const core::Status carried = carryIn(session, context); !carried.ok()) {
      note(carried.error);
      return finish();
    }
  }
  const sim::DemoClock before = session.demoClock();
  const auto stepped = stepHeardDemo(session, nullptr, ticks_, source_.plan().frameWord, false);   // no race sound: the menus' sound writes the block
  if (!stepped.ok()) {
    note("the preview ends at its tick " + std::to_string(ticks_) + ": " + stepped.error);
    return finish();
  }
  ++ticks_;
  context.random.state = session.libraryRandom();
  if (context.shake != nullptr) *context.shake = session.shake();
  stepRoom(session, input, sim::demoFadeReached(before, session.demoClock(), sim::kDemoStopFade), context);
  return stepped.value ? finish() : flow::ScreenStatus::Running;
}

// The flow's shake and generator, given to the preview at its first tick (as the attract's demo takes them).
core::Status GameMusicPlayer::carryIn(RaceSession& session, flow::ScreenContext& context) {
  if (context.shake != nullptr) session.carryShake(*context.shake);
  return session.carryLibraryRandom(context.random.state);
}

// 0x2A5C70 over the menus' state, its picture over the race's; the answer -99 starts the demo's fade out.
void GameMusicPlayer::stepRoom(RaceSession& session, const flow::ScreenInput& input, bool soundEnd, flow::ScreenContext& context) {
  const ui::menu::MenuResult result = menus_->stepMusicRoom(row_, input.pads, soundEnd, context);
  session.sharePreviewRandom(context.random.state);   // the player's draws, for the camera's next
  layers_->observe(menus_->frame(), kLayerKeyMusicRoom);
  picture_.frame = &menus_->frame();
  shown_ = true;
  if (ui::menu::music_room::answerOf(result) == ui::menu::music_room::kAnswerLeft) session.endPreview();
}

// Asked only while the flow is in `Mode::MusicPlayer` (`LeadIn::race`: the source of the mode in front), where the preview is in place: the menus drop it only after the flow has left the mode.
RacePicture GameMusicPlayer::race() const {
  return {.previous = &source_.session().previous(), .current = &source_.session().current(), .frames = &source_.frames(), .scene = SceneId::Demo, .gameOverlay = shown_ ? &picture_ : nullptr};
}

// The preview's end: 0x334E04 = 0x50001, the menus' tick. The menus, entered from here, drop the preview and give the options' loader its 93 polls (`MenuFlowScreen::endMusicPlayer`): the race stays in place
// until then, so the picture of this last tick is still the race's.
flow::ScreenStatus GameMusicPlayer::finish() {
  note("over after " + std::to_string(ticks_) + " ticks; back to the options");
  ticks_ = 0;
  shown_ = false;
  return flow::ScreenStatus::Done;
}

}  // namespace kamata::host

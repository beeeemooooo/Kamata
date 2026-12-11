#include "host/title_flow_screen.h"

#include "load/sound_load.h"

namespace kamata::host {

namespace {

constexpr auto kBank = static_cast<std::int32_t>(load::kTitleBank);

}  // namespace

// The title draws no random number (docs/behaviour/title-screen.md 6), so the context's stream is untouched.
flow::ScreenStatus TitleFlowScreen::step(const flow::ScreenInput& input, flow::ScreenContext&) {
  if (attract_ != nullptr && !entered_) attract_->titleBegins(!title_.machine().attractNext());   // the toggle names the turn of this entry's time-out (title-screen.md 2.5)
  if (sound_ != nullptr) {
    if (!entered_) {
      sound_->restart();
      sound_->bankIn(kBank);   // 0x29A018 (title-screen.md 2.1)
      setScreenReverbDepth(*sound_, kTitleReverbDepth);   // 0x29A018 again, once its bank is in
    }
    sound_->beginTick();
  }
  entered_ = true;
  frame_ = title_.step(input.start);
  if (sound_ != nullptr) {
    for (const view::TitleSound s : frame_.sounds) play(s);
    sound_->endTick();
  }
  if (!frame_.done()) return flow::ScreenStatus::Running;
  entered_ = false;
  if (attract_ != nullptr && frame_.exit == view::TitleExit::Menus) attract_->leave();   // the menus (or a race) draw neither of the attract's scenes
  return flow::ScreenStatus::Done;
}

void TitleFlowScreen::play(view::TitleSound s) {
  switch (s) {
    case view::TitleSound::Release: sound_->bankOut(kBank); return;   // 0x29A0C0
    case view::TitleSound::StartCue: sound_->cue(view::kTitleStartCueSound, view::kTitleCueVolume, view::kTitleCueRamp); return;
    case view::TitleSound::CounterCue: sound_->cue(view::kTitleCounterCueSound, view::kTitleCueVolume, view::kTitleCueRamp); return;
  }
}

flow::ScreenExit TitleFlowScreen::exit() const {
  switch (frame_.exit) {
    case view::TitleExit::Menus: return flow::ScreenExit::Menus;
    case view::TitleExit::Demo: return flow::ScreenExit::Demo;
    case view::TitleExit::Attract: return flow::ScreenExit::Attract;
    case view::TitleExit::None: return flow::ScreenExit::Next;
  }
  return flow::ScreenExit::Next;
}

}  // namespace kamata::host

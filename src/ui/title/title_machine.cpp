#include "ui/title/title_machine.h"

namespace kamata::ui {

TitleStepResult TitleMachine::step(bool start, TitleServices& services) {
  TitleStepResult result;
  switch (state_) {
    case TitleState::Run: {
      // The time-out, or the fade already under way after it (sub-mode 3).
      if (subMode_ == TitleSubMode::TimeOutFade || (subMode_ == TitleSubMode::Waiting && counter_ > kTitleTimeOut)) {
        if (!services.fadeDone()) {
          subMode_ = TitleSubMode::TimeOutFade;
        } else {
          result.sounds.push_back(view::TitleSound::Release);
          if (!attractNext_) {
            state_ = TitleState::DemoLoad;
            result.exit = view::TitleExit::Demo;
          } else {
            state_ = TitleState::Attract;
            result.exit = view::TitleExit::Attract;
          }
          attractNext_ = !attractNext_;
        }
      }
      ++counter_;
      // Start (in the waiting state) or the fade it began (sub-mode 2).
      if (subMode_ == TitleSubMode::StartFade || (subMode_ == TitleSubMode::Waiting && start)) {
        if (services.fadeDone()) {
          subMode_ = TitleSubMode::Idle;
          state_ = TitleState::Build;
          result.sounds.push_back(view::TitleSound::Release);
          result.exit = view::TitleExit::Menus;
        } else {
          if (subMode_ == TitleSubMode::Waiting) result.sounds.push_back(view::TitleSound::StartCue);
          subMode_ = TitleSubMode::StartFade;
        }
      }
      result.pictureDrawn = true;
      if (counter_ == kTitleCounterCue) result.sounds.push_back(view::TitleSound::CounterCue);
      break;
    }
    case TitleState::Build:
      if (!building_) {
        subMode_ = TitleSubMode::Waiting;
        counter_ = 0;
        building_ = true;
      }
      if (services.bankReady()) {
        building_ = false;
        state_ = TitleState::Run;
      }
      break;
    case TitleState::Attract:
    case TitleState::DemoLoad:
      break;   // the attract script and the demo's load belong to the screens that follow (docs/behaviour/title-screen.md 2.4)
  }
  return result;
}

void TitleMachine::restart() {
  state_ = TitleState::Build;
  subMode_ = TitleSubMode::Idle;
  counter_ = 0;
  building_ = false;
}

}  // namespace kamata::ui

#include "host/logo_flow_screen.h"

#include <cstdint>

#include "load/sound_load.h"

namespace kamata::host {

std::vector<ui::LogoDot> LogoFlowScreen::dotsOf(const assets::LogoFile& file) {
  std::vector<ui::LogoDot> dots;
  dots.reserve(file.points.size());
  for (const assets::LogoPoint& point : file.points) dots.push_back({point.x, point.y, point.intensity, point.group});
  return dots;
}

ui::LogoConstants LogoFlowScreen::constantsOf(const assets::LogoWords& words) {
  ui::LogoConstants constants;
  constants.anchorY = words.anchorY;
  constants.expansion = words.expansion;
  constants.partStartAngle = words.partStartAngle;
  constants.partSweepAngle = words.partSweepAngle;
  constants.letterX = words.letterX;
  constants.letterY = words.letterY;
  return constants;
}

LogoFlowScreen::LogoFlowScreen(const load::LogoData& data, ScreenSound* sound) : screen_(dotsOf(data.file), constantsOf(data.words)), sound_(sound) {}

flow::ScreenStatus LogoFlowScreen::step(const flow::ScreenInput&, flow::ScreenContext&) {
  if (sound_ != nullptr) {
    if (!entered_) sound_->restart();
    sound_->beginTick();
  }
  entered_ = true;
  if (!holding_) frame_ = screen_.step({});   // the file is read (the load is the host's) and the next phase's load is a stand-in that is always ready
  if (sound_ != nullptr) {
    if (!holding_) {
      for (const view::LogoSound s : frame_.sounds) play(s);
    }
    sound_->endTick();
  }
  const bool ready = cinematic_ == nullptr || cinematic_->poll(frame_.done);
  if (!frame_.done) return flow::ScreenStatus::Running;
  if (!ready) {
    holding_ = true;
    return flow::ScreenStatus::Running;
  }
  holding_ = false;
  entered_ = false;
  if (cinematic_ != nullptr) {
    if (const core::Status placed = cinematic_->finish(); !placed.ok()) {
      failure_->set("the cinematic cannot be loaded: " + placed.error);
    }
  }
  return flow::ScreenStatus::Done;
}

void LogoFlowScreen::play(view::LogoSound s) {
  constexpr auto kBank = static_cast<std::int32_t>(load::kLogoBank);
  switch (s) {
    case view::LogoSound::Jingle:   // 0x2B65D0 (the load, waited for in the same call) then 0x2B65F8
      sound_->bankIn(kBank);
      sound_->startPair(view::kLogoJingleFirst, view::kLogoJingleSecond, view::kLogoJingleVolume, view::kLogoJingleVolume, view::kLogoJingleRamp);
      return;
    case view::LogoSound::Release:   // 0x2B6618
      sound_->stopPair();
      sound_->bankOut(kBank);
      return;
  }
}

}  // namespace kamata::host

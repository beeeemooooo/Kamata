#include "ui/logo/logo_screen.h"

namespace kamata::ui {

namespace {

constexpr std::int32_t kBuildUpLastTick = 140;   // 0x8C: the build-up's counter at which its step ends (141 calls)
constexpr std::int32_t kProducedFromTick = 130;  // 0x82: "PRODUCED BY" is drawn from this tick of the build-up on
constexpr std::int32_t kProducedRiseBase = 290;  // 0x122
constexpr std::int32_t kProducedRiseDivisor = 10;
constexpr std::int32_t kSettledTicks = 120;      // 0x78: the settled step's counter at which it ends (121 calls)
constexpr std::int32_t kScreenFadeTicks = 60;    // 0x3C: the fade's length (61 calls)
constexpr std::int16_t kProducedX = 240, kProducedY = 192;   // 0xF0, 0xC0: the arguments of `0x2B6B98`
constexpr std::uint8_t kProducedMode = 0;

view::LogoSprite producedSprite(std::uint32_t colour) { return {view::kLogoProducedPiece, kProducedX, kProducedY, colour, kProducedMode}; }

// The settled and fading picture: every dot at its place with the given fog, and "PRODUCED BY" in the given colour.
void fillDots(view::LogoFrame& frame, const DotCloud& cloud, std::uint8_t fog, std::uint32_t colour) {
  frame.phase = view::LogoPhase::Settled;
  cloud.points(frame.dots);
  frame.dotFog = fog;
  frame.produced = true;
  frame.producedSprite = producedSprite(colour);
}

}  // namespace

LogoScreen::LogoScreen(const std::vector<LogoDot>& dots, const LogoConstants& constants) : cloud_(dots, constants), parts_(constants) {}

view::LogoFrame LogoScreen::step(const LogoInput& input) {
  view::LogoFrame frame;
  frame.tick = tick_++;
  frame.phase = view::LogoPhase::Waiting;
  switch (step_) {
    case LogoStep::Load: step_ = LogoStep::Wait; break;
    case LogoStep::Wait:
      if (input.dataReady) step_ = LogoStep::Install;
      break;
    case LogoStep::Install:   // 0x2B7870: its 0x2B78D0 loads the bank 0x3A3 and starts the jingle's pair
      frame.sounds.push_back(view::LogoSound::Jingle);
      step_ = LogoStep::ChooseScript;
      break;
    case LogoStep::ChooseScript: step_ = LogoStep::SetUp; break;
    case LogoStep::SetUp:
      loadNext_ = true;
      step_ = LogoStep::BuildUp;
      break;
    case LogoStep::BuildUp: {
      frame.phase = view::LogoPhase::BuildUp;
      parts_.step(cloud_);
      parts_.fill(frame);
      cloud_.streaks(frame.streaks);
      frame.streakAlpha = cloud_.streakAlpha();
      const std::int32_t t = parts_.tick();
      if (t >= kProducedFromTick) {
        const std::uint32_t alpha = static_cast<std::uint32_t>(((t - kProducedRiseBase) * 128) / kProducedRiseDivisor) & 0xFFu;
        frame.produced = true;
        frame.producedSprite = producedSprite((alpha << 24) | view::kLogoColourBase);
      }
      parts_.advanceTick();
      if (t >= kBuildUpLastTick) step_ = LogoStep::SettleStart;
      break;
    }
    case LogoStep::SettleStart:
    case LogoStep::Settled: {
      fillDots(frame, cloud_, 255, view::kLogoFullColour);
      if (step_ == LogoStep::SettleStart) {
        counter_ = 0;
        step_ = LogoStep::Settled;
      } else {
        if (counter_ >= kSettledTicks) {
          step_ = LogoStep::FadeStart;
          counter_ = 0;
        } else {
          ++counter_;
        }
      }
      break;
    }
    case LogoStep::FadeStart:
      fillDots(frame, cloud_, 255, view::kLogoFullColour);
      frame.phase = view::LogoPhase::FadeOut;
      counter_ = 0;
      step_ = LogoStep::FadeOut;
      break;
    case LogoStep::FadeOut: {
      const std::uint8_t fog = DotCloud::fogAt(counter_, kScreenFadeTicks);
      const std::uint32_t alpha = static_cast<std::uint32_t>(((kScreenFadeTicks - counter_) * 128) / kScreenFadeTicks) & 0xFFu;
      fillDots(frame, cloud_, fog, (alpha << 24) | view::kLogoColourBase);
      frame.phase = view::LogoPhase::FadeOut;
      if (counter_ >= kScreenFadeTicks) step_ = LogoStep::Release;
      ++counter_;
      break;
    }
    case LogoStep::Release:   // 0x2B7650: 0x2B6618 stops the pair and releases the bank 0x3A3
      frame.sounds.push_back(view::LogoSound::Release);
      step_ = LogoStep::Pause;
      frame.phase = view::LogoPhase::Ending;
      break;
    case LogoStep::Pause: step_ = LogoStep::Finish; frame.phase = view::LogoPhase::Ending; break;
    case LogoStep::Finish:
      frame.phase = view::LogoPhase::Ending;
      frame.done = input.nextLoadReady;
      break;
  }
  frame.loadNext = loadNext_;
  return frame;
}

}  // namespace kamata::ui

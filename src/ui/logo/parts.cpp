#include "ui/logo/parts.h"

#include <cstdlib>

namespace kamata::ui {

namespace {

constexpr std::int32_t kTurnTicks = 60;            // D: the length of a part's turn (0x2B8820, mode 2, kind 1)
constexpr std::int32_t kStartAlpha = 0x80;         // A: a part's alpha at the set-up
constexpr float kDepthStep = 0.5f;                 // the part moves 0.5 towards 0 in z every tick of its wait and its turn
constexpr float kHeight = 4.0f;                    // the part's y: the word +4 of the record the set-up fills
constexpr std::int32_t kCoverTicks = 20;           // the black cover fades over the first 21 ticks (the kind the script uses, 1: the game tests it, and the others have no cover)
constexpr std::int32_t kCoverStep = 5;             // its value is (20 - tick) * 5, of 100
constexpr std::int32_t kCoverScale = 100;
constexpr std::int32_t kPartFadeTicks = 60;        // a finished part's sharp letter fades out over 60 ticks
constexpr std::uint8_t kSharpMode = 3, kBlurredMode = 1;
constexpr std::int32_t kGlowShift = 2;

}  // namespace

LogoParts::LogoParts(const LogoConstants& constants) : constants_(constants) {
  for (int i = 0; i < view::kLogoParts; ++i) {
    Part& p = parts_[static_cast<std::size_t>(i)];
    p.stage = PartStage::Waiting;
    p.counter = -4 * std::abs(i - 2);   // mode 2: the delays are 8, 4, 0, 4 and 8 ticks
    p.length = kTurnTicks;
    p.alpha = kStartAlpha;
    p.angle = constants.partStartAngle;
    p.depth = -(static_cast<float>(p.length - p.counter)) * 0.5f;
  }
}

void LogoParts::step(DotCloud& cloud) {
  cloud.stepTimers();
  for (std::size_t i = 0; i < parts_.size(); ++i) {
    Part& p = parts_[i];
    switch (p.stage) {
      case PartStage::Waiting:
        p.depth += kDepthStep;
        if (p.counter >= 0) p.stage = PartStage::Turning;
        ++p.counter;
        break;
      case PartStage::Turning:
        p.angle = (static_cast<float>(p.length - p.counter) * constants_.partSweepAngle) / static_cast<float>(p.length);
        p.depth += kDepthStep;
        if (p.counter < p.length) {
          ++p.counter;
        } else {
          p.stage = PartStage::Done;
          p.counter = 0;
          cloud.startGroup(i);
        }
        break;
      case PartStage::Done:
        p.alpha = ((kPartFadeTicks - p.counter) << 7) / kPartFadeTicks;
        if (p.counter < kPartFadeTicks) ++p.counter;
        break;
    }
  }
  if (tick_ <= kCoverTicks) cover_ = (kCoverTicks - tick_) * kCoverStep;
}

void LogoParts::fill(view::LogoFrame& frame) const {
  for (std::size_t i = 0; i < parts_.size(); ++i) {
    const Part& p = parts_[i];
    view::LogoPart& out = frame.parts[i];
    out = {};
    if (p.stage != PartStage::Done) {
      out.model = true;
      out.rotationX = p.angle;
      out.translationY = kHeight;
      out.translationZ = p.depth;
      continue;
    }
    const std::int16_t x = constants_.letterX[i], y = constants_.letterY;
    const std::uint32_t sharp = (static_cast<std::uint32_t>(p.alpha) << 24) | view::kLogoColourBase;
    out.sprites[0] = {static_cast<std::uint8_t>(i), x, y, sharp, kSharpMode};
    out.sprites[1] = {static_cast<std::uint8_t>(i), x, y, sharp, kSharpMode};
    out.sprites[2] = {static_cast<std::uint8_t>(i + view::kLogoParts), x, y, view::kLogoColourBase | (static_cast<std::uint32_t>(0x80) << 24), kBlurredMode};
    out.spriteCount = 3;
  }
  frame.cover = static_cast<std::uint8_t>((cover_ * 128) / kCoverScale);
  frame.glow = true;
  frame.glowAlpha = static_cast<std::uint8_t>(parts_[view::kLogoParts - 1].alpha >> kGlowShift);
}

}  // namespace kamata::ui

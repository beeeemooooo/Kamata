#include "ui/title/title_look.h"

#include "ui/chip_screen.h"

namespace kamata::ui {

namespace {

constexpr std::int32_t kBlinkPeriod = 0x50;
constexpr std::int32_t kBlinkHalf = 0x28;
constexpr std::int32_t kRampTicks = 0x1E;
constexpr int kPressStart = 3;
// `0x24A030`'s and `0x249A30`'s immediates for the grid's slide and its picture's shift (docs/behaviour/title-screen.md 4.2).
constexpr std::int32_t kGridScrollStart = 0x3200, kGridScrollSpan = 0x2580, kGridScrollPhases = 900;
constexpr std::int32_t kGridShiftScale = 0xC0, kGridShiftPhases = 0x1E;

float sixteenths(std::uint64_t word, int shift) { return static_cast<float>((word >> shift) & 0xFFFFu) / 16.0f; }

}  // namespace

view::TitleSprite titleSprite(const TitleConstants& constants, int index, std::uint8_t alpha) {
  const std::uint64_t texture = constants.spriteTable[static_cast<std::size_t>(3 * index)];
  const std::uint64_t first = constants.spriteTable[static_cast<std::size_t>(3 * index + 1)];
  const std::uint64_t second = constants.spriteTable[static_cast<std::size_t>(3 * index + 2)];
  view::TitleSprite sprite;
  sprite.index = static_cast<std::uint8_t>(index);
  sprite.alpha = alpha;
  sprite.source = texture;
  sprite.u0 = sixteenths(first, 0);
  sprite.v0 = sixteenths(first, 16);
  sprite.u1 = sixteenths(second, 0);
  sprite.v1 = sixteenths(second, 16);
  sprite.x0 = sixteenths(first, 32) - kChipOffsetX;
  sprite.y0 = (sixteenths(first, 48) - kChipOffsetY) * 2.0f;
  sprite.x1 = sixteenths(second, 32) - kChipOffsetX;
  sprite.y1 = (sixteenths(second, 48) - kChipOffsetY) * 2.0f;
  return sprite;
}

int titleSpriteAlpha(const TitleConstants& constants, int index, std::int32_t t) {
  std::int32_t delta = t - constants.spriteDelay[static_cast<std::size_t>(index)];
  if (delta <= 0) return -1;
  if (index == kPressStart) {
    delta %= kBlinkPeriod;
    if (delta > kBlinkHalf) delta = kBlinkPeriod - delta;
  }
  return delta < kRampTicks ? (delta << 7) / kRampTicks : 0x80;
}

void fillTitlePicture(view::TitleFrame& frame, const TitleConstants& constants, std::uint32_t counter) {
  const std::int32_t t = static_cast<std::int32_t>(counter) - kTitleSceneStart;
  frame.sceneDrawn = t >= 0;
  if (t < 0) {
    frame.clearAlpha = 0x80;
    return;
  }
  frame.clearAlpha = t < kTitleFadeInTicks ? static_cast<std::uint8_t>(0x80 - (t * 0x80) / kTitleFadeInTicks) : 0;
  const std::int32_t phase = (static_cast<std::int32_t>(counter) + kTitlePhaseOffset) % kTitlePhaseModulus;
  frame.gridPhase = static_cast<std::uint16_t>(phase);
  frame.gridScroll = kGridScrollStart - (phase * kGridScrollSpan) / kGridScrollPhases;
  frame.gridShift = static_cast<std::uint8_t>(~((phase * kGridShiftScale) / kGridShiftPhases) & 0xFF);
  for (int i = 0; i < view::kTitleSprites; ++i) {
    const int alpha = titleSpriteAlpha(constants, i, t);
    if (alpha >= 0) frame.sprites.push_back(titleSprite(constants, i, static_cast<std::uint8_t>(alpha)));
  }
}

}  // namespace kamata::ui

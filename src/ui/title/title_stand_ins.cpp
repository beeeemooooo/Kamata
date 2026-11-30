#include "ui/title/title_stand_ins.h"

namespace kamata::ui {

namespace {
constexpr std::uint32_t kFadeStep = 4;
constexpr std::uint32_t kFadeEnd = 0x80;
}  // namespace

bool TitleStandIns::bankReady() {
  ++bankCalls_;
  return bankCalls_ >= bankLoadCalls_;
}

// `0x259E30`: one step of the fade on each call; it draws its quad with the step's alpha and reports the last step, after which the word starts again.
bool TitleStandIns::fadeDone() {
  fadeCounter_ += kFadeStep;
  fadeRan_ = true;
  fadeAlpha_ = static_cast<std::uint8_t>(fadeCounter_);
  const bool last = fadeCounter_ == kFadeEnd;
  if (last) fadeCounter_ = 0;
  return last;
}

}  // namespace kamata::ui

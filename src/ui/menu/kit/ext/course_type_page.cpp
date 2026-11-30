#include "ui/menu/kit/ext/course_type_page.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext {

namespace {

// 0x280CC8 (the jal's address plus 8, from the disassembly).
constexpr Site kHintCourse = 0x280CEC, kHintPlain = 0x280CFC, kFadeIn = 0x280D18, kListNav = 0x280D64, kListConfirm = 0x280D90, kFadeOutConfirm = 0x280DA0, kListCancel = 0x280DF0, kFadeOutCancel = 0x280E00;
// 0x280920.
constexpr Site kTitleColour = 0x2809F4, kTitleText = 0x280A0C, kItemFormat = 0x280A48, kItemColour = 0x280A60, kItemText = 0x280A7C, kBarColour = 0x280AB4, kBarSprite = 0x280AD4;
constexpr Site kSelSave = 0x280AE0, kSelGaugeA = 0x280AF0, kSelFade = 0x280B08, kSelWidth = 0x280B20, kSelGaugeB = 0x280B30, kSelColourA = 0x280B58, kSelSpriteWidth = 0x280B70, kSelColourB = 0x280B84;
constexpr Site kSelSpriteEnd = 0x280BA4, kSelRestore = 0x280BB0, kSlideGaugeA = 0x280BC0, kSlideGaugeB = 0x280BF4, kSlideSpriteA = 0x280C20, kSlideGaugeC = 0x280C30, kSlideGaugeD = 0x280C60, kSlideSpriteB = 0x280C8C;

constexpr std::uint32_t kControlFunction = 0x280920;   // the labels are built from immediates in this function's code (12 bytes apart: STANDARD, EXTRA, DUEL)
constexpr std::uint32_t kTitle = 0x32E1C8, kNameFormat = 0x334168;
constexpr std::uint32_t kPrefixMode = 0x1E2D14C;
constexpr int kSlideOffsets[3] = {0x32, 0x2E, 0x1D};   // the pictures' resting x offsets
constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1, kSubConfirm = 2, kSubCancel = 3;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t tinted(int alpha) { return (static_cast<std::uint32_t>(alpha) << 24) | 0x808080u; }
int slideOffset(int item) { return kSlideOffsets[(item < 0 || item > 2) ? 0 : item]; }   // the game's table has three entries (the list never goes past them)
std::uint32_t label(std::uint32_t index) { return inlineLabel(kControlFunction, index + 1); }

}  // namespace

void courseTypeControl(MenuKit& kit, int count) {
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& selection = kit.word(word::kSelV);
  if (count == 0) hintSet(kit, kHintCourse, 0xB);
  else hintSet(kit, kHintPlain, 2);
  if (subMode == kSubFadeIn) {
    const int faded = kit.fadeInStep(kFadeIn);
    if (faded == 1) subMode = kSubChoose;
    else if (faded == 2) kit.word(word::kCounter) = 0;
  }
  if (subMode == kSubChoose && kit.listNav(kListNav, count, 0, 0, 0)) kit.word(word::kCounter) = 0;
  if (subMode == kSubConfirm || (subMode == kSubChoose && kit.listConfirm(kListConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutConfirm)) {
      subMode = kSubConfirm;
    } else {
      runner::setPrefixHalf(kit, kPrefixMode, selection);
      ++state;
      selection = 0;
      subMode = kSubFadeIn;
    }
  }
  if (subMode == kSubCancel || (subMode == kSubChoose && kit.listCancel(kListCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kFadeOutCancel)) {
      subMode = kSubCancel;
    } else {
      subMode = kSubFadeIn;
      --state;
      selection = 0;
    }
  }
}

void courseTypeDraw(MenuKit& kit, int count) {
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  const int step = asInt(counter);
  const int selected = asInt(kit.word(word::kSelV));
  const int previous = asInt(kit.word(word::kSelVPrev));
  std::uint32_t colour = kit.colour(kTitleColour, 0xFB);
  kit.text(kTitleText, 7, 0x18, 0x4C, exeText(kTitle), colour);
  int y = 0x6A;
  for (int i = 0; i < count; ++i, y += 0x20) {
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kNameFormat, {u1b::FormatArg::text(label(static_cast<std::uint32_t>(i)))});
    colour = kit.colour(kItemColour, i == selected ? 0xF8 : 0xFB);
    kit.text(kItemText, 6, 0x2E, y, text, colour);
  }
  colour = kit.colour(kBarColour, 0xFB);
  kit.sprite(kBarSprite, 0x5F, 0xE, selected * 0x20 + 0x6A, 0xFFFFFF, 1, colour);
  kit.colourSave(kSelSave, 0, 0xFB);
  kit.colourFade(kSelFade, 0xFB, static_cast<int>(127.0f - kit.gauge(kSelGaugeA, step, 0x12, 0x7F)));
  const int width = kit.textWidth(kSelWidth, 6, label(static_cast<std::uint32_t>(selected)));
  const int grow = static_cast<int>(kit.gauge(kSelGaugeB, step, 0x12, width));
  colour = kit.colour(kSelColourA, 0xFB);
  kit.spriteWidth(kSelSpriteWidth, 0x52, 0x22, selected * 0x20 + 0x66, grow + 0xC, colour);
  colour = kit.colour(kSelColourB, 0xFB);
  kit.sprite(kSelSpriteEnd, 0x56, grow + 0x2E, selected * 0x20 + 0x66, 0xFFFFFF, 1, colour);
  kit.colourRestore(kSelRestore, 0, 0xFB);
  // The two course pictures slide in from the right and out to the left over the counter.
  int slide = static_cast<int>(kit.gauge(kSlideGaugeA, step, 0x14, -0x280));
  int alpha = static_cast<int>(kit.gauge(kSlideGaugeB, step, 0x14, 0x7F));
  kit.sprite(kSlideSpriteA, selected + 0x60, slide + 0x280 + slideOffset(selected), 0x9E, 0xFFFFFF, 1, tinted(alpha));
  slide = static_cast<int>(kit.gauge(kSlideGaugeC, step, 0x14, -0x280));
  alpha = static_cast<int>(127.0f - kit.gauge(kSlideGaugeD, step, 0x14, 0x7F));
  kit.sprite(kSlideSpriteB, previous + 0x60, slide + slideOffset(previous), 0x9E, 0xFFFFFF, 1, tinted(alpha));
  kit.tiledBackdrop();
}

}  // namespace kamata::ui::menu::kit::ext

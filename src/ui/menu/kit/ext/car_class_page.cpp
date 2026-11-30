#include "ui/menu/kit/ext/car_class_page.h"

#include <array>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::car_class {

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly; the garage's walk W15a reaches every one of `draw` and the choice's cursor, decision and its fade) -----------------------------------------------------------
// 0x280CC8.
constexpr Site kHintNone = 0x280CEC, kHintSome = 0x280CFC, kFadeIn = 0x280D18, kNav = 0x280D64, kConfirm = 0x280D90, kConfirmFade = 0x280DA0, kCancel = 0x280DF0, kCancelFade = 0x280E00;
// 0x280920.
constexpr Site kTitleColour = 0x2809F4, kTitle = 0x280A0C, kNameColour = 0x280A60, kName = 0x280A7C, kCursorColour = 0x280AB4, kCursor = 0x280AD4, kLabelSave = 0x280AE0, kLabelGauge = 0x280AF0;
constexpr Site kLabelFade = 0x280B08, kLabelWidth = 0x280B20, kStripGauge = 0x280B30, kStripColour = 0x280B58, kStrip = 0x280B70, kStripEndColour = 0x280B84, kStripEnd = 0x280BA4, kLabelRestore = 0x280BB0;
constexpr Site kInSlide = 0x280BC0, kInAlpha = 0x280BF4, kInPicture = 0x280C20, kOutSlide = 0x280C30, kOutAlpha = 0x280C60, kOutPicture = 0x280C8C;

// ---- The game's numbers ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x32E1C8;          // "SELECT Car Class"
constexpr std::uint32_t kNameFormat = 0x334168;         // "%s"
constexpr int kTextColour = 0xFB, kSelectedColour = 0xF8;
constexpr int kPictureFirst = 0x60;                     // the class pictures' sprite ids: 0x60 + class
// The pictures' x offsets per class: the immediates `0x280920` stores on its stack (0x32, 0x2E, 0x1D), not a table of the executable.
constexpr std::array<int, 3> kPictureOffset = {0x32, 0x2E, 0x1D};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int truncated(float v) { return static_cast<int>(v); }   // `0x2D2C40`, the float to integer conversion (toward zero)

// The class names the page builds on its stack from constants in its code, 12 bytes apart (STANDARD, EXTRA, DUEL). The executable holds the same three strings at 0x32E1E0, 0x32E1E9 and 0x32E1F2 (after the
// title), which the words name: the stack copy at its slot for the width (the oracle shows a stack address), the executable's text inside the formatted name. The production reader of inline labels does not
// follow this function's stores (D1856), so the stack labels themselves are not named.
constexpr std::array<std::uint32_t, 3> kClassNames = {0x32E1E0, 0x32E1E9, 0x32E1F2};
constexpr std::uint32_t kNameStackBytes = 12;
// An index past the three (not reached: the count is the classes owned, at most three) reads the first name and offset 0, where the game would read its stack past the names.
std::uint32_t nameAddress(int index) { return index >= 0 && index < static_cast<int>(kClassNames.size()) ? kClassNames[static_cast<std::size_t>(index)] : kClassNames[0]; }
std::uint32_t className(int index) { return exeText(nameAddress(index)); }
std::uint32_t classNameOnStack(int index) { return stackSlotText(nameAddress(index), asWord(index) * kNameStackBytes); }

int pictureOffset(int index) { return index >= 0 && index < static_cast<int>(kPictureOffset.size()) ? kPictureOffset[static_cast<std::size_t>(index)] : 0; }

}  // namespace

void choose(MenuKit& kit, int count) {
  std::uint32_t& sub = kit.word(word::kSubMode);
  hintSet(kit, count == 0 ? kHintNone : kHintSome, count == 0 ? 0xB : 2);
  if (sub == 0) {
    const int faded = kit.fadeInStep(kFadeIn);
    if (faded == 1) sub = 1;
    else if (faded == 2) kit.word(word::kCounter) = 0;
  }
  if (sub == 1 && kit.listNav(kNav, count, 0, 0, 0)) kit.word(word::kCounter) = 0;
  if (sub == 2 || (sub == 1 && kit.listConfirm(kConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kConfirmFade)) {
      sub = 2;
    } else {
      std::uint32_t& prefix = kit.state().outside[outside_word::kRecordClass];
      prefix = (prefix & 0xFFFF0000u) | (kit.word(word::kSelV) & 0xFFFFu);
      kit.word(word::kState) += 1;
      kit.word(word::kSelV) = 0;
      sub = 0;
    }
  }
  if (sub == 3 || (sub == 1 && kit.listCancel(kCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kCancelFade)) {
      sub = 3;
    } else {
      sub = 0;
      kit.word(word::kState) -= 1;
      kit.word(word::kSelV) = 0;
    }
  }
}

void draw(MenuKit& kit, int count) {
  std::uint32_t& counter = kit.word(word::kCounter);
  counter += 1;
  const int tick = asInt(counter);
  const int selected = asInt(kit.word(word::kSelV));
  const int last = asInt(kit.word(word::kSelVPrev));

  kit.text(kTitle, 7, 0x18, 0x4C, exeText(kTitleText), kit.colour(kTitleColour, kTextColour));
  for (int i = 0, y = 0x6A; i < count; ++i, y += 0x20) {
    const std::uint32_t name = u1b::bufferText(kit.context().frame, kNameFormat, {u1b::FormatArg::text(className(i))});
    kit.text(kName, 6, 0x2E, y, name, kit.colour(kNameColour, i == selected ? kSelectedColour : kTextColour));
  }
  kit.sprite(kCursor, 0x5F, 0xE, selected * 0x20 + 0x6A, 0xFFFFFF, 1, kit.colour(kCursorColour, kTextColour));

  // The label strip: the colour entry faded in with the counter, the strip as wide as the name grows to, its end piece.
  kit.colourSave(kLabelSave, 0, kTextColour);
  kit.colourFade(kLabelFade, kTextColour, truncated(127.0f - kit.gauge(kLabelGauge, tick, 0x12, 0x7F)));
  const int width = kit.textWidth(kLabelWidth, 6, classNameOnStack(selected));
  const int grown = truncated(kit.gauge(kStripGauge, tick, 0x12, width));
  kit.spriteWidth(kStrip, 0x52, 0x22, selected * 0x20 + 0x66, grown + 0xC, kit.colour(kStripColour, kTextColour));
  kit.sprite(kStripEnd, 0x56, grown + 0x2E, selected * 0x20 + 0x66, 0xFFFFFF, 1, kit.colour(kStripEndColour, kTextColour));
  kit.colourRestore(kLabelRestore, 0, kTextColour);

  // The class's car picture slides in from the right edge while the last one slides out to the left.
  const int inX = truncated(kit.gauge(kInSlide, tick, 0x14, -0x280));
  const int inAlpha = truncated(kit.gauge(kInAlpha, tick, 0x14, 0x7F));
  kit.sprite(kInPicture, selected + kPictureFirst, inX + 0x280 + pictureOffset(selected), 0x9E, 0xFFFFFF, 1, (asWord(inAlpha) << 24) | 0x808080u);
  const int outX = truncated(kit.gauge(kOutSlide, tick, 0x14, -0x280));
  const int outAlpha = truncated(127.0f - kit.gauge(kOutAlpha, tick, 0x14, 0x7F));
  kit.sprite(kOutPicture, last + kPictureFirst, outX + pictureOffset(last), 0x9E, 0xFFFFFF, 1, (asWord(outAlpha) << 24) | 0x808080u);
  kit.tiledBackdrop();
}

}  // namespace kamata::ui::menu::kit::ext::car_class

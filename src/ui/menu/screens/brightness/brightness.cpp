#include "ui/menu/screens/brightness/brightness.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/options_list.h"

namespace kamata::ui::menu {

namespace {

// 0x292440
constexpr Site kHint = 0x292468, kList = 0x292470, kCancel = 0x292498, kCancelFade = 0x2924A8, kCancelLeave = 0x2924C0;
constexpr Site kConfirm = 0x292510, kConfirmFade = 0x292520, kConfirmLeave = 0x292534, kFadeIn = 0x292568;
// 0x292128 (a tail call of 0x292440)
constexpr Site kPatternHint = 0x29217C, kCentre = 0x29219C, kStepRight = 0x2921C4, kStepLeft = 0x2921EC, kTopBar = 0x292218, kBottomBar = 0x292240;
constexpr Site kTopRight = 0x292274, kTopLeft = 0x292294, kBottomRight = 0x2922B8, kBottomLeft = 0x2922DC, kPacket = 0x2922EC;

constexpr int kHintSet = 0xC;
constexpr std::uint32_t kTextPattern = 0x81;
constexpr std::uint32_t kSubOpen = 0, kSubList = 1, kSubConfirm = 2, kSubCancel = 3;
constexpr int kOptionsScreen = 5;
constexpr std::uint32_t kOptionsList = 2, kPatternItem = 4;
constexpr std::uint32_t kPacketWriter = 0x258350;
// The pattern's grey steps: the drawing copies four colour words from the executable's table at 0x32F0E8 to its stack (brightest first); the bars' grey is an immediate.
constexpr std::uint32_t kGreyTable = 0x32F0E8;
constexpr std::uint32_t kBarGrey = 0x80484848;

std::uint32_t grey(MenuKit& kit, int step) { return kit.exeWord(kGreyTable + static_cast<std::uint32_t>(step) * 4u); }

void leaveToOptions(MenuKit& kit, Site site) {
  kit.enterScreen(site, kOptionsScreen, -1, 0);
  kit.word(word::kSubMode) = kSubList;
  kit.word(word::kState) = kOptionsList;
  kit.word(word::kSelV) = kPatternItem;
}

// 0x292128
void drawPattern(MenuKit& kit) {
  hintSet(kit, kPatternHint, kHintSet);
  kit.sprite(kCentre, 0x31, 0xFA, 0x87, 0xFFFFFF, 1, grey(kit, 0));
  for (int i = 0, right = 0x142, left = 0xB2; i < 3; ++i, right += 0x48, left -= 0x48) {
    kit.sprite(kStepRight, 0x31, right, 0x87, 0xFFFFFF, 1, grey(kit, i + 1));
    kit.sprite(kStepLeft, 0x31, left, 0x87, 0xFFFFFF, 1, grey(kit, i + 1));
  }
  kit.sprite(kTopBar, 0x32, 300, 0x5D, 0xFFFFFF, 1, kBarGrey);
  kit.sprite(kBottomBar, 0x33, 300, 0x12A, 0xFFFFFF, 1, kBarGrey);
  for (int i = 0, right = 0x16A, left = 0xEE; i < 4; ++i, right += 0x3E, left -= 0x3E) {
    const std::uint32_t colour = grey(kit, i);
    kit.sprite(kTopRight, 0x32, right, 0x5D, 0xFFFFFF, 1, colour);
    kit.sprite(kTopLeft, 0x32, left, 0x5D, 0xFFFFFF, 1, colour);
    kit.sprite(kBottomRight, 0x33, right, 0x12A, 0xFFFFFF, 1, colour);
    kit.sprite(kBottomLeft, 0x33, left, 0x12A, 0xFFFFFF, 1, colour);
  }
  kit.directPacket(kPacket, kPacketWriter, {0x14, 0, 0, 0});
}

}  // namespace

// The dispatcher's case 10, then 0x292440.
MenuResult stepBrightness(MenuKit& kit, std::size_t row) {
  (void)row;   // the page keeps no words of its own
  kit.word(word::kTextId) = kTextPattern;
  std::uint32_t& subMode = kit.word(word::kSubMode);
  hintSet(kit, kHint, kHintSet);
  options::slidingList(kit, static_cast<int>(kPatternItem), kList);
  bool left = false;
  if (subMode == kSubCancel || (subMode == kSubList && kit.listCancel(kCancel, 0) != 0)) {
    left = kit.fadeOutStep(kCancelFade);
    if (!left) subMode = kSubCancel;
    else leaveToOptions(kit, kCancelLeave);
  }
  if (subMode == kSubConfirm || (!left && subMode == kSubList && kit.listConfirm(kConfirm, 0) != 0)) {
    if (!kit.fadeOutStep(kConfirmFade)) subMode = kSubConfirm;
    else leaveToOptions(kit, kConfirmLeave);
  }
  if (subMode == kSubOpen && kit.fadeInStep(kFadeIn) == 1) subMode = kSubList;
  drawPattern(kit);
  return MenuResult{};
}

}  // namespace kamata::ui::menu

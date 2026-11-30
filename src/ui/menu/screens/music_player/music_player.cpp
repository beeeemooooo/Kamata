#include "ui/menu/screens/music_player/music_player.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/options_list.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

using namespace music_player;

// ---- Sites: the addresses the original's calls return to (the trace's `ra`) ------------------------------------------------------------------------------------------------------------------------------------------
// 0x292798, state 0.
constexpr Site kConfirm = 0x292810, kConfirmFade = 0x292820, kHint = 0x29284C, kList = 0x292854, kChoice = 0x292878;
constexpr Site kCancel = 0x2928C8, kCancelFade = 0x2928D8, kLeave = 0x2928EC, kFadeIn = 0x292928;
// 0x292598, the drawing (a tail call of the screen: its calls return inside it).
constexpr Site kTitleColour = 0x29263C, kTitle = 0x292654, kName = 0x2926C8, kLeftColour = 0x29271C, kLeftArrow = 0x292734, kRightColour = 0x29275C, kRightArrow = 0x292774;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x32F120;   // "SELECT TIME OF DAY"
constexpr std::uint32_t kNames = 0x32F0F8, kNameStride = 12;   // the three names, copied onto the stack
constexpr std::uint32_t kLettersScale = 0x333840;   // the 3D letters' scale (gp - 0x6E30)
constexpr std::uint32_t kLettersMode = 0xB300;
constexpr float kLettersX = 320.0f, kLettersY = 220.0f;
constexpr std::uint32_t kStateChoose = 0;
constexpr std::uint32_t kSubOpen = 0, kSubChoose = 1, kSubCancel = 3, kSubDecided = 5;
constexpr int kTimes = 3;
constexpr int kOptionsScreen = 5;
constexpr std::uint32_t kOptionsList = 2, kOptionsSubList = 1, kItem = 5;
constexpr int kHintSet = 1;
constexpr std::uint32_t kTextFirstTime = 0x87, kTextOpening = 0x86;
constexpr std::uint32_t kTextRepeatTick = 0x78;   // the timer's tick at which the text id is set again
constexpr std::int32_t kArrowLitTicks = 9;        // the arrow of the last move is lit while the timer is 9 or less
constexpr int kArrowSize = 0x14, kArrowY = 200, kLeftX = 0x50, kRightX = 0x230, kLeftDirection = 2, kRightDirection = 3;
constexpr int kColourTitle = 0xF8, kColourArrow = 0xF5, kColourArrowLit = 0xF0;

std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// 0x292598
void draw(MenuKit& kit) {
  std::uint32_t& timer = kit.word(word::kTimer18);
  timer += 1;
  const std::uint32_t choice = kit.word(word::kSelH);
  kit.text(kTitle, 0, 0x15E, 0x46, exeText(kTitleText), kit.colour(kTitleColour, kColourTitle));
  letters3d(kit, kName, stackCopyOfExeText(kNames + choice * kNameStride), kLettersMode, kLettersX, kLettersY, kit.exeReal(kLettersScale), true);
  // The last move was to the left: the choice is the previous one less one, or 2 after 0 (the wrap).
  const std::uint32_t previous = kit.word(word::kSelHPrev);
  const bool movedLeft = choice == previous - 1 || (choice == 2 && previous == 0);
  const bool fresh = asInt(timer) <= kArrowLitTicks;
  arrow(kit, kLeftArrow, kLeftX, kArrowY, kArrowSize, kLeftDirection, kit.colour(kLeftColour, movedLeft && fresh ? kColourArrowLit : kColourArrow));
  arrow(kit, kRightArrow, kRightX, kArrowY, kArrowSize, kRightDirection, kit.colour(kRightColour, !movedLeft && fresh ? kColourArrowLit : kColourArrow));
}

// 0x292798, state 0.
void choose(MenuKit& kit, std::uint32_t& timeOfDay) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (subMode == kSubDecided || kit.listConfirm(kConfirm, 0) != 0) {
    if (!kit.fadeOutStep(kConfirmFade)) {
      subMode = kSubDecided;
    } else {
      state += 1;
      timeOfDay = kit.word(word::kSelH);
    }
  }
  hintSet(kit, kHint, kHintSet);
  options::slidingList(kit, static_cast<int>(kItem), kList);
  if (subMode == kSubChoose) {
    if (kit.listNav(kChoice, kTimes, 1, 0, 0)) {
      kit.word(word::kTimer18) = 0;
      kit.word(word::kTextId) = kit.word(word::kSelH) + kTextFirstTime;
    } else if (kit.word(word::kTimer18) == kTextRepeatTick) {
      kit.word(word::kTextId) = kit.word(word::kSelH) + kTextFirstTime;
    }
  }
  if (subMode == kSubCancel || (subMode == kSubChoose && kit.listCancel(kCancel, 0) != 0)) {
    if (!kit.fadeOutStep(kCancelFade)) {
      subMode = kSubCancel;
    } else {
      kit.enterScreen(kLeave, kOptionsScreen, -1, 0);
      subMode = kOptionsSubList;
      state = kOptionsList;
      kit.word(word::kSelV) = kItem;
    }
  }
  if (subMode == kSubOpen) {
    const int fade = kit.fadeInStep(kFadeIn);
    if (fade == 1) subMode = kSubChoose;
    else if (fade == 2) kit.word(word::kTextId) = kTextOpening;
  }
  draw(kit);
}

}  // namespace

// 0x292798
MenuResult stepMusicPlayer(MenuKit& kit, std::size_t row) {
  const std::uint32_t state = kit.word(word::kState);
  // The game runs states 1 to 3 (the hand-off to the player: D2008, D2014), which Kamata's first version does not port; nothing reaches them from the options, but `--screen` and the browser can start screen 0B.
  if (state != kStateChoose) return unportedScreen(kit.word(word::kGroup), kit.word(word::kScreen), state);
  choose(kit, kit.state().screen[row][kTimeOfDay]);
  return MenuResult{};
}

}  // namespace kamata::ui::menu

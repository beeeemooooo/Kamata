#include "ui/menu/screens/screen_position/screen_position.h"

#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/options_list.h"
#include "ui/menu/kit/ext/race_helpers.h"

namespace kamata::ui::menu {

namespace {

using namespace screen_position;
namespace race = kit::ext::race;

// ---- Sites: the addresses the original's calls return to (the trace's `ra`) ------------------------------------------------------------------------------------------------------------------------------------------
// 0x2C1570, the screen.
constexpr Site kList = 0x2C1584, kLeave = 0x2C15B8, kLeaveHint = 0x2C15DC;
// 0x2C1420, the set-up (its hint set is a tail call: the screen's return address of the set-up).
constexpr Site kArrowStart[kArrowCount] = {0x2C145C, 0x2C1474, 0x2C148C, 0x2C14A4}, kTextId = 0x2C14B4, kSetUpHint = 0x2C15F0;
// 0x2C14C8, the machine step.
constexpr Site kArrowFree[kArrowCount] = {0x2C1540, 0x2C1548, 0x2C1550, 0x2C1558};
// The handlers.
constexpr Site kFadeIn = 0x2C11E8, kFadeOut = 0x2C1408;
constexpr Site kDecisionCue = 0x2C1254, kCancelCue = 0x2C12A0, kRightRestart = 0x2C1300, kRightCue = 0x2C1310, kLeftRestart = 0x2C1344, kLeftCue = 0x2C1354;
constexpr Site kDownRestart = 0x2C1380, kDownOrCentreCue = 0x2C1398, kUpRestart = 0x2C13C4, kUpCue = 0x2C13DC;
// 0x2C0D98, the drawing.
constexpr Site kLineSites[8][3] = {{0x2C0DAC, 0x2C0DB8, 0x2C0DDC}, {0x2C0DE4, 0x2C0DF0, 0x2C0E14}, {0x2C0E1C, 0x2C0E28, 0x2C0E4C}, {0x2C0E54, 0x2C0E60, 0x2C0E84},
                                   {0x2C0E8C, 0x2C0E98, 0x2C0EBC}, {0x2C0EC4, 0x2C0ED0, 0x2C0EF4}, {0x2C0EFC, 0x2C0F08, 0x2C0F2C}, {0x2C0F34, 0x2C0F40, 0x2C0F64}};
constexpr Site kArrowStatus[kArrowCount] = {0x2C0F6C, 0x2C0FE8, 0x2C1064, 0x2C10E0};
constexpr Site kArrowLitColour[kArrowCount] = {0x2C0F98, 0x2C1014, 0x2C1090, 0x2C110C};
constexpr Site kArrowLit[kArrowCount] = {0x2C0FB8, 0x2C1034, 0x2C10B0, 0x2C112C}, kArrowDim[kArrowCount] = {0x2C0FE0, 0x2C105C, 0x2C10D8, 0x2C1154};
constexpr Site kCorner[3] = {0x2C1178, 0x2C119C, 0x2C11C0}, kPacket = 0x2C11C8;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kPacketWriter = 0x258350;
constexpr std::uint32_t kStepNotSet = 0, kStepRunning = 1, kStepDone = 2;
constexpr std::uint32_t kHandlerFadeIn = 0, kHandlerAdjust = 1, kHandlerFadeOut = 2;
constexpr std::uint32_t kAnswerNext = 1, kAnswerDone = 2;
constexpr std::uint32_t kSubOpen = 0, kSubAdjust = 1, kSubDecided = 2, kSubCancelled = 3;
constexpr int kItem = 3;                             // the options' list item of this page
constexpr int kOptionsScreen = 5;
constexpr std::uint32_t kOptionsList = 2, kOptionsSubList = 1;
constexpr int kHintEntry = 10, kHintOptions = 2;
constexpr std::uint32_t kTextAdjust = 0x80;
constexpr int kArrowRunFrom = 10, kArrowLow = 0, kArrowHigh = 10, kArrowStep = -1;
constexpr std::int32_t kLimit = 0x10, kMove = 2;
constexpr std::uint16_t kDecisionMask = 0xF7FF, kPadStart = 0x800;
constexpr std::int32_t kCueDecision = 2, kCueCancel = 1, kCueMove = 4, kCueCentre = 5;
// The entries of the arrows: up, down, left, right.
constexpr int kArrowUp = 0, kArrowDown = 1, kArrowLeft = 2, kArrowRight = 3;
constexpr int kArrowSprite[kArrowCount] = {0x80, 0x82, 0x83, 0x81};
constexpr int kArrowX[kArrowCount] = {0x133, 0x133, 0x124, 0x14E}, kArrowY[kArrowCount] = {0xC4, 0xEF, 0xD4, 0xD4};
constexpr std::uint32_t kArrowGrey = 0x80404040, kCornerTint = 0x80808080;
constexpr int kLines[8][4] = {{0, 0xE0, 0x11C, 0xE0},     {0x164, 0xE0, 0x280, 0xE0}, {0x140, 0, 0x140, 0xBC},     {0x140, 0x104, 0x140, 0x1C0},
                              {0x140, 0xBC, 0x11C, 0xE0}, {0x11C, 0xE0, 0x140, 0x104}, {0x140, 0x104, 0x164, 0xE0}, {0x164, 0xE0, 0x140, 0xBC}};
constexpr int kCornerSprite[3] = {0x84, 0x85, 0x86}, kCornerX[3] = {0, 0x1C2, 0x1C2}, kCornerY[3] = {6, 6, 0x116};

std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }
std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The screen's pool as words (the game's words by address, kPoolAddresses).
struct Pool {
  std::uint32_t* w;
  race::Animation arrow(int i) const { return race::animationOf(w + kArrows + static_cast<std::size_t>(i) * race::kAnimationWords); }
  void store(int i, const race::Animation& a) { race::storeAnimation(a, w + kArrows + static_cast<std::size_t>(i) * race::kAnimationWords); }
};

// 0x2C1420
void setUp(MenuKit& kit, Pool pool) {
  pool.w[kFoundY] = pool.w[kOffsetY];
  pool.w[kFoundX] = pool.w[kOffsetX];
  pool.w[kMachineState] = 0;
  pool.w[kHandler] = 0;
  for (int i = 0; i < kArrowCount; ++i) {
    race::Animation a = pool.arrow(i);
    race::animationStart(kit, kArrowStart[i], kFirstArrowEntry + i, a, kArrowRunFrom, kArrowLow, kArrowHigh, kArrowStep);
    pool.store(i, a);
  }
  kit.word(word::kSubMode) = kSubOpen;
  kit::ext::card::setTextId(kit, kTextId, kTextAdjust);
  hintSet(kit, kSetUpHint, kHintEntry);
}

void restartArrow(MenuKit& kit, Pool pool, int arrow, Site site) {
  race::Animation a = pool.arrow(arrow);
  race::animationRestart(kit, site, kFirstArrowEntry + arrow, a);
  pool.store(arrow, a);
}

void cue(MenuKit& kit, Site site, std::int32_t number) { kit.sound(site, SoundFn::Cue, {number, 0xFFFF, 0}); }

// 0x2C1210: port 0's pad record read directly.
std::uint32_t adjust(MenuKit& kit, Pool pool) {
  const MenuPad& pad = kit.pads().pad[0];
  std::int32_t& x = reinterpret_cast<std::int32_t&>(pool.w[kOffsetX]);
  std::int32_t& y = reinterpret_cast<std::int32_t&>(pool.w[kOffsetY]);
  if ((pad.decision & kDecisionMask) != 0) {
    kit.word(word::kSubMode) = kSubDecided;
    cue(kit, kDecisionCue, kCueDecision);
    kit.record().option_word_a = asWord(x);
    kit.record().option_word_b = asWord(y);
    return kAnswerNext;
  }
  if (pad.cancel != 0) {
    y = asInt(pool.w[kFoundY]);
    x = asInt(pool.w[kFoundX]);
    cue(kit, kCancelCue, kCueCancel);
    kit.word(word::kSubMode) = kSubCancelled;
    return kAnswerNext;
  }
  if ((pad.pressed & kPadStart) != 0) {
    x = 0;
    y = 0;
    cue(kit, kDownOrCentreCue, kCueCentre);
    return 0;
  }
  bool moved = false;
  if ((pad.repeat & kPadRight) != 0) {
    if (x < kLimit) {
      x += kMove;
      restartArrow(kit, pool, kArrowRight, kRightRestart);
      moved = true;
      cue(kit, kRightCue, kCueMove);
    }
  } else if ((pad.repeat & kPadLeft) != 0 && x > -kLimit) {
    x -= kMove;
    restartArrow(kit, pool, kArrowLeft, kLeftRestart);
    moved = true;
    cue(kit, kLeftCue, kCueMove);
  }
  if ((pad.repeat & kPadDown) != 0) {
    if (y < kLimit) {
      y += kMove;
      restartArrow(kit, pool, kArrowDown, kDownRestart);
      if (!moved) cue(kit, kDownOrCentreCue, kCueMove);
    }
  } else if ((pad.repeat & kPadUp) != 0 && y > -kLimit) {
    y -= kMove;
    restartArrow(kit, pool, kArrowUp, kUpRestart);
    if (!moved) cue(kit, kUpCue, kCueMove);
  }
  return 0;
}

// 0x2C0D98
void draw(MenuKit& kit, Pool pool) {
  for (int i = 0; i < 8; ++i) {
    const std::uint32_t c0 = kit.colour(kLineSites[i][0], 0xFB);
    const std::uint32_t c1 = kit.colour(kLineSites[i][1], 0xFB);
    gradientLine(kit, kLineSites[i][2], kLines[i][0], kLines[i][1], kLines[i][2], kLines[i][3], c0, c1, 0xFFFFFF);
  }
  for (int i = 0; i < kArrowCount; ++i) {
    const race::Animation a = pool.arrow(i);
    if (race::animationStatus(kit, kArrowStatus[i], kFirstArrowEntry + i, a) == 1) {
      kit.sprite(kArrowLit[i], kArrowSprite[i], kArrowX[i], kArrowY[i], 0xFFFFFF, 1, kit.colour(kArrowLitColour[i], 0xF8));
    } else {
      kit.sprite(kArrowDim[i], kArrowSprite[i], kArrowX[i], kArrowY[i], 0xFFFFFF, 1, kArrowGrey);
    }
  }
  for (int i = 0; i < 3; ++i) kit.sprite(kCorner[i], kCornerSprite[i], kCornerX[i], kCornerY[i], 0xFFFFFF, 1, kCornerTint);
  kit.directPacket(kPacket, kPacketWriter, {0x14, 0, 0, 0});
}

// 0x2C14C8
void machineStep(MenuKit& kit, Pool pool) {
  std::uint32_t answer = 0;
  switch (pool.w[kHandler]) {
    case kHandlerFadeIn:
      if (kit.fadeInStep(kFadeIn) == 1) {
        kit.word(word::kSubMode) = kSubAdjust;
        answer = kAnswerNext;
      }
      break;
    case kHandlerAdjust:
      answer = adjust(kit, pool);
      break;
    case kHandlerFadeOut:
      answer = kit.fadeOutStep(kFadeOut) ? kAnswerDone : 0;
      break;
    default:
      break;   // the table has three handlers; the game would call through the word after them (never reached)
  }
  draw(kit, pool);
  if ((answer & kAnswerNext) != 0) {
    pool.w[kHandler] += 1;
  } else if ((answer & kAnswerDone) != 0) {
    for (int i = 0; i < kArrowCount; ++i) {
      race::Animation a = pool.arrow(i);
      race::animationFree(kit, kArrowFree[i], kFirstArrowEntry + i, a);
      pool.store(i, a);
    }
    pool.w[kStep] = kStepDone;
  }
}

}  // namespace

// 0x2C1570
MenuResult stepScreenPosition(MenuKit& kit, std::size_t row) {
  Pool pool{kit.state().screen[row].data()};
  // The hint strip's step of the animation table (`0x2B6AC0`, in the prelude before the screen): the arrows' entries are this pool's.
  for (int i = 0; i < kArrowCount; ++i) {
    race::Animation a = pool.arrow(i);
    race::animationAdvance(a);
    pool.store(i, a);
  }
  options::slidingList(kit, kItem, kList);
  if (pool.w[kStep] == kStepNotSet) {
    setUp(kit, pool);
    pool.w[kStep] = kStepRunning;
    return MenuResult{};
  }
  machineStep(kit, pool);
  if (pool.w[kStep] == kStepDone) {
    kit.enterScreen(kLeave, kOptionsScreen, -1, 0);
    kit.word(word::kState) = kOptionsList;
    kit.word(word::kSubMode) = kOptionsSubList;
    kit.word(word::kSelV) = static_cast<std::uint32_t>(kItem);
    hintSet(kit, kLeaveHint, kHintOptions);
    pool.w[kStep] = kStepNotSet;
  }
  return MenuResult{};
}

}  // namespace kamata::ui::menu

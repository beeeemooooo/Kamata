// The engine page `0x2B5040` (VS06, VS10; docs/behaviour/menus/vs_state_06.md): the class's first car has the standard engine, its second and third a choice of the extra and the oval engine, a special car
// its own.
#include <array>
#include <bit>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/kit/ext/vs_player.h"
#include "ui/menu/kit/ext/vs_player_area.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly of 0x2B5040) -------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kNav = 0x2B5208, kConfirm = 0x2B5254, kCancelPad0 = 0x2B5284, kCancelPad = 0x2B5294;
// The page of one engine: the standard (the class's first car) and the special (the special cars) have the same code twice.
struct OneEngineSites {
  FadeSites panelFade;
  Site panelColour, panel, panelRestore;
  FadeSites nameFade, labelFade;
  Site nameColour, name, labelColour, label, speedColour, speed, labelRestore, nameRestore;
};
constexpr OneEngineSites kStandardSites{{0x2B534C, 0x2B5360, 0x2B5380}, 0x2B5388, 0x2B53A8, 0x2B53B4, {0x2B53D8, 0x2B53F4, 0x2B540C}, {0x2B5418, 0x2B542C, 0x2B5444},
                                        0x2B5454, 0x2B546C, 0x2B547C, 0x2B5494, 0x2B54C8, 0x2B54E0, 0x2B54EC, 0x2B54F8};
constexpr OneEngineSites kSpecialSites{{0x2B589C, 0x2B58B0, 0x2B58D0}, 0x2B58D8, 0x2B58F8, 0x2B5904, {0x2B5928, 0x2B5944, 0x2B595C}, {0x2B5968, 0x2B597C, 0x2B5994},
                                       0x2B59A4, 0x2B59BC, 0x2B59CC, 0x2B59E4, 0x2B5A18, 0x2B5A30, 0x2B5A3C, 0x2B5A48};
// The choice of two.
constexpr FadeSites kChoicePanelFade{0x2B5554, 0x2B5570, 0x2B5590};
constexpr Site kChoicePanelColour = 0x2B55A8, kChoicePanel = 0x2B55C8, kChoicePanelRestore = 0x2B55D4;
constexpr ArrowSites kArrows{0x2B55E8, 0x2B5600, 0x2B5614, 0x2B562C};
constexpr std::array<FadeSites, 4> kChoiceFades = {{{0x2B5658, 0x2B5680, 0x2B56A8}, {0x2B56B4, 0x2B56C8, 0x2B56E0}, {0x2B56EC, 0x2B5700, 0x2B5718}, {0x2B5724, 0x2B5738, 0x2B5750}}};
constexpr Site kChoiceName = 0x2B57C0, kChoiceLabel = 0x2B57F0, kChoiceSpeedColour = 0x2B5824, kChoiceSpeed = 0x2B583C;
constexpr Site kChoiceRestoreD = 0x2B5854, kChoiceRestoreC = 0x2B5860, kChoiceRestoreB = 0x2B586C, kChoiceRestoreA = 0x2B5878;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitle = 0x3347E8, kTitleDetail = 0x3347F0;   // "GARAGE" and the empty text
constexpr std::uint32_t kStandardName = 0x32FF60, kSpecialName = 0x334820, kEngineLabel = 0x3347F8, kSpeedFormat = 0x32FF70;   // "STANDARD", "SPECIAL", "ENGINE", "MAX %dmph"
constexpr std::uint32_t kChoiceX = 0x334800, kChoiceNames = 0x334818;   // the two choices' x (words) and their names (pointers: "EXTRA", "OVAL")
constexpr std::uint32_t kSpeeds = 0x314630;                             // the cars' top speeds (halfwords by car; the oval engine's is the next car's)
constexpr std::uint32_t kLetterY = 0x43340000, kLabelY = 0x43520000;   // 180.0 and 210.0
constexpr std::uint32_t kLetterScale = 0x333A48;                        // a float of the executable's small data
constexpr std::uint32_t kLit = 0xB000, kDim = 0xB500;
constexpr std::uint32_t kKindStandard = 0, kKindChoice = 1, kKindSpecial = 2;
constexpr int kBackdropLoading = 0x42, kBackdropFirst = 0x16, kStripEngine = 0xC, kStripChoice = 1;
constexpr int kCounterIn = 0x5A, kCounterEnter = 0x23, kHeading = 0x24, kPanel = 0x48, kCounterMost = 0x6C;

std::int32_t engine(Pool& pool) { return signedWord(pool, player_word::kEngine); }

void setBackdrop(Pool& pool, std::int32_t car) {
  if (counter(pool) <= kCounterIn) {
    setBlockByte(pool, kStripSet, 0);
    setBlockByte(pool, kBackdrop, kBackdropLoading);
    return;
  }
  const std::int32_t shown = classCar(car) ? car - car % 3 + engine(pool) : car;
  setBlockByte(pool, kBackdrop, shown + kBackdropFirst);
  setBlockByte(pool, kStripSet, playerWord(pool, player_word::kEngineKind) == kKindChoice ? kStripChoice : kStripEngine);
}

// Step 0: the engine from the area, by the car's place in its class.
void setUp(Pool& pool, std::uint32_t player, std::int32_t car) {
  const std::int32_t chosen = areaByte(pool, player, player_byte::kVariant);
  playerWord(pool, player_word::kEngine) = static_cast<std::uint32_t>(chosen);
  if (!classCar(car)) {
    playerWord(pool, player_word::kEngine) = 0;
    playerWord(pool, player_word::kEngineKind) = kKindSpecial;
  } else if (car % 3 == 0) {
    playerWord(pool, player_word::kEngine) = 0;
    playerWord(pool, player_word::kEngineKind) = kKindStandard;
  } else {
    playerWord(pool, player_word::kEngineKind) = kKindChoice;
    if (chosen < 1) playerWord(pool, player_word::kEngine) = 1;
  }
  setBlockByte(pool, kStep, 1);
}

// Step 2: Left and Right between the two engines, then the decision or the cancel.
std::optional<Handler> choose(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const int pad = static_cast<int>(player);
  if (playerWord(pool, player_word::kEngineKind) == kKindChoice) {
    std::uint32_t& selection = kit.word(word::kSelH);
    selection = static_cast<std::uint32_t>(engine(pool) - 1);
    if (kit.listNav(kNav, 2, 3, pad, 0)) {
      if (selection == 0) {
        playerWord(pool, player_word::kEngine) = 1;
        lightArrow(pool, true);
      } else if (selection == 1) {
        playerWord(pool, player_word::kEngine) = 2;
        lightArrow(pool, false);
      }
      return std::nullopt;
    }
  }
  if (kit.listConfirm(kConfirm, pad) != 0) {
    setAreaByte(pool, player, player_byte::kVariant, engine(pool));
    return nextState(pool, player, vs_state::kGearbox1, vs_state::kGearbox2);
  }
  if (kit.listCancel(kCancelPad0, 0) == 0 && kit.listCancel(kCancelPad, pad) == 0) return std::nullopt;
  return nextState(pool, player, vs_state::kCar1, vs_state::kCar2);
}

// "MAX %dmph" of the car table's speed at `index`.
std::uint32_t speedText(MenuKit& kit, std::int32_t index) {
  return u1b::bufferText(kit.context().frame, kSpeedFormat, {u1b::FormatArg::number(static_cast<std::int32_t>(kit.exeHalf(kSpeeds + 2u * static_cast<std::uint32_t>(index))))});
}

// The page of one engine (the standard or the special): the panel, the bars, the engine's name, ENGINE and the top speed.
void drawOneEngine(MenuKit& kit, Pool& pool, const OneEngineSites& s, std::uint32_t name, std::int32_t car) {
  const int ticks = counter(pool);
  if (ticks > kPanel) {
    fadeIn(kit, s.panelFade, 2, 0xFB, ticks - kPanel);
    kit.sprite(s.panel, 0x6F, 0xD5, 0x82, 0xFFFFFF, 1, kit.colour(s.panelColour, 0xFB));
    kit.colourRestore(s.panelRestore, 2, 0xFB);
    drawCarBars(kit, car, kBarsFrameEngine);
  }
  if (ticks <= kCounterIn) return;
  fadeIn(kit, s.nameFade, 3, 0xF8, ticks - kCounterIn);
  fadeIn(kit, s.labelFade, 4, 0xFB, ticks - kCounterIn);
  kit.text(s.name, 2, 0xE6, 0xAA, exeText(name), kit.colour(s.nameColour, 0xF8));
  kit.text(s.label, 2, 0xE6, 0xC1, exeText(kEngineLabel), kit.colour(s.labelColour, 0xF8));
  const std::uint32_t speed = speedText(kit, car);
  kit.text(s.speed, 1, 0xE6, 0xD8, speed, kit.colour(s.speedColour, 0xFB));
  kit.colourRestore(s.labelRestore, 4, 0xFB);
  kit.colourRestore(s.nameRestore, 3, 0xF8);
}

// The choice of two: the cursor's panel and the arrows, then both engines in 3D letters with their top speeds, the chosen lit.
void drawChoice(MenuKit& kit, Pool& pool, std::int32_t car) {
  const int ticks = counter(pool);
  const std::int32_t chosen = engine(pool) - 1;
  const std::array<std::int32_t, 2> x = {static_cast<std::int32_t>(kit.exeWord(kChoiceX)), static_cast<std::int32_t>(kit.exeWord(kChoiceX + 4))};
  if (ticks > kPanel) {
    fadeIn(kit, kChoicePanelFade, 2, 0xFB, ticks - kPanel);
    kit.sprite(kChoicePanel, 0x6F, x[static_cast<std::size_t>(chosen) & 1u] - 0x1F, 0x80, 0xFFFFFF, 1, kit.colour(kChoicePanelColour, 0xFB));
    kit.colourRestore(kChoicePanelRestore, 2, 0xFB);
    arrowPair(kit, pool, 0x13B, 0x145, 200, kArrows);   // the step 0x2B12C8 returns to 0x2B5634
    drawCarBars(kit, car, kBarsFrameEngine);
  }
  if (ticks <= kCounterIn) return;
  constexpr std::array<int, 4> kIds = {0xF0, 0xFB, 0xF5, 0xF7};
  for (std::size_t i = 0; i < kChoiceFades.size(); ++i) fadeIn(kit, kChoiceFades[i], static_cast<int>(i) + 3, kIds[i], ticks - kCounterIn);
  const float scale = kit.exeReal(kLetterScale);
  for (std::int32_t i = 0; i < 2; ++i) {
    const std::uint32_t mode = i == chosen ? kLit : kDim;
    const auto at = static_cast<float>(x[static_cast<std::size_t>(i)]);
    letters3d(kit, kChoiceName, exeText(kit.exeWord(kChoiceNames + 4u * static_cast<std::uint32_t>(i))), mode, at, std::bit_cast<float>(kLetterY), scale);
    letters3d(kit, kChoiceLabel, exeText(kEngineLabel), mode, at, std::bit_cast<float>(kLabelY), scale);
    const std::uint32_t speed = speedText(kit, car + i);
    kit.text(kChoiceSpeed, 1, x[static_cast<std::size_t>(i)] - 0xF, 0xE2, speed, kit.colour(kChoiceSpeedColour, i == chosen ? 0xFB : 0xF7));
  }
  kit.colourRestore(kChoiceRestoreD, 6, 0xF7);
  kit.colourRestore(kChoiceRestoreC, 5, 0xF5);
  kit.colourRestore(kChoiceRestoreB, 4, 0xFB);
  kit.colourRestore(kChoiceRestoreA, 3, 0xF0);
}

}  // namespace

Handler enginePage(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const std::int32_t car = checkedCar(pool, player);
  setBackdrop(pool, car);
  const std::int8_t step = signedByteAt(pool, kStep);
  if (step == 0) setUp(pool, player, car);
  if (step == 0 || step == 1) {
    if (counter(pool) > kCounterEnter) setBlockByte(pool, kStep, 2);
  } else if (step == 2) {
    if (const std::optional<Handler> left = choose(kit, pool, player)) return *left;
  }
  slotPanel(kit, pool, kTitle, 0xFB, kTitleDetail, 0xFB);   // returns to 0x2B52D8
  if (counter(pool) > kHeading) drawCarHeading(kit, pool, car);   // `0x2B15D0(player)`
  const std::uint32_t kind = playerWord(pool, player_word::kEngineKind);
  if (kind == kKindChoice) drawChoice(kit, pool, car);
  else if (kind == kKindStandard) drawOneEngine(kit, pool, kStandardSites, kStandardName, car);
  else if (kind == kKindSpecial) drawOneEngine(kit, pool, kSpecialSites, kSpecialName, car);
  stepCounter(pool, kCounterMost);
  return kStay;
}

}  // namespace kamata::ui::menu::kit::ext::vs

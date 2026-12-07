// The gearbox page `0x2B5AF8` (VS07, VS11; docs/behaviour/menus/vs_state_07.md): AT or MT in 3D letters, the cursor's panel under the chosen one.
#include <array>
#include <bit>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/vs_panel.h"
#include "ui/menu/kit/ext/vs_player.h"
#include "ui/menu/kit/ext/vs_player_area.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::kit::ext::vs {

namespace {

// ---- Sites (the jal's address plus 8, from the disassembly of 0x2B5AF8) -------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kNav = 0x2B5CC4, kConfirm = 0x2B5D0C, kCancelPad0 = 0x2B5D34, kCancelPad = 0x2B5D44;
constexpr FadeSites kLettersFadeA{0x2B5DD0, 0x2B5DF8, 0x2B5E20}, kLettersFadeB{0x2B5E2C, 0x2B5E40, 0x2B5E58};
constexpr Site kLetters = 0x2B5ED4, kLettersRestoreB = 0x2B5EE8, kLettersRestoreA = 0x2B5EF4;
constexpr ArrowSites kArrows{0x2B5F24, 0x2B5F3C, 0x2B5F50, 0x2B5F68};
constexpr FadeSites kPanelFade{0x2B5F7C, 0x2B5F90, 0x2B5FB0};
constexpr Site kPanelColour = 0x2B5FCC, kPanel = 0x2B5FEC, kPanelRestore = 0x2B5FF8;

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitle = 0x334838, kTitleDetail = 0x334840;   // "GARAGE" and the empty text
constexpr std::uint32_t kChoiceX = 0x334830, kChoiceNames = 0x334858;  // the two choices' x (words) and their names (pointers: "AT", "MT")
constexpr std::uint32_t kLettersY = 0x435C0000;                        // 220.0
constexpr std::uint32_t kLettersScale = 0x333A4C;                      // a float of the executable's small data
constexpr float kCentring = 0.5f;                                      // the share of `0x2596B8`'s width the page moves the letters by
constexpr std::uint32_t kLit = 0xB000, kDim = 0xB500;
// The backdrop's id by car and gearbox (`0x251230`'s argument once the page is in): immediates 0x2B5AF8 builds on its stack, two a car.
constexpr std::array<std::uint8_t, 2 * kCarRows> kBackdropByCar = {0x33, 0x34, 0x33, 0x34, 0x33, 0x34, 0x31, 0x32, 0x31, 0x32, 0x31, 0x32, 0x35, 0x36, 0x35, 0x36, 0x35, 0x36, 0x33, 0x34,
                                                                   0x35, 0x36, 0x35, 0x36, 0x35, 0x36, 0x35, 0x36, 0x35, 0x36, 0x33, 0x34, 0x35, 0x36, 0x35, 0x36, 0x35, 0x36, 0x37, 0x38,
                                                                   0x35, 0x36, 0x35, 0x38, 0x31, 0x32, 0x31, 0x32, 0x33, 0x34, 0x3B, 0x3C, 0x39, 0x3A};
constexpr int kBackdropLoading = 0x42;
constexpr int kCounterIn = 0x5A, kCounterEnter = 0x23, kHeading = 0x24, kPanelIn = 0x48;
constexpr std::size_t kNameMost = 16;   // ours: the longest choice name the centring reads

// The gearbox shown: 0 AT, 1 MT (the area's byte, which only the page writes); the backdrop table and the choices' x are indexed with it.
std::int32_t gearbox(Pool& pool) {
  const std::int32_t value = signedWord(pool, player_word::kGearbox);
  if (value != 0 && value != 1) core::contractViolation("the VS gearbox page holds a gearbox other than AT (0) or MT (1)");
  return value;
}

void setBackdrop(Pool& pool, std::int32_t car) {
  const bool in = counter(pool) > kCounterIn;
  setBlockByte(pool, kBackdrop, in ? kBackdropByCar[static_cast<std::size_t>(car * 2 + gearbox(pool))] : kBackdropLoading);
  setBlockByte(pool, kStripSet, in ? 1 : 0);
}

// Step 2: Left and Right, then the decision or the cancel.
std::optional<Handler> choose(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const int pad = static_cast<int>(player);
  std::uint32_t& selection = kit.word(word::kSelH);
  selection = 1;
  if (kit.listNav(kNav, 3, 1, pad, 0)) {
    if (selection == 0) {
      playerWord(pool, player_word::kGearbox) = 0;
      lightArrow(pool, true);
    } else if (selection == 2) {
      playerWord(pool, player_word::kGearbox) = 1;
      lightArrow(pool, false);
    }
    return std::nullopt;
  }
  if (kit.listConfirm(kConfirm, pad) != 0) {
    setAreaByte(pool, player, player_byte::kGearbox, gearbox(pool));
    return nextState(pool, player, vs_state::kProfile2, vs_state::kToRace);
  }
  if (kit.listCancel(kCancelPad0, 0) == 0 && kit.listCancel(kCancelPad, pad) == 0) return std::nullopt;
  return nextState(pool, player, vs_state::kEngine1, vs_state::kEngine2);
}

// `0x2596B8(name, 0)` of an executable text: the negated half width of the name in the 3D letters' advance.
float halfWidth(MenuKit& kit, std::uint32_t address, float scale) {
  std::array<std::uint8_t, kNameMost + 1> name{};
  std::size_t length = 0;
  while (length < kNameMost && (name[length] = static_cast<std::uint8_t>(kit.exeByte(address + static_cast<std::uint32_t>(length)))) != 0) ++length;
  return kit.lettersHalfWidth(name.data(), length, scale);
}

// AT and MT in 3D letters, each moved left by half its half width, the chosen lit.
void drawLetters(MenuKit& kit, Pool& pool) {
  fadeIn(kit, kLettersFadeA, 2, 0xF0, counter(pool) - kCounterIn);
  fadeIn(kit, kLettersFadeB, 3, 0xF5, counter(pool) - kCounterIn);
  const float scale = kit.exeReal(kLettersScale);
  for (std::int32_t i = 0; i < 2; ++i) {
    const std::uint32_t name = kit.exeWord(kChoiceNames + 4u * static_cast<std::uint32_t>(i));
    const float x = static_cast<float>(static_cast<std::int32_t>(kit.exeWord(kChoiceX + 4u * static_cast<std::uint32_t>(i)))) + halfWidth(kit, name, scale) * kCentring;
    letters3d(kit, kLetters, exeText(name), i == gearbox(pool) ? kLit : kDim, x, std::bit_cast<float>(kLettersY), scale);
  }
  kit.colourRestore(kLettersRestoreB, 3, 0xF5);
  kit.colourRestore(kLettersRestoreA, 2, 0xF0);
}

// The arrows, the cursor's panel and the bars.
void drawPanel(MenuKit& kit, Pool& pool, std::int32_t car) {
  arrowPair(kit, pool, 0x13B, 0x145, 200, kArrows);   // the step 0x2B12C8 returns to 0x2B5F70
  fadeIn(kit, kPanelFade, 4, 0xFB, counter(pool) - kPanelIn);
  const auto x = static_cast<std::int32_t>(kit.exeWord(kChoiceX + 4u * static_cast<std::uint32_t>(gearbox(pool))));
  kit.sprite(kPanel, 0x6E, x - 0x4A, 0xA5, 0xFFFFFF, 1, kit.colour(kPanelColour, 0xFB));
  kit.colourRestore(kPanelRestore, 4, 0xFB);
  drawCarBars(kit, car, kBarsFrameGearbox);
}

}  // namespace

Handler gearboxPage(MenuKit& kit, Pool& pool, std::uint32_t player) {
  const std::int32_t car = checkedCar(pool, player);
  setBackdrop(pool, car);
  const std::int8_t step = signedByteAt(pool, kStep);
  if (step == 0) {
    setBlockByte(pool, kStep, 1);
    playerWord(pool, player_word::kGearbox) = static_cast<std::uint32_t>(static_cast<std::int32_t>(areaByte(pool, player, player_byte::kGearbox)));
    setCounter(pool, 0);
  }
  if (step == 0 || step == 1) {
    if (counter(pool) > kCounterEnter) {
      kit.hintPort(static_cast<int>(player));
      setBlockByte(pool, kStep, 2);
    }
  } else if (step == 2) {
    if (const std::optional<Handler> left = choose(kit, pool, player)) return *left;
  }
  slotPanel(kit, pool, kTitle, 0xFB, kTitleDetail, 0xFB);   // returns to 0x2B5D80
  if (counter(pool) > kHeading) drawCarHeading(kit, pool, car);   // `0x2B15D0(player)`
  if (counter(pool) > kCounterIn) drawLetters(kit, pool);
  if (counter(pool) > kPanelIn) drawPanel(kit, pool, car);
  stepCounter(pool, -1);
  return kStay;
}

}  // namespace kamata::ui::menu::kit::ext::vs

// Screen 16, the factory: the machine `0x28F580` (docs/behaviour/menus/factory.md). Written from the decompile and the recompiled listing; sites are the return addresses of the original's calls (jal address plus 8;
// checked against walks W5, W5b, W5c and W5d). Ported: the main page (state 0 of the block's state word `0x1E30804`: the fade in, the choice among TEAM NAME, CAR DESIGN, CAR NUMBER and EXIT, the leave), the name entries (states 1
// and 2, factory_names.cpp), the colour page (state 3, factory_colour.cpp) and the car page's load and header (state 6, factory_car.cpp). The other sub-screens the items open (the number editor 4, the car page from its sub-mode 0) return `Unported`. The steps run in the order the original's one function runs them (the walk
// compares the calls in order).
#include "ui/menu/screens/factory/factory.h"

#include <optional>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu {

namespace {

using namespace factory;

// ---- Sites (state 0) -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kFadeIn = 0x28F678, kHint = 0x28F6AC, kLayout = 0x28F6B8, kNav = 0x28F71C, kConfirm = 0x28F770, kFadeOutChoice = 0x28F780, kLeaveToCarousel = 0x28F7A8;
constexpr Site kCancel = 0x28F89C, kFadeOutCancel = 0x28F8AC, kCancelLayout = 0x28F8C0, kCancelEnter = 0x28F8D0;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kSubChosen = 2, kSubLeave = 3;
constexpr std::uint32_t kNextStateTable = 0x32F058;   // the state each item opens (1, 3, 4, then 0 for EXIT and 0): five words, copied onto the machine's stack
constexpr int kHintSet = 2, kCarouselScreen = 0x15;
constexpr std::int32_t kSettled = 0x50;               // the timer past which the text id follows the selection
constexpr std::uint32_t kExitPosition = 3;
constexpr std::int32_t kCarDesign = 1, kCarNumber = 2;
constexpr std::int32_t kEmblemUnlocked = 1;   // the record's `emblem_unlock_level` from which CAR DESIGN and CAR NUMBER take the emblem's path
constexpr std::uint32_t kCarPagePrelude = 2;   // the dispatcher's prelude word the car page runs under
constexpr std::array<std::size_t, 4> kCarPageWords = {kCarTicks, kCarStage, kCarLoadIndex, kCarCursor};   // cleared by the decision, in the game's order
// Three words of the page's own the machine clears on every tick of the choice (their readers are the sub-screens, not ported yet), in the game's order.
constexpr std::size_t kScratchA = blockIndex(0x1E30864), kScratchC = blockIndex(0x1E3086C), kScratchB = blockIndex(0x1E30868);

// The text id of an item (`item + 0xE`): the hint's line.
std::uint32_t textIdOf(std::int32_t item) { return static_cast<std::uint32_t>(item + 0xE); }

// What one tick of the machine works on: the block's words and the two tables the original copies onto its stack.
struct Tick {
  MenuKit& kit;
  Items items;
  std::array<std::int32_t, 5> next{};
  std::uint32_t& state;
  std::uint32_t& sub;
  std::uint32_t& timer20;
  std::uint32_t& selV;

  explicit Tick(MenuKit& k)
      : kit(k), items(readItems(k)), state(k.word(word::kState)), sub(k.word(word::kSubMode)), timer20(k.word(word::kTimer20)), selV(k.word(word::kSelV)) {
    for (std::uint32_t i = 0; i < next.size(); ++i) next[i] = static_cast<std::int32_t>(k.exeWord(kNextStateTable + 4 * i));
  }
  std::int32_t selectedItem() const { return items.at(selV); }
};

void fadeInStep(Tick& t) {
  if (t.sub != kSubFadeIn) return;
  const int fade = t.kit.fadeInStep(kFadeIn);
  if (fade == 1) {
    t.sub = kSubChoose;   // (the game also copies the word `0x335000` to `0x335004`, the loader's heap mark: not modelled)
  } else if (fade == 2) {
    hintSet(t.kit, kHint, kHintSet);
    t.kit.layoutBlock(kLayout, t.kit.state().outside[outside_word::kLayoutFactory]);
    t.kit.word(word::kTextId) = 1;
    t.kit.word(word::kCounter) = 0;
    t.selV = 0;
  }
}

// The timer runs in every sub-mode; past `kSettled` the hint's line follows the selection.
void timerStep(Tick& t) {
  const std::int32_t before = static_cast<std::int32_t>(t.timer20);
  t.timer20 = static_cast<std::uint32_t>(before + 1);
  if (before > kSettled) t.kit.word(word::kTextId) = textIdOf(t.selectedItem());
}

void chooseStep(Tick& t) {
  if (t.sub != kSubChoose) return;
  if (t.kit.listNav(kNav, t.items.count(), 0, 0, 0)) {
    t.timer20 = 0;
    t.kit.word(word::kTextId) = textIdOf(t.selectedItem());
  }
  t.kit.word(kScratchA) = 0;
  t.kit.word(kScratchC) = 0;
  t.kit.word(kScratchB) = 0;
}

// The confirm and the fade out after it; the result is set when the tick has to stop (an item whose sub-screen is not ported).
std::optional<MenuResult> confirmStep(Tick& t) {
  if (!(t.sub == kSubChosen || (t.sub == kSubChoose && t.kit.listConfirm(kConfirm, 0)))) return std::nullopt;
  if (!t.kit.fadeOutStep(kFadeOutChoice)) {
    t.sub = kSubChosen;
    if (t.next[static_cast<std::size_t>(t.selectedItem())] == 0) {   // EXIT opens nothing: the leave below
      t.kit.word(word::kSelH) = 1;
      t.sub = kSubLeave;
    }
    return std::nullopt;
  }
  t.sub = kSubFadeIn;
  t.timer20 = 0;
  if (t.selV == kExitPosition) {
    t.kit.enterScreen(kLeaveToCarousel, kCarouselScreen, -1, 1);
    return std::nullopt;
  }
  const std::int32_t item = t.selectedItem();
  t.state = static_cast<std::uint32_t>(t.next[static_cast<std::size_t>(item)]);
  if (item == kCarDesign || item == kCarNumber) {
    // CAR DESIGN and CAR NUMBER go on by the emblem's unlock level. Below 1 the next state's page loads (the colour page, state 3; the number editor, state 4, is not ported). From 1 on the game calls `0x22C298`
    // (it clears the car tables of the library, words outside the menu block, and starts the car scene's load: not logged) and CAR DESIGN opens the car page (state 6) with the prelude word 2 and the page's four words
    // from 0x1E30860 cleared; CAR NUMBER keeps the number editor's state.
    if (t.kit.record().emblem_unlock_level < kEmblemUnlocked) {
      t.kit.word(kLoadStage) = 0;
    } else if (item == kCarDesign) {
      t.kit.word(word::kPrelude) = kCarPagePrelude;
      t.state = kStateCar;
      for (const std::size_t slot : kCarPageWords) t.kit.word(slot) = 0;
    }
    t.sub = kSubLoading;
  }
  return std::nullopt;
}

// The cancel (and the leave of the EXIT item): the fade out, then back to the carousel.
void leaveStep(Tick& t) {
  if (!(t.sub == kSubLeave || (t.sub == kSubChoose && t.kit.listCancel(kCancel, 0)))) return;
  if (!t.kit.fadeOutStep(kFadeOutCancel)) {
    t.sub = kSubLeave;
    return;
  }
  t.sub = kSubFadeIn;
  t.kit.layoutBlock(kCancelLayout, t.kit.state().outside[outside_word::kLayoutPage]);
  t.kit.enterScreen(kCancelEnter, kCarouselScreen, -1, 1);
  t.kit.word(word::kSelH) = 1;
}

}  // namespace

// 0x28F580
MenuResult stepFactory(MenuKit& kit, std::size_t row) {   // the pool (the name entries' keyboard cursor and backups) is read by the name pages only: every other word is in the menu block
  const std::uint32_t state = kit.word(word::kState);
  if (state == kStateTeam || state == kStateDriver) return stepNamePage(kit, row);
  if (state == kStateColour) return stepColourPage(kit);
  if (state == kStateCar) return stepCarPage(kit, row);
  if (state == kStateNumber) return stepNumberEditor(kit, row);
  if (state != kStateMain) return unportedScreen(kFactoryGroup, kFactoryScreen, state);
  Tick tick(kit);
  fadeInStep(tick);
  timerStep(tick);
  chooseStep(tick);
  if (const std::optional<MenuResult> stop = confirmStep(tick)) return *stop;
  leaveStep(tick);
  drawMainPage(kit, tick.items);
  return MenuResult{};
}

}  // namespace kamata::ui::menu

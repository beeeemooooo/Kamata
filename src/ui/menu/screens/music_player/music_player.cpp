#include "ui/menu/screens/music_player/music_player.h"

#include "core/race_mode.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/options_list.h"
#include "ui/menu/kit/ext/prelude.h"
#include "ui/menu/kit/ext/race_handoff.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu {

namespace {

using namespace music_player;

// ---- Sites: the addresses the original's calls return to (the trace's `ra`) ------------------------------------------------------------------------------------------------------------------------------------------
// 0x292798, state 0.
constexpr Site kConfirm = 0x292810, kConfirmFade = 0x292820, kHint = 0x29284C, kList = 0x292854, kChoice = 0x292878;
constexpr Site kCancel = 0x2928C8, kCancelFade = 0x2928D8, kLeave = 0x2928EC, kFadeIn = 0x292928;
// States 1 to 3 (disassembly; walk W3c over `k8-w3-c1`).
constexpr Site kRaceLoad = 0x2929DC, kHandOff = 0x2929F0;
constexpr Site kLoadingDraw = 0x292A2C;   // state 3's tail jump to `0x245A88` (a tail call returns to the screen's caller: the jump's own address names it)
// 0x292598, the drawing (a tail call of the screen: its calls return inside it).
constexpr Site kTitleColour = 0x29263C, kTitle = 0x292654, kName = 0x2926C8, kLeftColour = 0x29271C, kLeftArrow = 0x292734, kRightColour = 0x29275C, kRightArrow = 0x292774;

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTitleText = 0x32F120;   // "SELECT TIME OF DAY"
constexpr std::uint32_t kNames = 0x32F0F8, kNameStride = 12;   // the three names, copied onto the stack
constexpr std::uint32_t kLettersScale = 0x333840;   // the 3D letters' scale (gp - 0x6E30)
constexpr std::uint32_t kLettersMode = 0xB300;
constexpr float kLettersX = 320.0f, kLettersY = 220.0f;
constexpr std::uint32_t kStateChoose = 0, kStatePrepare = 1, kStateStreams = 2, kStateLoad = 3, kStateLoading = static_cast<std::uint32_t>(-1);   // (-1: the options' loading, where the flow comes back)
constexpr std::size_t kLoadTimer = blockIndex(0x1E30854);   // the loading screen's timer: the counter of `0x245A88`, one more each tick of state 3 plus the frame-skip word
// `gp - 0x587C` (`0x334DF4`): the fields a slow frame took beyond its own. The 0 is ours, not the game's: Kamata's ticks are fixed, so none is skipped (as in the menus' entry and the demo's wait,
// docs/behaviour/loading-screen.md 2); on a PS2 a slow frame makes the word non-zero. The oracle's timer happens to rise by exactly 1 a tick over the whole hand-off (`k8-w3-c1` 2052 to 2255).
constexpr std::uint32_t kSkippedFields = 0;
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

using Pool = std::array<std::uint32_t, kScreenPoolWords>;   // the screen's words (`kPoolAddresses`)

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

// 0x292798, state 2 (and the end of state 1): on to state 3 when the stream wait answers 1.
void stepStreams(MenuKit& kit) {
  if (kit::ext::streamsQuiet(kit)) kit.word(word::kState) += 1;
}

// 0x292798, state 1: the hub says what the loader is to load (mode 8 with the class word 1: the music player's preview), the prelude word is cleared (the menus' backdrop and strip are not drawn from the next tick
// on), the race's preparation (`0x22C298`, `0x217628`: library resets of the car slots and the loader's heap, unlogged; then the sound reset) runs, the loading timer is cleared, and the same call goes on as
// state 2. It draws nothing.
void prepare(MenuKit& kit, Pool& pool) {
  pool[kHubMode] = static_cast<std::uint32_t>(core::RaceMode::Demo);
  pool[kHubClass] = kPreviewClass;
  kit.word(word::kPrelude) = kPreludeNone;
  kit::ext::soundReset(kit);
  kit.word(kLoadTimer) = 0;
  kit.word(word::kState) += 1;
  stepStreams(kit);
}

// 0x292798, state 3: the race loader `0x217678` once a tick until it is done (the host's answer: it loads the player's preview from the hub's words, docs/status/k8/music-player.md); then back to the options'
// state -1 with the cursor on MUSIC PLAYER, and the flow's handler word becomes 0x20000: the music player, which the host runs (the exit says so; the time of day is in the hub's word the decision wrote). Every
// tick, the done one too, the timer steps and the loading animation `0x245A88` is drawn with it (the menus draw nothing else: the prelude is off).
MenuResult load(MenuKit& kit, std::uint32_t timeOfDay) {
  MenuResult result;
  if (kit.loader(kRaceLoad, LoaderFn::RaceLoad, {}) != 0) {
    kit.enterScreen(kHandOff, kOptionsScreen, -1, 1);
    kit.word(word::kState) = kStateLoading;
    kit.word(word::kSelV) = kItem;
    result.kind = MenuResultKind::Exit;
    result.code = kMenuExitMusicPlayer;
    result.payload[0] = timeOfDay;
  }
  std::uint32_t& timer = kit.word(kLoadTimer);
  timer += 1 + kSkippedFields;
  kit.directPacket(kLoadingDraw, view::loading_draw::kKind, {timer, 0, 0, 0});
  return result;
}

}  // namespace

// 0x292798
MenuResult stepMusicPlayer(MenuKit& kit, std::size_t row) {
  Pool& pool = kit.state().screen[row];
  std::uint32_t& timeOfDay = pool[kTimeOfDay];
  switch (kit.word(word::kState)) {
    case kStateChoose: choose(kit, timeOfDay); break;
    case kStatePrepare: prepare(kit, pool); break;
    case kStateStreams: stepStreams(kit); break;
    case kStateLoad: return load(kit, timeOfDay);
    default: break;   // the game's `0x292798` does nothing in another state
  }
  return MenuResult{};
}

}  // namespace kamata::ui::menu

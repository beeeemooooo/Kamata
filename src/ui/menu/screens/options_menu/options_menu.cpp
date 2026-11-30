#include "ui/menu/screens/options_menu/options_menu.h"

#include <cstddef>
#include <string_view>

#include "ui/menu/kit/ext/coming_soon_notice.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/options_list.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

using namespace options_menu;

// ---- Sites: the addresses the original's calls return to (the trace's `ra`) ------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kLayout = 0x2910C4, kOpeningHint = 0x2910E8, kResources = 0x29111C, kFadeIn = 0x2911AC;
constexpr Site kSpinnerColour = 0x291258, kSpinnerText = 0x291270, kDim = 0x2912A4, kTitleColour = 0x2912B8, kTitleText = 0x2912D0;
constexpr Site kLabelDimColour = 0x291310, kLabelDimText = 0x291328, kLabelColour = 0x291338, kLabelText = 0x291350;
constexpr Site kListHint = 0x291374, kList = 0x29137C, kListNav = 0x2913D0, kListConfirm = 0x2913EC, kSecondPadConfirm = 0x29140C;
constexpr Site kMenusLoad = 0x291064, kMusicQuery = 0x291088, kMusicStart = 0x29109C;   // state -1 (0x290FF0)
constexpr Site kRefusedCue = 0x29149C, kEnterPage = 0x2914C4;
constexpr Site kListCancel = 0x291538, kFadeOut = 0x291564, kLeaveLayout = 0x291578, kEnterMainMenu = 0x2915A0, kEnterCarousel = 0x2915D8;
// Read from the disassembly and not reached by W2 or W3: the controller pages' entry (the pad of W2's port 1 is absent, port 0's page is not ported) and the carousel's return. W3 reaches the screen position page's
// and the music player's entry (the game's `0x2914DC`: screen 0x0B, which the first version replaces with a notice, D2014).

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kSpinnerFormat = 0x32F090;   // the loading line's format, its argument a character of the spinner
constexpr std::uint32_t kSpinner = 0x334308;         // the spinner's four characters
constexpr std::uint32_t kDimRect = 0x1D6AD10;        // the dim fill's rectangle (the whole screen)
constexpr int kFirstEntry = 799, kEntryCount = 9, kHeap = 2;   // the options' resources: archive entries 799 to 807
constexpr int kHintSet = 2;
constexpr std::uint32_t kTextOptions = 1;            // the information line's text id
constexpr std::uint32_t kRefusedSound = 0x235;
constexpr std::int32_t kMenusMusicTrack = 4;   // the menus' track: started when the loading ends, unless it is playing

constexpr std::uint32_t kStateLoading = static_cast<std::uint32_t>(-1), kStateEnter = 0, kStateOpening = 1, kStateList = 2;
constexpr std::uint32_t kSubLoad = static_cast<std::uint32_t>(-2), kSubFadeIn = static_cast<std::uint32_t>(-1), kSubOpen = 0, kSubList = 1, kSubLeave = 3;
constexpr std::uint32_t kItemController1 = 0, kItemController2 = 1, kItemSound = 2, kItemScreen = 3, kItemPattern = 4, kItemMusic = 5, kItemExit = 6;
constexpr int kScreenController1 = 6, kScreenMainMenu = 4, kScreenCarousel = 0x15;
constexpr std::uint32_t kReturnToMainMenu = 2;   // the return flag `0x1E30868` the main menu set
constexpr std::uint32_t kCounterStart = 100;
constexpr std::uint32_t kPreludeHelp = 2, kPreludeProfile = 4;
constexpr std::uint32_t kCarouselItem = 5;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The screen's pool: the game's word (`kSteps`, the first), then Kamata's MUSIC PLAYER notice (kit/ext/coming_soon_notice.h, not the game's).
struct OptionsPool {
  std::uint32_t steps;
  ComingSoonNotice notice;
};
static_assert(offsetof(OptionsPool, steps) == kSteps * sizeof(std::uint32_t));
constexpr std::string_view kMusicNoticeTitle = "MUSIC PLAYER";
constexpr int kMusicNoticeColour = 0xFB;   // the options' own label colour

// The opening's drawing (state 1 and the entry tick): the loading line with its spinner, the dim, the title and the seven labels.
void drawOpening(MenuKit& kit) {
  view::MenuCallFrame& frame = kit.context().frame;
  const int quarter = asInt(kit.word(word::kFrame)) / 4;
  const int spin = quarter % 4;
  const auto character = static_cast<std::int8_t>(kit.exeByte(kSpinner + static_cast<std::uint32_t>(spin)));
  const std::uint32_t loading = kit::ext::u1b::bufferText(frame, kSpinnerFormat, {kit::ext::u1b::FormatArg::number(character)});
  kit.text(kSpinnerText, 0, 0x1AC, 0x13D, loading, kit.colour(kSpinnerColour, 0xFB));
  kit.fill(kDim, kDimRect, 0, 0, 0x280, 0x1C0, 0x40000000u, 0xFFFFFF, 1);
  kit.text(kTitleText, 0, 0xE, 0xF, kit::ext::u1b::bufferText(frame, options::kHeaderText), kit.colour(kTitleColour, 0xF3));
  int y = options::kFirstRowY;
  for (int i = 0; i < options::kItemCount; ++i) {
    const std::uint32_t label = exeText(options::kLabelTable + static_cast<std::uint32_t>(i) * options::kLabelStride);
    if (options::labelColour(kit.pads(), i) != 0xFB) {
      kit.text(kLabelDimText, 2, 0x30, y, label, kit.colour(kLabelDimColour, 0xF7));
    } else {
      kit.text(kLabelText, 2, 0x30, y, label, kit.colour(kLabelColour, 0xFB));
    }
    y += options::kRowStep;
  }
}

// States 0 and 1: the resources load and the fade in, two steps counted in the screen's word; the opening is drawn every tick.
void stepOpening(MenuKit& kit, std::uint32_t& steps) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (state == kStateEnter) {
    subMode = kSubLoad;
    kit.word(word::kPrelude) = kPreludeHelp;
    kit.layoutBlock(kLayout, kit.state().outside[outside_word::kLayoutOptions]);
    kit.word(word::kTextId) = kTextOptions;
    ++state;
    steps = 0;
  }
  hintSet(kit, kOpeningHint, kHintSet);
  if (subMode + 2u < 2u) {   // still loading (-2) or fading in (-1)
    const int answer = resourceLoad(kit, kResources, kFirstEntry, kEntryCount, kHeap);
    if (answer == 1) {
      subMode = kSubOpen;
      ++steps;
    }
    // 2 (started): the game copies the loader's nine addresses of the entries (0x1E308C8 on) to 0x1E306C0; they are the loader's, not the menus' (register D1673).
  }
  if ((subMode == kSubLoad || subMode == kSubOpen) && steps != 2 && kit.fadeInStep(kFadeIn) == 1) {
    subMode = kSubFadeIn;
    ++steps;
  }
  if (steps == 2) {
    subMode = kSubList;
    ++state;
    steps = 0;
  }
  drawOpening(kit);
}

// (The first version never reaches this state: no hand-off leaves for the player, D2014; it stays as the post-launch port's return.) State -1, where the music player's hand-off returns the flow to the menus (`0x24D388(5, -1, 1)`): the menus' own loader `0x24C838(0)` once a tick until it is done, then state 0 (the entry) with the music on the
// menus' track and the list's cursor on MUSIC PLAYER. The loader's own steps are the host's (`MenusLoad`: at once when the menus' art stayed in memory, as after a race); not walked (no walk leaves for the player).
void stepLoading(MenuKit& kit) {
  if (kit.loader(kMenusLoad, LoaderFn::MenusLoad, {0}) != 1) return;
  kit.loaderResets();
  kit.word(word::kState) = kStateEnter;   // `0x1E30804` + 1; `0x335004` = `0x335000` (a loader pointer) has no word of the port
  if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != kMenusMusicTrack) kit.sound(kMusicStart, SoundFn::MusicStart, {kMenusMusicTrack, 0});
  kit.word(word::kSelV) = kItemMusic;
}

// Whether the controller page of `port` can open: the pad is connected and identifies as the setup's pad.
bool padReady(const MenuPad& pad) { return static_cast<std::int32_t>(pad.mode) >= 1 && pad.id == kPadIdForSetup; }

// State 2: the list.
void stepList(MenuKit& kit, std::size_t row) {
  std::uint32_t& state = kit.word(word::kState);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelV);
  std::uint32_t& counter = kit.word(word::kCounter);
  hintSet(kit, kListHint, kHintSet);
  kit.word(word::kTextId) = selection + 1;
  kit.word(word::kSelH) = 0;
  if (kit.word(word::kReturnFlag) == 1 && selection == kItemExit) kit.word(word::kTextId) = 8;

  // Kamata's MUSIC PLAYER notice (D2014): while it is up it is drawn in place of the list (which would run under its two lines) and takes the buttons; the list, its cursor and its state stay as the item left them.
  OptionsPool pool = readPool<OptionsPool>(kit.state(), row);
  if (pool.notice.open != 0) {
    stepComingSoon(kit, pool.notice, kMusicNoticeTitle, kMusicNoticeColour);
    writePool(kit.state(), row, pool);
    return;
  }
  options::slidingList(kit, asInt(selection), kList);

  bool chosen = false;
  if (subMode == kSubList) {
    if (kit.listNav(kListNav, options::kItemCount, 0, 0, 0)) counter = 0;
    chosen = subMode == kSubList && kit.listConfirm(kListConfirm, 0) != 0;
  }
  // The second pad's decision also chooses its own controller item (the pad record's pressed word of port 1 against port 0's decision).
  if (!chosen) chosen = selection == kItemController2 && (kit.pads().pad[1].pressed & kit.listConfirm(kSecondPadConfirm, 0)) != 0;

  if (chosen) {
    bool enter = true;
    switch (selection) {
      case kItemController1:
      case kItemController2:
        if (!padReady(kit.pads().pad[selection])) {
          kit.sound(kRefusedCue, SoundFn::Cue, {static_cast<std::int32_t>(kRefusedSound), 0xFFFF, 3});
          enter = false;
        } else {
          kit.enterScreen(kEnterPage, kScreenController1 + asInt(selection), -1, 0);
        }
        break;
      case kItemSound:
      case kItemScreen:
      case kItemPattern:
        kit.enterScreen(kEnterPage, kScreenController1 + asInt(selection), -1, 0);
        break;
      case kItemMusic:   // the first version leaves the player out (D2014): the notice, where the game enters screen 0x0B (the time of day) and hands off to the player
        openComingSoon(pool.notice);   // drawn from the next tick, which is the notice's first (the list of this tick is already on the picture)
        writePool(kit.state(), row, pool);
        enter = false;
        break;
      case kItemExit:
        subMode = kSubLeave;
        enter = false;
        break;
      default:
        break;
    }
    if (enter) {
      counter = kCounterStart;
      selection = 0;
      state = kStateEnter;
      subMode = kSubOpen;
    }
  }

  if (subMode == kSubLeave || (subMode == kSubList && kit.listCancel(kListCancel, 0) != 0)) {
    if (selection != kItemExit) {   // the cancel button moves the cursor to Exit first
      selection = kItemExit;
      counter = 0;
    } else if (!kit.fadeOutStep(kFadeOut)) {
      subMode = kSubLeave;
    } else {
      subMode = kSubOpen;
      kit.layoutBlock(kLeaveLayout, kit.state().outside[outside_word::kLayoutPage]);
      if (kit.word(word::kReturnFlag) == kReturnToMainMenu) {
        state = kStateEnter;
        kit.word(word::kPrelude) = kPreludeNone;
        kit.enterScreen(kEnterMainMenu, kScreenMainMenu, 2, 1);
        selection = entryExists(kit.record()) ? 1 : 0;
      } else {
        kit.word(word::kPrelude) = kPreludeProfile;
        kit.enterScreen(kEnterCarousel, kScreenCarousel, 3, 1);
        kit.word(word::kSelH) = kCarouselItem;
      }
    }
  }
}

}  // namespace

// 0x290FF0
MenuResult stepOptionsMenu(MenuKit& kit, std::size_t row) {
  std::uint32_t& steps = kit.state().screen[row][kSteps];
  const std::uint32_t state = kit.word(word::kState);
  if (state == kStateEnter || state == kStateOpening) {
    stepOpening(kit, steps);
  } else if (state == kStateList) {
    stepList(kit, row);
  } else if (state == kStateLoading) {
    stepLoading(kit);
  }
  return MenuResult{};
}

}  // namespace kamata::ui::menu

// The factory's colour page: state 3 of the machine `0x28F580` (docs/behaviour/menus/factory.md). The page the CAR DESIGN item opens when the emblem is not unlocked. Sites are the return addresses of the original's
// calls (jal address plus 8; checked against walk W5b). The page's drawing, the preset copy and the backdrop are the kit's (kit/ext/colour_page.h): the New Entry screen runs the same functions.
#include "ui/menu/kit/ext/colour_page.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu::factory {

namespace {

// ---- Sites ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kHint = 0x28FBA4, kLoad = 0x28FBC4, kFadeIn = 0x28FC20, kNav = 0x28FCBC, kConfirm = 0x28FCE8, kFadeOutConfirm = 0x28FCF8, kCancel = 0x28FDBC, kFadeOutCancel = 0x28FDCC;
// The tail the page shares with the name entries (states 1 and 2, factory_bands.cpp): its first four calls are the page's own copy.
constexpr BandSites kBands = {0x28FE00, 0x28FE10, 0x28FE30, 0x28FE48};

// ---- The game's numbers ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr int kHintSet = 1;
constexpr int kCardsFirstEntry = 0x2F3, kCardsEntries = 1, kCardsHeap = 2;   // `0x274120(0x2F3, 1, 2)`: the cards' pictures
constexpr std::uint32_t kSubConfirmFade = 2, kSubCancelFade = 3;
constexpr std::uint32_t kStageDone = 2;               // the load and the fade in both finished
constexpr std::uint32_t kTextId = 10;

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The load of the cards and the fade in; both done, the choice starts. The sub-mode is -2 from the main page's decision, -1 once the fade in has finished (the load goes on), 0 once the load has (the fade in goes on).
void loadStep(MenuKit& kit, std::uint32_t& sub, std::uint32_t& stage) {
  const bool loading = sub == kSubLoading || sub == kSubLoadingLast;   // the original's test: the sub-mode plus 2 below 2, unsigned
  if (loading && resourceLoad(kit, kLoad, kCardsFirstEntry, kCardsEntries, kCardsHeap) == 1) {
    stage += 1;   // (the game also copies the word `0x1E308C8` to `0x1E306D8`, the cards' texture: not modelled)
    sub = kSubFadeIn;
  }
  if ((sub == kSubFadeIn || sub == kSubLoading) && stage != kStageDone) {
    const int fade = kit.fadeInStep(kFadeIn);
    if (fade == 1) {
      sub = kSubLoadingLast;
      stage += 1;
    } else if (fade == 2) {
      kit.word(word::kCounter) = asWord(kit::ext::colour_page::kSlideTicks);
      kit.word(word::kSelH) = asWord(kit.record().colour_preset);   // the selection starts on the record's preset (a signed byte)
      kit.word(word::kSelHPrev) = kit.word(word::kSelH);
    }
  }
  if (stage == kStageDone) {
    sub = kSubChoose;
    stage = 0;
  }
}

// The decision: the preset is stored in the record and copied to its colours, back to the main page. The fade out runs first.
void confirmStep(MenuKit& kit, const kit::ext::exe::ExeTables& tables, std::uint32_t& sub) {
  if (!(sub == kSubConfirmFade || (sub == kSubChoose && kit.listConfirm(kConfirm, 0) != 0))) return;
  if (!kit.fadeOutStep(kFadeOutConfirm)) {
    sub = kSubConfirmFade;
    return;
  }
  kit.word(word::kState) = kStateMain;
  kit.record().colour_preset = static_cast<std::int8_t>(kit.word(word::kSelH));
  sub = kSubFadeIn;
  kit::ext::colour_page::storePreset(kit, tables);
}

// The cancel: back to the main page, the record untouched.
void cancelStep(MenuKit& kit, std::uint32_t& sub) {
  if (!(sub == kSubCancelFade || (sub == kSubChoose && kit.listCancel(kCancel, 0) != 0))) return;
  if (!kit.fadeOutStep(kFadeOutCancel)) {
    sub = kSubCancelFade;
    return;
  }
  kit.word(word::kState) = kStateMain;
  sub = kSubFadeIn;
}

}  // namespace

// State 3 of `0x28F580`.
MenuResult stepColourPage(MenuKit& kit) {
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables == nullptr) return unportedScreen(kFactoryGroup, kFactoryScreen, kStateColour);   // the presets are the executable's: part of the screen's input
  std::uint32_t& sub = kit.word(word::kSubMode);
  hintSet(kit, kHint, kHintSet);
  loadStep(kit, sub, kit.word(kLoadStage));
  kit.word(word::kTextId) = kTextId;
  if (sub == kSubChoose && kit.listNav(kNav, kit::ext::colour_page::kPresetCount, 1, 0, 0)) kit.word(word::kCounter) = 0;
  confirmStep(kit, *tables, sub);
  cancelStep(kit, sub);
  if (asInt(sub) > 0) kit::ext::colour_page::draw(kit);
  drawBands(kit, kBands);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::factory

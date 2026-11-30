#include "ui/menu/machine/menu_machine.h"

#include <algorithm>

#include "career/new_record.h"
#include "career/rules/awards.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

// Sites of the handler's and the dispatcher's own calls (the trace's `ra`).
constexpr Site kHandlerDrawStateBefore = 0x24D2DC;
constexpr Site kHandlerDrawStateAfter = 0x21DF9C;   // inside the frame's closing code, which the handler tail-calls
constexpr Site kEnterMainMenu = 0x24F034;           // group 0: 0x24D388(4, 2, 1)

constexpr std::uint32_t kGroupFirstTick = 0;
constexpr std::uint32_t kMainMenuScreen = 4;
constexpr std::uint32_t kMainMenuLoadItem = 3;   // the main menu's fourth item, Load
constexpr std::uint32_t kFirstScreenGroup = 2;

// The menus' first tick, `0x24D668` (docs/status/k8/k5.md): the career record is emptied and rebuilt. The slot and the 0x1C bytes below it are zeroed, the new entry's defaults for the first difficulty are
// written (`0x27A3E8`, the career layer's `fresh_record` over the executable's tables; skipped where no reader ran), the options are set (`0x27A1A8`: the sound bytes and the pad configuration taken from the
// live pads), and the award list is cleared (`0x251620`).
constexpr std::uint8_t kDefaultVolume = 0xC;   // the options' volume bytes (the game's literal)
constexpr Site kDefaultLevelSites[3] = {0x27A1E8, 0x27A1FC, 0x27A210}, kDefaultStereoSite = 0x27A220;   // inside 0x27A1A8
void resetCareer(MenuKit& kit) {
  career::Record& record = kit.record();
  record = career::Record{};
  MenuState& state = kit.state();
  for (std::size_t i = 16; i < 23; ++i) state.outside[outside_word::kRecordPrefix + i] = 0;   // 0x1E2D140 to 0x1E2D15B
  const kit::ext::exe::ExeTables* tables = kit.context().tables.exe;
  if (tables != nullptr && tables->recordDefaults) record = career::fresh_record(*tables->recordDefaults, record, 0);
  record.option_word_a = 0;
  record.option_word_b = 0;
  record.sound_output_mode = 0;
  record.volume_2 = kDefaultVolume;
  record.volume_0 = kDefaultVolume;
  record.volume_1 = kDefaultVolume;
  // `0x27A1A8` hands them to the sound driver (K8 U4, seen in W2's trace): the three ramps' levels and the stereo word.
  kit.sound(kDefaultLevelSites[0], SoundFn::OptionLevel, {0, record.volume_0 + 1});
  kit.sound(kDefaultLevelSites[1], SoundFn::OptionLevel, {1, record.volume_1 + 1});
  kit.sound(kDefaultLevelSites[2], SoundFn::OptionLevel, {2, record.volume_2 + 1});
  kit.sound(kDefaultStereoSite, SoundFn::OptionStereo, {1 - static_cast<std::int8_t>(record.sound_output_mode)});
  if (const auto* live = kit.context().livePadConfig) {
    std::copy(live->begin(), live->begin() + record.pad_config[0].size(), record.pad_config[0].begin());
    std::copy(live->begin() + record.pad_config[0].size(), live->end(), record.pad_config[1].begin());
  }
  career::clear_awards(record);
}

// The dispatcher `0x24EF48`.
MenuResult dispatch(MenuKit& kit) {
  ++kit.word(word::kFrame);

  // The prelude (`0x32B060`: the fade colour, the picture, `0x274588`) is drawn by `kit/ext/prelude` for all four cases (U1a: 1 and 2; K3: the profile strip of 3 and 4 and the picture's hint strip).
  if (kit.word(word::kPrelude) != kPreludeNone && !drawPrelude(kit)) return unportedScreen(kit.word(word::kGroup), kit.word(word::kScreen), 0, kit.word(word::kPrelude));

  if (kit.word(word::kGroup) == kGroupFirstTick) {
    resetCareer(kit);   // `0x24D668`
    // The cursor the menus' loader left: Load when the card holds a save, else the item the entry already has (0 from the title). A career in memory moves it to Continue on the main menu's first fade step.
    const std::uint32_t kept = cardHoldsSave(kit.context().store) ? kMainMenuLoadItem : kit.word(word::kSelV);
    kit.enterScreen(kEnterMainMenu, static_cast<int>(kMainMenuScreen), static_cast<int>(kFirstScreenGroup), 1);
    kit.word(word::kPrelude) = kPreludeNone;
    kit.word(word::kSelV) = kept;
    return MenuResult{};
  }

  const int row = findScreen(kit.word(word::kGroup), kit.word(word::kScreen));
  if (row < 0) return unportedScreen(kit.word(word::kGroup), kit.word(word::kScreen), 0);
  return screenRegistry()[static_cast<std::size_t>(row)].step(kit, static_cast<std::size_t>(row));
}

}  // namespace

MenuState makeMenuStart() { return MenuState{}; }

MenuResult stepMenu(MenuState& state, const MenuPads& pads, MenuContext& context) {
  context.frame.clear();
  context.calls.reset();
  MenuKit kit(state, pads, context);
  // The menu tick's handler (`0x24D290`) brackets the dispatcher with the draw state of the 2D layer.
  kit.drawState(kHandlerDrawStateBefore, {1, 6, 0x40, 1, 0, 0, 1, 2});
  const MenuResult result = dispatch(kit);
  kit.drawState(kHandlerDrawStateAfter, {1, 0, 0, 1, 0, 0, 1, 3});
  return result;
}

}  // namespace kamata::ui::menu

#pragma once
// What the factory's files share (factory.cpp the machine `0x28F580`, factory_list.cpp the main page's drawing `0x28BAF8`). Private to the screen's files. docs/behaviour/menus/factory.md.
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/ext/loading_line.h"
#include "ui/menu/kit/ext/name_keyboard.h"
#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/factory/factory.h"

namespace kamata::ui::menu::factory {

// The pair `Unported` names, and the machine's state words (`0x1E30804`) of the pages that are ported.
inline constexpr int kFactoryGroup = 3, kFactoryScreen = 0x16;
inline constexpr std::uint32_t kStateMain = 0, kStateTeam = 1, kStateDriver = 2, kStateColour = 3, kStateNumber = 4, kStateCar = 6;
// The sub-mode `0x1E30828`: 0 the fade in, 1 the choice (both pages); -2 the colour page loading (set by the main page's decision), -1 once its fade in has finished and the load goes on. The word `0x1E3085C` counts
// what the colour page has finished: its load and its fade in.
inline constexpr std::uint32_t kSubFadeIn = 0, kSubChoose = 1;
inline constexpr std::uint32_t kSubLoading = 0xFFFFFFFE, kSubLoadingLast = 0xFFFFFFFF;
inline constexpr std::size_t kLoadStage = blockIndex(0x1E3085C);
// The executable's "%s" the factory's pages format one string with (the main page's hint, the car page's name).
inline constexpr std::uint32_t kStringFormat = 0x3342B0;
// The car page's copy of the loading line's format and spinner (the machine's loads and the car sub-page's reload).
inline constexpr kit::ext::LoadingLine kLoadingLine{0x32EFD8, 0x3342F0};
// The car page's own words of the block (0x1E30860 to 0x1E3086C, cleared by the decision that opens it): its tick count, a stage word, the paint load's index (0 to 9) and the cursor on the owned cars.
inline constexpr std::size_t kCarTicks = blockIndex(0x1E30860), kCarStage = blockIndex(0x1E30864), kCarLoadIndex = blockIndex(0x1E30868), kCarCursor = blockIndex(0x1E3086C);

// The page's items by position, as the machine and the drawing build them onto their stacks: five words copied from the executable's table (`0x32ED10`: 0, 1, 2, 3, 4), the fifth the count of positions drawn, and
// when the record's `points_unlock_done` is 0 the third item becomes 3 (EXIT) and the count is one less (CAR NUMBER is not offered). `ids[position]` is the item (0 TEAM NAME, 1 CAR DESIGN, 2 CAR NUMBER, 3 EXIT).
struct Items {
  std::array<std::int32_t, 5> ids{};
  std::int32_t count() const { return ids[4]; }
  // The item at a selection. The list navigation keeps the selection below the count, so a word outside the list does not happen in the game; the original's code would read the first item, and so does this.
  std::int32_t at(std::uint32_t selection) const { return ids[selection < ids.size() ? selection : 0]; }
};
Items readItems(MenuKit& kit);

// The car page's own words (gp words 0x3342DC to 0x3342EC): the page (`0x28E148`'s switch word), the colour edit's swatch as the page left it, the swatch, the palette's column and the colour's part (0 to 2 one
// channel, 3 all three; the palette's row).
struct CarPageWords {
  std::uint32_t page = 0, savedSwatch = 0, swatch = 0, paletteColumn = 0, part = 0;
};
// The car page's backups (0x1E30B90 to 0x1E30C37): the record's 0x4C bytes from `car_state` (0x1E2D1C8) as the page found them (restored by UNDO and by the cancel), then the single bytes the sub-pages put
// back on their cancel (0x1E30BFF the style, 0x1E30C00 the variant, 0x1E30C01 the colour set, 0x1E30C02 the preset) and the colour sets (0x1E30C08, twelve bytes a set) the colour edit puts back.
inline constexpr std::uint32_t kCarBackupAddress = 0x1E30B90;
inline constexpr std::size_t kCarBackupBytes = 0xA8;
// The number editor's words: its step (gp - 0x5CA8, 0x3349C8: 0 not set up, 1 running, 2 finished), the machine's record the word 0x3349CC points at (0x1DAC350: the machine's state, its handler, the focus
// 0 none, 1 the tens, 2 the ones, the number) and its five animations, entries 4 to 8 of the table 0x1DABEC0 (4 the focus box, 5 and 6 the two wheels' frames, 7 and 8 the two wheels' turns).
struct NumberEditorWords {
  std::uint32_t step = 0;
  std::uint32_t machineState = 0, handler = 0, focus = 0, number = 0;
  std::array<std::uint32_t, 5 * 6> animations{};
};
inline constexpr int kNumberFirstAnimation = 4, kNumberAnimations = 5;

// What the screen keeps outside the menu block (its pool, `MenuState::screen`). Its first words are the game's words `kPoolAddresses` names, in that order (the walks' rows `factory_car...` and
// `factory_number...` seed and compare them: the traces from W5e on hold their blocks): the car page's words and backups and the number editor's. Then the name entries' keyboard (the cursor, the game's globals
// 0x3341E4 to 0x3341EC, and the two names as they were when the page was entered, 0x1D6ACD8 and 0x1D6ACF0, restored on Back) and the car scene's load step (0x3342B4). The cursor is zero whenever a name is
// accepted or the page is left by Back, so no cursor outlives the page.
struct FactoryPool {
  CarPageWords car;
  std::array<std::uint8_t, kCarBackupBytes> carBackup{};
  NumberEditorWords number;
  kit::ext::name_entry::EntryPool names;
  std::uint32_t sceneStep = 0;
};
static_assert(fitsPool<FactoryPool>);
static_assert(offsetof(FactoryPool, carBackup) == 5 * 4 && offsetof(FactoryPool, number) == (5 + 42) * 4 && offsetof(FactoryPool, names) == kPoolWords * sizeof(std::uint32_t),
              "the pool's first words are the game's words of `kPoolAddresses`, in that order");
static_assert(offsetof(FactoryPool, number) + offsetof(NumberEditorWords, number) == kNumberWord * sizeof(std::uint32_t), "`kNumberWord` is the editor's number in the pool");

// State 4 of `0x28F580` (factory_number.cpp): the car number editor `0x2C2AE8`. `row` is the screen's pool.
MenuResult stepNumberEditor(MenuKit& kit, std::size_t row);

// State 3 of `0x28F580` (factory_colour.cpp): the colour page.
MenuResult stepColourPage(MenuKit& kit);

// States 1 and 2 of `0x28F580` (factory_names.cpp): the team name and the driver name on the keyboard. `row` is the screen's pool.
MenuResult stepNamePage(MenuKit& kit, std::size_t row);

// State 6 of `0x28F580` (factory_car.cpp): the car page CAR DESIGN opens once the emblem is unlocked. Ported: its load (the car scene, the nine paints) and its header `0x28CF20`; the page proper (sub-mode 0 on)
// returns `Unported`.
MenuResult stepCarPage(MenuKit& kit, std::size_t row);

// The tail the colour page and the name entries end on (factory_bands.cpp): the colour entry 0xF6 faded to 0x1E, a band over the top (to 0x6C) and one over the bottom (from 0x140), then the tiled backdrop `0x290350`.
// The bottom band and the backdrop are one piece of code the three states jump to; the first four calls are each state's own copy, so their sites are the caller's.
struct BandSites {
  Site save, fade, topColour, topFill;
};
void drawBands(MenuKit& kit, const BandSites& sites);

// 0x28BAF8: the page's title, the items with their shadows, the selected item's hint faded in beside it, the selection bar and the class screen's backdrop. Steps the counter `0x1E3081C`.
void drawMainPage(MenuKit& kit, const Items& items);

}  // namespace kamata::ui::menu::factory

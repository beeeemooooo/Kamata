#pragma once
// What the car page's files share (factory_car.cpp the state's machine, factory_car_page.cpp its sub-pages `0x28E148`, factory_car_draw.cpp the drawings `0x28D288`, `0x28C110`, `0x28C4E0`, `0x28CB98`,
// `0x28BFB8`). Private to the factory's files. docs/behaviour/menus/factory.md section 4.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "ui/menu/screens/factory/factory_internal.h"

namespace kamata::ui::menu::factory::car {

// The sub-pages of the car page (the word `0x3342DC`): 0 the list of nine items, 1 the style, 2 the colours, 3 the colour set, 4 the preset, 5 the car, 6 the variant.
enum Page : std::uint32_t { kList = 0, kStyle = 1, kColours = 2, kSet = 3, kPreset = 4, kCar = 5, kVariant = 6 };
// The colours page's own state (the block's flag word `0x1E30808`): 0 the choice between RGB and the palette, 1 and 2 the swatch, 3 the RGB edit, 4 the palette.
inline constexpr std::uint32_t kColoursChoose = 0, kColoursSwatchFirst = 1, kColoursSwatchLast = 2, kColoursRgbEdit = 3, kColoursPalette = 4;

// The backups' offsets in `FactoryPool::carBackup` (the game's address less 0x1E30B90): the record's 0x4C bytes from `car_state`, the style, the variant, the colour set and the preset kept by the sub-pages
// for their cancel, and the colour sets (twelve bytes a set).
inline constexpr std::size_t kRecordBackup = 0, kRecordBackupBytes = 0x4C, kRecordBackupOffset = 0x68;   // the record's slot offset of `car_state`
inline constexpr std::size_t kStyleBackup = 0x6F, kVariantBackup = 0x70, kSetBackup = 0x71, kPresetBackup = 0x72, kColourSetsBackup = 0x78;

// The record's 0x4C bytes from `car_state` into the backup (the page's fade in), and back (UNDO, the cancel item's leave), through the career layer's codec.
void backupRecord(MenuKit& kit, FactoryPool& pool);
void restoreRecord(MenuKit& kit, const FactoryPool& pool);

// A swatch's channel of the record's colour sets (`0x1E2D1F0 + 12 set + 3 swatch + channel`).
std::uint8_t& channel(career::Record& record, int set, int swatch, int which);
// The record's current colour set (`colour_slot`).
int currentSet(const career::Record& record);
// A car table row the page lists: won (its `car_state` byte above 1) and not the third of its class (the original's `row % 3 == 2` skip). The list, the cursor's row and the car sub-page's cursor all count
// these rows from 0.
bool listedCar(const career::Record& record, int row);
// The owned cars the page lists (the rows 0 to 17 that are won, but the third of each class): their rows and models (the car table's first halfword), at most 18.
struct OwnedCars {
  std::array<std::uint32_t, 0x12> rows{};
  std::array<std::uint32_t, 0x12> models{};
  int count = 0;
};
OwnedCars ownedCars(MenuKit& kit);
// The car table's row of the owned car at `cursor` (the page's cursor word `0x1E3086C`, the machine's own loop of `0x28F580` state 6); none past the list.
std::optional<std::uint32_t> cursorRow(MenuKit& kit, int cursor);
// The car the host builds for the page (an addition of ours, as the garage's list set: D1946): the cursor's car painted in the record's colour set with the record's style, named every tick of the page from its loads on.
void nameCarSet(MenuKit& kit);
// The car object the page shows and paints (`0x22BE78`'s first argument and the slot of `0x1DB2AB0`): the style plus three times the variant.
int carSlot(const career::Record& record);

// 0x28E148: one tick of the page (its sub-page is the pool's word `0x3342DC`).
void runPage(MenuKit& kit, FactoryPool& pool);

// The drawings. `tail` is the caller's site of a function whose last call is a tail call (the colour slot restored).
void drawPreview(MenuKit& kit, std::uint32_t page);                                        // 0x28D288
void drawSwatchList(MenuKit& kit, Site tail, int swatch, int level);                      // 0x28C110
void drawRgbEditor(MenuKit& kit, int swatch, int part);                                   // 0x28C4E0
void drawPalette(MenuKit& kit, Site tail, int column, int row);                           // 0x28CB98
void drawSetsPreview(MenuKit& kit);                                                       // 0x28BFB8
// `0x22BE78(slot, swatches...)`: the paint of the page's car (a helper call, not compared; the host's paint is register row D1946).
void paintCar(MenuKit& kit, Site site);

}  // namespace kamata::ui::menu::factory::car

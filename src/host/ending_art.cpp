#include "host/ending_art.h"

#include <algorithm>
#include <cstdio>
#include <utility>
#include <vector>

#include "assets/menu/ending_art.h"
#include "host/ending_picture_fill.h"
#include "view/ending_roll.h"

namespace kamata::host {

void loadEndingArt(MenuData& data) {
  auto read = assets::readEndingArt(*data.game, data.image);
  if (!read.ok()) {
    std::fprintf(stderr, "menus: no ending art (%s)\n", read.error.c_str());
    return;
  }
  assets::EndingArt& art = read.value;
  std::vector<assets::RgbaSheet>& sheets = data.art.sheets;

  // The pictures: three slot sheets of the table's largest picture, written when the roll shows a picture (`EndingPictureFill`).
  auto fill = std::make_unique<EndingPictureFill>(std::move(art.pack), art.pictures.maxWidth, art.pictures.maxHeight, static_cast<std::int32_t>(sheets.size()));
  data.layers->useEnding(fill->firstSheet(), fill->width(), fill->height());
  for (std::size_t slot = 0; slot < EndingPictureFill::kSlots; ++slot) sheets.push_back(fill->blank());
  data.endingPictures = std::move(fill);

  // The staff roll's names: its fonts (`view::ending_roll::kFontDescriptors`), each grid cut out of the texture 0x39 as a sheet. A font that does not cut is said; its names are then counted as not drawn.
  std::vector<std::pair<std::int32_t, std::int32_t>> rollFonts;
  for (const assets::MenuFont& f : data.art.fonts) {
    if (std::find(view::ending_roll::kFontDescriptors.begin(), view::ending_roll::kFontDescriptors.end(), f.font.id) == view::ending_roll::kFontDescriptors.end()) continue;
    auto sheet = assets::endingFontSheet(art.textures.roll, f.font);
    if (!sheet.ok()) {
      std::fprintf(stderr, "menus: the staff roll's font %d: %s\n", f.font.id, sheet.error.c_str());
      continue;
    }
    rollFonts.emplace_back(f.font.id, static_cast<std::int32_t>(sheets.size()));
    sheets.push_back(std::move(sheet.value));
  }
  data.layers->useRollFonts(rollFonts);

  // The title cards' pictures (the texture 0x38's cells) and the lit grid.
  data.layers->useEndingCards(art.cards, data.game->release().menu.ending.cardTable, art.textures.cardCells, static_cast<std::int32_t>(sheets.size()));
  for (assets::PackedCellSheet& cell : art.textures.cardCells) sheets.push_back(std::move(cell.sheet));   // in the cells' order, as `useEndingCards` named them
  sheets.push_back(assets::endingGlowSheet());                                                           // and the grid's tile last
}

}  // namespace kamata::host

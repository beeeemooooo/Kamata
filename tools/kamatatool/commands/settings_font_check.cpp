#include "commands/settings_font_check.h"

#include <algorithm>
#include <cstdio>

#include "assets/menu/menu_info_tables.h"
#include "render/frontend/texture_id.h"

namespace kamata::tool {
namespace {

// The alpha of every pixel of a cell of a sheet (the text is tinted by the call's colour, so the texel's own colour does not matter); a pixel past the sheet is 0.
using Mask = std::vector<std::uint8_t>;
Mask maskOfCell(const assets::RgbaSheet& sheet, int x0, int y0, int width, int height) {
  Mask mask;
  mask.reserve(static_cast<std::size_t>(width * height));
  for (int y = y0; y < y0 + height; ++y) {
    for (int x = x0; x < x0 + width; ++x) {
      const bool inside = x >= 0 && y >= 0 && x < static_cast<int>(sheet.width) && y < static_cast<int>(sheet.height);
      mask.push_back(inside ? sheet.rgba[(static_cast<std::size_t>(y) * sheet.width + static_cast<std::size_t>(x)) * 4 + 3] : std::uint8_t{0});
    }
  }
  return mask;
}

int inkOf(const Mask& mask) { return static_cast<int>(std::count_if(mask.begin(), mask.end(), [](std::uint8_t a) { return a != 0; })); }

const assets::RgbaSheet* sheetOf(const assets::MenuArt& art, render::TextureId id) {
  if (id == render::kNoTexture || !render::isHudTexture(id)) return nullptr;
  const std::size_t index = static_cast<std::size_t>(static_cast<std::uint32_t>(id) - static_cast<std::uint32_t>(render::kFirstHudTexture));
  return index < art.sheets.size() ? &art.sheets[index] : nullptr;
}

// Fills the row's character lists from `maskOf(character)`, the character's cell.
template <typename MaskOf>
void classify(FontCheckRow& row, MaskOf maskOf) {
  for (const char c : kCheckedCharacters) {
    const Mask mask = maskOf(static_cast<std::uint8_t>(c));
    const int ink = inkOf(mask);
    if (c == ' ') {
      row.inkOfSpace = ink;
      continue;   // the space draws nothing by design: not listed
    }
    (ink > 0 ? row.drawn : row.missing).push_back(c);
    if (ink > 0 && c >= 'a' && c <= 'z') {
      ++row.lowerCase;
      if (mask != maskOf(static_cast<std::uint8_t>(c - 'a' + 'A'))) ++row.lowerDistinct;
    }
    if (ink > 0 && c >= 'A' && c <= 'Z') ++row.upperCase;
  }
}

}  // namespace

std::vector<FontCheckRow> checkFonts(const assets::MenuArt& art, const render::menu::MenuLayerArt& layerArt, const ui::pc_settings::InfoFont& info) {
  std::vector<FontCheckRow> rows;
  for (std::size_t d = 0; d < layerArt.fonts.size(); ++d) {
    const render::menu::MenuFontArt& font = layerArt.fonts[d];
    const assets::RgbaSheet* sheet = sheetOf(art, font.texture);
    if (sheet == nullptr || font.cellsPerRow <= 0) continue;
    FontCheckRow row;
    row.descriptor = static_cast<int>(d);
    row.cellWidth = font.cellWidth;
    row.cellHeight = font.cellHeight;
    for (const assets::MenuFont& f : art.fonts) {
      if (f.font.id == row.descriptor) row.pictures = static_cast<int>(f.pictures.size());
    }
    classify(row, [&](std::uint8_t c) {
      const int index = static_cast<int>(c) - static_cast<int>(ui::pc_settings::kFirstCharacter);
      const int column = index % font.cellsPerRow, line = index / font.cellsPerRow;
      return maskOfCell(*sheet, column * font.cellWidth, line * font.cellHeight, font.cellWidth, font.cellHeight);
    });
    rows.push_back(std::move(row));
  }
  // The information line's glyphs: 16 by 16 cells, 32 across, on the picture of sprite 0.
  if (!layerArt.sprites.empty()) {
    if (const assets::RgbaSheet* sheet = sheetOf(art, layerArt.sprites[0].texture)) {
      FontCheckRow row;
      row.descriptor = -1;
      row.cellWidth = row.cellHeight = ui::pc_settings::kInfoCell;
      row.pictures = 1;
      classify(row, [&](std::uint8_t c) {
        const std::uint32_t glyph = info.glyph[c - ui::pc_settings::kFirstCharacter];
        const int cell = ui::pc_settings::kInfoCell;
        return maskOfCell(*sheet, static_cast<int>(glyph % 32) * cell, static_cast<int>(glyph / 32) * cell, cell, cell);
      });
      rows.push_back(std::move(row));
    }
  }
  return rows;
}

bool readInfoFont(const assets::ExecutableImage& image, ui::pc_settings::InfoFont& font, std::string& error) {
  const auto tables = assets::readInfoGlyphTables(image);
  if (!tables.ok()) {
    error = tables.error;
    return false;
  }
  static_assert(assets::kInfoGlyphCharacters == ui::pc_settings::kCharacters);
  font.glyph = tables.value.glyph;
  font.advance = tables.value.advance;
  return true;
}

std::string fontCheckMarkdown(const std::vector<FontCheckRow>& rows) {
  std::string out = "| font | cell | pictures | upper | lower | lower unlike upper | drawn (of `A-Za-z0-9.,:;%-/()'!?`) | empty |\n|---|---|---|---|---|---|---|---|\n";
  for (const FontCheckRow& r : rows) {
    char line[512];
    const std::string name = r.descriptor < 0 ? "info line" : std::to_string(r.descriptor);
    std::snprintf(line, sizeof line, "| %s | %dx%d | %d | %d/26 | %d/26 | %d/26 | `%s` | `%s` |\n", name.c_str(), r.cellWidth, r.cellHeight, r.pictures, r.upperCase, r.lowerCase, r.lowerDistinct, r.drawn.c_str(), r.missing.c_str());
    out += line;
  }
  return out;
}

}  // namespace kamata::tool

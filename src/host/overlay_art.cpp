#include "host/overlay_art.h"

#include <algorithm>
#include <vector>

#include "assets/menu/menu_info_tables.h"

namespace kamata::host {

namespace {

// The files the Options page has loaded when it draws (the menus' common loads, then its own nine: `0x24C838`): of a sprite several files write, the newest one's picture is the sprite, as on that page. The menu's
// sprites (the bar, the arrow, the panel, the hint strip's glyphs) look as they do there (docs/status/settings/s0.md 6.3).
std::vector<std::uint32_t> optionsPageEntries() {
  std::vector<std::uint32_t> loaded = {515, 760, 761, 525, 757, 758, 759};
  for (std::uint32_t entry = 799; entry < 808; ++entry) loaded.push_back(entry);
  return loaded;
}

ui::pc_settings::PageMetrics metricsOf(const MenuLayers& layers, const assets::InfoGlyphTables& info, const std::array<std::uint32_t, 9>& hints) {
  ui::pc_settings::PageMetrics metrics;
  const auto& fonts = layers.art().fonts;
  for (std::size_t i = 0; i < metrics.font.size() && i < fonts.size(); ++i) metrics.font[i] = fonts[i].advance;
  metrics.info.glyph = info.glyph;
  metrics.info.advance = info.advance;
  metrics.hintSprites = hints;
  return metrics;
}

}  // namespace

core::Outcome<std::unique_ptr<OverlayArt>> OverlayArt::make(const std::filesystem::path& disc, unsigned threads, std::stop_token stop) {
  using Result = core::Outcome<std::unique_ptr<OverlayArt>>;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) return Result::failure("the settings menu's disc: " + game.error);
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) return Result::failure("the settings menu's executable: " + bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure("the settings menu's executable: " + image.error);
  std::unique_ptr<OverlayArt> out(new OverlayArt(std::move(image.value)));
  out->game = std::move(game.value);
  auto art = assets::buildMenuArt(*out->game, out->image, threads, std::move(stop));
  if (!art.ok()) return Result::failure("the settings menu's pictures: " + art.error);
  out->art = std::move(art.value);
  auto tables = MenuTables::make(out->image, out->game->release());
  if (!tables.ok()) return Result::failure(tables.error);
  out->tables = std::move(tables.value);
  const auto info = assets::readInfoGlyphTables(out->image);
  if (!info.ok()) return Result::failure(info.error);
  const auto hints = assets::readHintSprites(out->image);
  if (!hints.ok()) return Result::failure(hints.error);
  out->layers = std::make_unique<MenuLayers>(out->art, *out->tables);
  out->layers->setLoaded(optionsPageEntries(), 1);
  out->metrics = metricsOf(*out->layers, info.value, hints.value);
  return Result::success(std::move(out));
}

}  // namespace kamata::host

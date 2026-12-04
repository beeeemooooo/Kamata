#pragma once
// What the settings menu draws with, read from the user's disc by the overlay itself (ours, docs/SETTINGS_PLAN.md 2.1 and docs/status/settings/s0.md section 6): the menus' pictures and fonts (`assets::MenuArt`, a few
// seconds on a worker thread), the kit's tables over the executable (the layer builder's text and sprite lookup), the layer conversion with a fixed list of loaded files (the Options page's, so the same sprite is the same
// picture whatever screen is behind the menu), and the page's metrics (the fonts' advances, the information line's glyphs, the hint strip's sprites). It needs no screen and no menus loaded: the first start opens the menu
// over the logo. Nothing here touches the GPU; the live run uploads `art.sheets` (host/live/overlay_pictures.h). Not movable: the layers refer to the art and the tables inside it.
#include <filesystem>
#include <memory>
#include <stop_token>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/menu/menu_art.h"
#include "core/outcome.h"
#include "host/menu_layers.h"
#include "host/menu_tables.h"
#include "ui/pc_settings/page.h"

namespace kamata::host {

struct OverlayArt {
  // Reads the art from `disc` on the calling thread, its picture sources played on `threads` threads (the art is the same for every count); `stop` ends it early.
  static core::Outcome<std::unique_ptr<OverlayArt>> make(const std::filesystem::path& disc, unsigned threads, std::stop_token stop = {});
  OverlayArt(const OverlayArt&) = delete;
  OverlayArt& operator=(const OverlayArt&) = delete;

  std::unique_ptr<assets::GameFiles> game;
  assets::ExecutableImage image;
  assets::MenuArt art;
  std::unique_ptr<MenuTables> tables;
  std::unique_ptr<MenuLayers> layers;
  ui::pc_settings::PageMetrics metrics;

 private:
  explicit OverlayArt(assets::ExecutableImage executable) : image(std::move(executable)) {}
};

}  // namespace kamata::host

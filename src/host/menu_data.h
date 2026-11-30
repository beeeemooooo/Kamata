#pragma once
// What the menus read of the user's game, made once at load, only for a `--menus` run (K8 H0; D55: at load): the executable, the menus' pictures and colour table (`assets::MenuArt`, about 18 seconds: every picture
// source is played) and the kit's tables over the executable (`MenuTables`). Not movable (the tables and the layers refer to the executable and the art inside it).
#include <filesystem>
#include <memory>
#include <stop_token>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/menu/menu_art.h"
#include "core/outcome.h"
#include "host/ending_picture_fill.h"
#include "host/menu_figure.h"
#include "host/menu_layers.h"
#include "host/menu_mode_band.h"
#include "host/menu_tables.h"
#include "host/menu_text_bank.h"
#include "host/turntable_frames.h"

namespace kamata::host {

struct MenuData {
  // Reads the menus' art and tables from `disc`; the art's sources are played on `threads` threads (the art is the same for every count, `assets::buildMenuArt`). `stop` ends the art's build early (a failure).
  static core::Outcome<std::unique_ptr<MenuData>> make(const std::filesystem::path& disc, unsigned threads = 1, std::stop_token stop = {});
  MenuData(const MenuData&) = delete;
  MenuData& operator=(const MenuData&) = delete;

  std::filesystem::path disc;               // where the game was opened from: a worker that builds a scene opens a game of its own (a `GameFiles` is not shared between threads)
  std::unique_ptr<assets::GameFiles> game;
  assets::ExecutableImage image;
  assets::MenuArt art;
  std::unique_ptr<MenuTables> tables;
  std::unique_ptr<MenuTextBank> textBank;   // the information line's texts (null when the archive's layout entry did not read: the line then draws nothing)
  std::unique_ptr<MenuModeBand> band;       // the mode band's pictures (null when the pack did not read: the band is empty); its sheet follows the oval's, the opening's 13 follow it
  std::unique_ptr<EndingPictureFill> endingPictures;   // K8: the ending's pictures, decoded as the staff roll shows them (null when the ending's art did not read)
  std::unique_ptr<MenuLayers> layers;
  std::unique_ptr<MenuLayers> pauseLayers;   // the race-side screens' own conversion (the pause K8 H3, the game's results K8 H4, the replay's overlay K8 RP); always made with the data
  // K8 U6: the course card's 14 3D scenes (slot course + 7 * reverse) as the layer builder draws them; a slot that did not read is an empty scene (no path: the card's camera stays put and nothing is
  // drawn). Null without the menus' projection (the lattice's words).
  std::unique_ptr<render::menu::MenuCourseCardArt> courseCards;
  // Playtest 4: the turntable paths' frame counts (the status report runs to the count its loads set); null when the paths did not read (the screen then keeps the intro's 0x4B0, and the log says so).
  std::unique_ptr<TurntableFrames> turntableFrames;
  // The main menu's silhouette: the figure pack and the set-up's numbers (null when they did not read: the silhouette is not drawn, the kit's frame counts stay 0, and the log says so).
  std::unique_ptr<MenuFigure> figure;

 private:
  explicit MenuData(assets::ExecutableImage executable) : image(std::move(executable)) {}
};

}  // namespace kamata::host

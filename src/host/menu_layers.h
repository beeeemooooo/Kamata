#pragma once
// The menus' frame to the 2D layer, in the host (K8 H0, docs/status/k8/r.md: "the host will own the real conversions"): the art in the builder's terms from `assets::MenuArt` (where each sprite and glyph is, and which
// picture it takes), the text of the frame's calls, and `render::menu::buildMenuLayer`. The layer is built for the output's width at the time of the draw (`render::menu::menuLayerWidth`): the frame is data of a tick,
// the aspect is the picture's.
//
// A sprite that several picture files write (117 of the 223) takes the picture of the file the screen loaded last (`HostMenuServices::loadedEntries`: the later `ResourceLoad` into a heap replaces the earlier), else
// the first; a font takes the picture that writes most of its glyph cells. Only the sprites and fonts are made again when the loaded list changes; every other piece of `art()` is kept. A piece whose data was
// not given (the lattice, the course card, the silhouette) is counted in `MenuLayerStats` and not drawn.
#include <array>
#include <atomic>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/hud/hud_message.h"
#include "assets/menu/menu_art.h"
#include "assets/menu/menu_race_tables.h"
#include "assets/menu/ending_cards.h"
#include "assets/menu/menu_intro.h"
#include "assets/menu/menu_intro_tables.h"
#include "assets/menu/menu_letters.h"
#include "assets/menu/menu_models.h"
#include "assets/release.h"
#include "host/menu_figure.h"
#include "host/menu_tables.h"
#include "render/menu/menu_layer.h"
#include "view/menu_calls.h"

namespace kamata::host {

// The anchor memory's screen keys of the race-side screens, which share one conversion (none of them is up while another is): not dispatcher screens, so outside the (group, screen) keys.
inline constexpr std::uint32_t kLayerKeyPause = 0x00FF0025, kLayerKeyResults = 0x00FF0026, kLayerKeyReplayOverlay = 0x00FF0027;
inline constexpr std::uint32_t kLayerKeyEnding = 0x00FF0028;   // K8: the ending's handlers (not dispatcher screens either), on the menus' own conversion
inline constexpr std::uint32_t kLayerKeyMusicRoom = 0x00FF0029;   // the music player's overlay over its preview race, on the race-side conversion

// The files of `loaded` whose pictures are in the chip's memory: all of them when the deferred ones (first entry, count) are `sent`, else without those (the page-scoped rule `MenuLayers` applies).
std::vector<std::uint32_t> residentFiles(const std::vector<std::uint32_t>& loaded, const std::array<std::uint32_t, 2>& deferred, bool sent);
// Whether the screen (group << 16 | screen) is one of the pages that send the deferred files.
bool sendsDeferred(const std::array<std::uint32_t, 4>& screens, std::uint32_t screen);

class MenuLayers {
 public:
  // `art` and `tables` outlive this.
  MenuLayers(const assets::MenuArt& art, const MenuTables& tables) : art_(art), tables_(tables) { remake({}); }

  // The dot lattice (K8 H1): `oval` is the picture its cells are textured with, already appended to the art's sheets as sheet `sheet` (the recorder takes the sheets), `textureStep` the code's constant, and `words`
  // the camera words the game holds when it draws. Without it the lattice is counted and not drawn.
  void useLattice(std::uint32_t ovalWidth, std::uint32_t ovalHeight, std::int32_t sheet, float textureStep, const render::menu::LatticeWords& words);
  // The mode band (K8 H2): `sprite` is the sprite the screens draw the band with (`MenuRelease::modePictureSprite`) and `sheet` the one sheet of the art that holds whatever picture the frame names (the host writes it
  // before the draw: `MenuModeBand`). Without it the band is empty.
  void useModePictures(std::uint32_t sprite, std::int32_t sheet);
  // The opening's pictures (K8 R5, `assets::IntroPictures`): the art's sheets from `firstSheet` on hold the 13 pictures in order. `tables` (null: they did not read) are the four bodies' records; without them the
  // bodies are left out. Without the pictures the opening's layers are left out.
  void useIntro(const assets::IntroPictures& pictures, const assets::IntroTables* tables, std::int32_t firstSheet);
  // K8: the ending's three picture slots: the art's sheets `firstSheet` to `firstSheet + 2`, each `width` by `height`, hold the picture of the game's slot (`EndingPictureFill` writes them when a slot's picture changes).
  void useEnding(std::int32_t firstSheet, std::uint32_t width, std::uint32_t height);
  // K8: the title cards, the ticker and the lit grid (`assets::EndingCardTables`): the art's sheets from `firstSheet` on hold the texture 0x38's cells in the order of `cells`, then the grid's. `recordBase` is the
  // address of the record table (a letters call names its record by it).
  void useEndingCards(const assets::EndingCardTables& tables, std::uint32_t recordBase, const std::vector<assets::PackedCellSheet>& cells, std::int32_t firstSheet);
  // K8: the staff roll's fonts, each (descriptor, the art's sheet holding its grid cut from the ending's texture 0x39: `assets::endingFontSheet`); the cell metrics are the descriptor's own.
  void useRollFonts(const std::vector<std::pair<std::int32_t, std::int32_t>>& descriptorSheets);
  // The 3D letters' meshes (`assets::MenuLetters`) in the builder's terms; the colour table is the art's.
  void useLetters(const assets::MenuLetters& letters);
  // The round models' meshes (`assets::MenuModels`, entry 764): the class and round screen's ring and dots.
  void useModels(const assets::MenuModels& models);
  // The race-side screens' helpers (K8 R6): the race table's and the race sheet's pictures by the common file's packet (the art's sources that are section `packet + 2` of `commonEntry`), the helpers' number
  // tables, and the race's 3D letters (`letters`, the HUD's mesh font of the common file; null: the letters are not drawn). Only the race's pause conversion is given it. The music player's box rows take their
  // pictures by the file of `playerFiles` that writes them (the art's sources that are those entries), for the packet writer `0x258350`'s batches.
  void useRace(const assets::MenuRaceTables& tables, std::uint32_t commonEntry, const assets::MenuRaceRelease::PlayerFiles& playerFiles, const assets::HudMeshFont* letters);
  // The menus' own conversion (K8 U6): the title plates the box `0x252CC0` shows over the menus (the course card's "<sponsor> GrandPrix"), without the race-side drawing (`useRace` switches that on).
  void usePlates();
  // K8 U6: the menus' own pages send the slots of `0x1E30798` (the course pictures, the times of day, the course lists' pictures and washes), which the menus' loader fills with the sections of the backdrops' entry
  // `backdropEntry`: each sprite's picture in each slot, so that a page's sprite shows the section its send uploaded.
  void useMenuSlots(std::uint32_t backdropEntry);
  // The art the builder reads. `layerArt_` is the one copy: `setLoaded` rebuilds only its sprites and fonts (the tests check that every other piece survives).
  const render::menu::MenuLayerArt& art() const { return layerArt_; }
  // K8 U6: the course card's 3D scenes, converted by `courseCardArtOf`; lent (must outlive this), null to draw none.
  void useCourseCards(const render::menu::MenuCourseCardArt* art) {
    layerArt_.courseCard = art;
    courseCardMemo_ = {};   // a new art may sit at the old one's address
  }

  // The main menu's silhouette (`view::MenuSceneKind::Silhouette`): the figure that poses a frame's request; lent (must outlive this), null to draw none. Its shape is kept between the builds of one tick.
  void useFigure(MenuFigure* figure) { figure_ = figure; }

  // The picture files the screen has loaded (`version` changes when the list does).
  void setLoaded(const std::vector<std::uint32_t>& entries, std::uint64_t version);

  // What the release table says of the menus' pictures: the backdrops' slots (`useMenuSlots`) and the deferred sends (K8 menus V5). A load only reads a file (`0x274120`); the deferred files (first entry, count)
  // are files whose pictures a page sends later, so they count as resident only while one of the listed pages (group << 16 | screen) runs (observed: W2-W4 stock frames show 800-807 at pages 6, 7, 9 and 0xA and
  // not at 5 or 8). Of a sprite's pictures the one of the newest resident file wins. Without this call every loaded file counts as sent.
  void useMenuRelease(const assets::MenuRelease& menu);

  // One tick of the screen `screen` (the machine's group and screen) has made `frame`: the pieces' shifts of the tick before are what the next builds start from, so that a piece whose anchor the rule changes in the
  // middle of a screen moves to it over several ticks and does not jump (K8 R4, D1448; `render::menu::MenuAnchorMemory`). Called once a tick by the screen that owns the frame, whether or not the tick is drawn.
  void observe(const view::MenuCallFrame& frame, std::uint32_t screen);

  // The layer of `frame` (the last observed one) for a layer `width` wide.
  render::menu::MenuLayerResult build(const view::MenuCallFrame& frame, float width) const;

  // Whether a `build` is running (on the picture's worker, K10 car selection). Only for the debug checks of the main thread's entry points (`observe`, `setLoaded`): they must not run beside a build. (`MenuTables::bindPool` has no check: the tables are below the layers and do not see them.)
  bool building() const { return building_.load(std::memory_order_acquire); }

 private:
  mutable std::atomic<bool> building_{false};
  void remake(const std::vector<std::uint32_t>& loaded);
  void applyResidency();   // the sprites' pictures from `loaded_` through the residency, when that is not what was last made
  void plateArt(render::menu::MenuRaceArt& out) const;   // the box's cell and title plates, shared by `useRace` and `usePlates`

  const assets::MenuArt& art_;
  const MenuTables& tables_;
  render::menu::MenuLayerArt layerArt_;
  render::menu::LatticeWords latticeWords_;
  render::menu::MenuAnchorMemory previous_, current_;   // the pieces' shifts at the tick before the last observed one, and at the last observed one
  MenuFigure* figure_ = nullptr;   // the silhouette's poser (lent; its last shape is reused by the next build of the same tick, so the builds are on one thread, as the card's memo's)
  mutable render::menu::CourseCardViewMemo courseCardMemo_;   // the course card's view, made once a tick for the anchors' build and the picture's (K8 U6; the builds are on one thread)
  bool lattice_ = false;
  std::uint64_t version_ = 0;
  bool made_ = false;
  std::vector<std::uint32_t> loaded_;   // the screen's loaded files as last given
  bool hasResidency_ = false;           // `useMenuRelease` gave the deferred files
  std::array<std::uint32_t, 2> deferred_{};
  std::array<std::uint32_t, 4> sendScreens_{};
  bool deferredSent_ = false;           // the screen last observed is one of `sendScreens_`: the deferred files are in the chip's memory
  std::vector<std::uint32_t> shown_;    // the files the sprites' pictures were last made from
  assets::MenuRelease::SendTable sendTable_{};   // the packet writer `0x258350(n)`'s files
  std::array<std::uint32_t, 2> sendLoads_{};     // the loads that copy their files over the table's slots (`sendTableOf`)
  std::vector<std::uint32_t> sent_;     // the files the pages sent again since the last load, in the order sent: their pictures are the chip's last
};

// The send table while `loaded` (in load order) is in memory: its slots name the files of the latest of `sendLoads` loaded (`MenuRelease::sendLoads`: the options' 799, the VS menu's 887), else `table`'s own.
assets::MenuRelease::SendTable sendTableOf(const std::vector<std::uint32_t>& loaded, assets::MenuRelease::SendTable table, const std::array<std::uint32_t, 2>& sendLoads);
// The files a frame's packet writer `0x258350(n)` sends again, in call order (a slot outside the table is not one; none without a table).
std::vector<std::uint32_t> filesSentBy(const view::MenuCallFrame& frame, const assets::MenuRelease::SendTable& table);
// `files` with each of `sent` moved to the end in turn (the order is the order the pictures reached the chip); a file not among them is skipped.
std::vector<std::uint32_t> sentLast(std::vector<std::uint32_t> files, const std::vector<std::uint32_t>& sent);

}  // namespace kamata::host

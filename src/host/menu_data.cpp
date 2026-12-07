#include "host/menu_data.h"

#include <algorithm>
#include <array>
#include <cstdio>

#include "assets/menu/menu_intro_tables.h"
#include "host/ending_art.h"
#include "host/course_card_art.h"
#include "assets/menu/menu_lattice_art.h"
#include "assets/menu/menu_letters.h"
#include "assets/menu/menu_models.h"

namespace kamata::host {

namespace {

// The dot lattice's camera words (docs/status/k8/requests/r-lattice.md). Four are floats of the executable that `0x276738` copies into the camera blocks (read here); the rest are words the game writes elsewhere:
// two immediates of `0x276738` itself (the camera's height 104.0 and the lattice's distance -1800.0) and the 3D system's own defaults that its start-up leaves in the projection block `0x1DE0CB0` (words 1 to 8).
// Those ten are the values the oracle's trace holds from the first menus tick to the last (k8-w1-v6, blocks `1DE0CB0` and `335030`), **a stand-in**: register row D1423 of docs/status/k8/h1.md and the request
// `r-lattice-words.md` ask the render lane's `assets/menu` for a reader of them from the executable's code.
constexpr std::array<float, 8> kProjectionStartUp = {1.0f, 0.46f, 2048.0f, 2048.0f, 1.0f, 16777215.0f, 0.01f, 65536.0f};   // words 1 to 8 of `0x1DE0CB0`
constexpr float kCameraHeight = 104.0f, kLatticeDistance = -1800.0f;
constexpr std::uint32_t kProjectionWord0 = 0x333714, kCameraAngleY = 0x333720, kCameraX = 0x333718, kCameraZ = 0x33371C, kLatticeColourId = 0x7D;

core::Outcome<render::menu::LatticeWords> latticeWordsOf(const assets::ExecutableImage& image, const assets::MenuColours& colours) {
  using Result = core::Outcome<render::menu::LatticeWords>;
  assets::ImageReader reader(image);
  render::menu::LatticeWords words;
  words.projection[0] = reader.f32(kProjectionWord0);
  for (std::size_t i = 0; i < kProjectionStartUp.size(); ++i) words.projection[i + 1] = kProjectionStartUp[i];
  words.camera[1] = reader.f32(kCameraAngleY);
  words.camera[4] = reader.f32(kCameraX);
  words.camera[5] = kCameraHeight;
  words.camera[6] = reader.f32(kCameraZ);
  words.lattice[6] = kLatticeDistance;
  words.colour = colours.at(kLatticeColourId);
  if (const core::Status read = reader.status(); !read.ok()) return Result::failure("the lattice's words: " + read.error);
  return Result::success(words);
}

}  // namespace

core::Outcome<std::unique_ptr<MenuData>> MenuData::make(const std::filesystem::path& disc, unsigned threads, std::stop_token stop) {
  using Result = core::Outcome<std::unique_ptr<MenuData>>;
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) return Result::failure("the menus' disc: " + game.error);
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) return Result::failure("the menus' executable: " + bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure("the menus' executable: " + image.error);
  std::unique_ptr<MenuData> data(new MenuData(std::move(image.value)));
  data->disc = disc;
  data->game = std::move(game.value);
  auto art = assets::buildMenuArt(*data->game, data->image, threads, std::move(stop));
  if (!art.ok()) return Result::failure("the menus' pictures: " + art.error);
  data->art = std::move(art.value);
  auto tables = MenuTables::make(data->image, data->game->release());
  if (!tables.ok()) return Result::failure(tables.error);
  data->tables = std::move(tables.value);
  auto bank = MenuTextBank::read(*data->game);
  if (bank.ok()) {
    data->textBank = std::make_unique<MenuTextBank>(std::move(bank.value));
    data->tables->useTextBank(data->textBank.get());
  } else {
    std::fprintf(stderr, "menus: no information line (%s)\n", bank.error.c_str());   // the line draws nothing; everything else goes on
  }
  // The lattice's oval joins the pictures (the recorder is made from the sheets), and the 3D letters' meshes the builder's art. Neither is fatal: without them the lattice and the letters are not drawn, and the log says so.
  auto lattice = assets::readLatticeArt(*data->game, data->image);
  auto words = latticeWordsOf(data->image, data->art.colours);
  auto letters = assets::readMenuLetters(*data->game, data->image);
  std::int32_t ovalSheet = -1;
  if (lattice.ok() && words.ok()) {
    ovalSheet = static_cast<std::int32_t>(data->art.sheets.size());
    data->art.sheets.push_back(lattice.value.oval);
  } else {
    std::fprintf(stderr, "menus: no dot lattice (%s)\n", lattice.ok() ? words.error.c_str() : lattice.error.c_str());
  }
  // The mode band is one sheet, appended like the oval and written again with the picture the frame names (K8 H2); without it the band is empty.
  const auto bandSheet = static_cast<std::uint32_t>(data->art.sheets.size());
  auto band = MenuModeBand::read(*data->game, bandSheet);
  if (band.ok()) {
    data->art.sheets.push_back(MenuModeBand::blank());
    data->band = std::make_unique<MenuModeBand>(std::move(band.value));
  } else {
    std::fprintf(stderr, "menus: no mode band (%s)\n", band.error.c_str());
  }
  // The opening's 13 pictures join the sheets, in order (K8 R5): decoded here with the rest of the art, off the drawing thread, and uploaded with it once. Not fatal: without them the opening shows its text only.
  auto intro = assets::readIntroPictures(*data->game);
  data->layers = std::make_unique<MenuLayers>(data->art, *data->tables);
  if (intro.ok()) {
    auto bodies = assets::readIntroTables(data->image, data->game->release(), intro.value);
    if (!bodies.ok()) std::fprintf(stderr, "menus: no opening sprites (%s)\n", bodies.error.c_str());   // the pictures, plate and captions still draw
    data->layers->useIntro(intro.value, bodies.ok() ? &bodies.value : nullptr, static_cast<std::int32_t>(data->art.sheets.size()));
    for (assets::PackedPicture& picture : intro.value.pictures) data->art.sheets.push_back(std::move(picture.sheet));   // after the oval's and the band's: `useIntro` named their places first
  } else {
    std::fprintf(stderr, "menus: no opening pictures (%s)\n", intro.error.c_str());
  }
  loadEndingArt(*data);   // K8: the ending's pictures' slots, fonts and cards (entry 900, read once)
  if (data->band) data->layers->useModePictures(data->game->release().menu.modePictureSprite, static_cast<std::int32_t>(bandSheet));
  if (ovalSheet >= 0) data->layers->useLattice(lattice.value.oval.width, lattice.value.oval.height, ovalSheet, lattice.value.textureStep, words.value);
  if (letters.ok()) data->layers->useLetters(letters.value);
  else std::fprintf(stderr, "menus: no 3D letters (%s)\n", letters.error.c_str());
  data->layers->usePlates();
  data->layers->useMenuRelease(data->game->release().menu);   // the backdrops' slots and which loaded files wait for their page's send
  // The course card's 3D scenes (K8 U6): their camera paths' lengths go to the kit (the card's camera ring), their art to the layers. Not fatal.
  CourseCardArt cards = readCourseCardArt(*data->game, data->image, words.ok() ? &words.value.projection : nullptr, words.ok() && words.value.mirrored);
  data->tables->useCourseCards(cards.points, std::move(cards.rows));
  data->courseCards = std::move(cards.art);
  data->layers->useCourseCards(data->courseCards.get());
  // Playtest 4: the turntable paths' frame counts (the status report's driver runs to the count its loads set). Not fatal: without them the screen keeps the intro's 0x4B0 and the log says so.
  auto turntable = readTurntableFrames(*data->game);
  if (turntable.ok()) data->turntableFrames = std::make_unique<TurntableFrames>(std::move(turntable.value));
  else std::fprintf(stderr, "menus: no turntable frame counts (%s)\n", turntable.error.c_str());
  // The main menu's silhouette: its motions' lengths go to the kit (the screen's clock), the figure to the layers. Not fatal.
  auto figure = MenuFigure::read(*data->game, data->image);
  if (figure.ok()) {
    data->figure = std::move(figure.value);
    data->tables->useSilhouetteFrames(data->figure->frames());
    data->layers->useFigure(data->figure.get());
  } else {
    std::fprintf(stderr, "menus: no silhouette (%s)\n", figure.error.c_str());
  }
  auto models = assets::readMenuModels(*data->game, data->image);
  if (models.ok()) data->layers->useModels(models.value);
  else std::fprintf(stderr, "menus: no round models (%s)\n", models.error.c_str());
  // The race's pause converts its own frames through a second conversion (K8 H3): the menus' keeps anchor memory per tick, which the pause's ticks must not move. No lattice, band or models: the pause draws none.
  data->pauseLayers = std::make_unique<MenuLayers>(data->art, *data->tables);
  if (letters.ok()) data->pauseLayers->useLetters(letters.value);
  // The pause's helpers (K8 R6): the race table's pictures (already in the art), the helpers' tables, and the race's 3D letters (the common file's mesh font: in a race `0x1E30B08` is its section 0). Not fatal:
  // without them the helpers are counted as not drawn.
  auto raceTables = assets::readMenuRaceTables(data->image, data->game->release().menu.race);
  if (raceTables.ok()) {
    const assets::HudRelease& hud = data->game->release().hud;
    auto common = data->game->archive().readUnpacked(hud.commonEntry);
    auto meshFont = common.ok() ? assets::readHudMeshFont(common.value, data->image, hud) : core::Outcome<assets::HudMeshFont>::failure(common.error);
    if (!meshFont.ok()) std::fprintf(stderr, "menus: no 3D letters in the race's pause (%s)\n", meshFont.error.c_str());
    data->pauseLayers->useRace(raceTables.value, hud.commonEntry, data->game->release().menu.race.playerFiles, meshFont.ok() ? &meshFont.value : nullptr);
  } else {
    std::fprintf(stderr, "menus: the race's pause helpers have no tables (%s)\n", raceTables.error.c_str());
  }
  return Result::success(std::move(data));
}

}  // namespace kamata::host

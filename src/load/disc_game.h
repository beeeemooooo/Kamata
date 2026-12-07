#pragma once
// The user's game as the program holds it while it runs: the files (a CHD or a folder, with mods over it), the release it is, and its executable parsed once. The one
// place that composes "open the disc, read the executable, build an entry reader" (D61): the host and the tests ask it for what a race takes from the disc.
// Not safe to share between threads (the files keep a cache): a parallel reader opens its own.
#include <filesystem>
#include <memory>
#include <span>

#include "assets/executable_image.h"
#include "assets/game_files.h"
#include "assets/render_assets_build.h"
#include "assets/demo_words.h"
#include "assets/hud/hud_art.h"
#include "assets/loading_art.h"
#include "assets/logo_file.h"
#include "assets/logo_words.h"
#include "assets/title_art.h"
#include "assets/title_words.h"
#include "assets/render_assets.h"
#include "core/outcome.h"
#include "load/race_data_load.h"
#include "load/race_selection.h"
#include "load/sound_load.h"
#include "sim/demo_selector.h"
#include "sim/view_run.h"

namespace kamata::load {

// What the Namco logo takes from the disc and the executable: the file (the dots, the model, the pictures) and the words of the data section the screen and the renderer's model read.
struct LogoData {
  assets::LogoFile file;
  assets::LogoWords words;
  assets::LogoSceneWords sceneWords;
};

// What the title screen takes from the executable: the words of its sprite table and delays, and its pictures.
struct TitleData {
  assets::TitleWords words;
  assets::PictureRun art;
};

class DiscGame {
 public:
  // Opens the disc and reads and parses the boot executable. Fails, saying which step and why.
  static core::Outcome<std::unique_ptr<DiscGame>> open(const std::filesystem::path& disc, std::span<const std::filesystem::path> mods = {});

  assets::GameFiles& files() { return *files_; }
  const assets::ReleaseInfo& release() const { return files_->release(); }
  const assets::ExecutableImage& image() const { return image_; }

  // `SimData` and the cars' entries for the race `selection` names (`loadRaceData`, then the pad driver's tables; the sound's tables are not made, D57).
  core::Outcome<LoadedRace> raceData(const RaceSelection& selection);

  // The sound tables of a race (`loadSoundData`, K4 Q2): the sound groups of the banks the mode loads, the table of sounds, the ranges, the pan weights. `raceData` makes none (the
  // run it describes has no sound, D68) until the host's loader of the race adopts this call (K4 H); the frame word is the counter's value when the original's load starts.
  core::Outcome<sim::SoundData> soundData(const SoundLoadRequest& request);

  // What a viewed run (`sim::stepViewedRaceTick`) reads beside `SimData` for that race: the camera's constants, the draw data, the flyover's shots and the scenery objects' events. It lifts the course's model file for its
  // visibility lists; a host that holds `renderAssets` for the same race calls `loadDrawData` with `course.geometry.visibility` instead of lifting it twice.
  core::Outcome<sim::ViewData> viewData(const RaceSelection& selection);

  // The measures of car model number `model` (its body file's section +4, `loadCarModel`): what the car build and the cars' cull read of a model.
  core::Outcome<sim::CarModel> carModel(std::int32_t model);

  // What the renderer is given for that race: the course the selection names and the cars of `entries` (the first `selection.carCount`), painted. A car whose
  // colour is negative takes the colours of the player of its place; a computer car with none is refused (the game reads whatever memory follows the menu).
  core::Outcome<assets::RenderAssets> renderAssets(const RaceSelection& selection, const GridEntries& entries, unsigned threads);

  // The render assets of a race by its parts: the course (by its index in the release's course list and its group), `cars` and the scenery types `buildRenderAssets` takes, checked against the race: the course's reflection
  // file must hold the pictures the group's modes draw (D2004: mode 3 on a file without its picture is a race the game cannot reach). Every way to a race's render assets goes through this (`renderAssets` and the
  // tools' frame commands), so that no caller can leave the refusal out. Fails, naming the part.
  core::Outcome<assets::RenderAssets> raceRenderAssets(std::size_t courseIndex, std::uint32_t group, std::span<const assets::RaceCarRequest> cars, unsigned threads, std::span<const assets::SceneryTypeRequest> scenery);

  // The race HUD's pictures and sprite table for the HUD kind `kind` (the tachometer and panel set; the owner's race is 0) and the course map of the race `selection` names, read from the executable's and the panel files' own data.
  core::Outcome<assets::HudArt> hudArt(const RaceSelection& selection, std::int32_t kind);

  // The Namco logo's entry and the words its screen and its model read (docs/formats/LOGO.md, docs/behaviour/logo-screen.md 2). Fails, saying which.
  core::Outcome<LogoData> logoData();

  // The words the title screen reads and its pictures, both from the executable (docs/behaviour/title-screen.md 3 and 3a). Fails, saying which.
  core::Outcome<TitleData> titleData();

  // The "Now Loading" screen's picture, glyph pieces and floats, from the executable (docs/behaviour/loading-screen.md 3). Fails, saying which.
  core::Outcome<assets::LoadingArt> loadingData();

  // The demo selector's table of sound ramp words (docs/behaviour/demo-selector.md 2).
  core::Outcome<std::array<std::int32_t, assets::kDemoRampWords>> demoRamps() { return assets::readDemoRamps(image_, release()); }

  // The car count of the demo of each course group: the class count (first word) of the class table the demo's line-up reads (0x21A3A8 case 8 makes it the race's car count; the table depends on the group only,
  // `classTableEntry`). Groups 0 to 6 only (the selector's list); group 7 is never picked and holds 0. Fails for a group whose table is missing or whose count is not 10 or 12 (the only counts whose wait was measured, `host::planDemo`).
  core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>> demoCars();
  // The car count of the music player's preview of each course group (the demo with class word 1: the class table `0x2F282C`'s entry plus the group plus 0x23, docs/behaviour/menus/music_player_room.md 1).
  // Groups 0 to 6; a group whose table holds no count is 0 (no preview). Fails when a table cannot be read.
  core::Outcome<std::array<std::int32_t, sim::kDemoRampGroups>> previewCars();

 private:
  DiscGame(std::unique_ptr<assets::GameFiles> files, assets::ExecutableImage image) : files_(std::move(files)), image_(std::move(image)) {}

  std::unique_ptr<assets::GameFiles> files_;
  assets::ExecutableImage image_;
};

}  // namespace kamata::load

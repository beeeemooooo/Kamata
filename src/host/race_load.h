#pragma once
// Everything a race takes from the user's disc, loaded once (K3 plan 3.9): the simulation's data, the view's data and the renderer's assets, for the race a start block
// names. The composition of D61's `load::DiscGame` calls in the order the load is timed (K2 gate item 5), with the time of each step. No oracle file and no replay is read here.
#include <array>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>

#include "assets/hud/hud_art.h"
#include "assets/render_assets.h"
#include "core/clock.h"
#include "core/outcome.h"
#include "core/race_mode.h"
#include "host/flow_data.h"
#include "host/music_levels.h"
#include "host/race_start.h"
#include "host/sound_assets.h"
#include "host/sound_wants.h"
#include "host/view_adapter.h"
#include "load/disc_game.h"
#include "load/grid_order.h"
#include "load/race_selection.h"
#include "sim/sim_data.h"
#include "sim/view_run.h"

namespace kamata::host {

// How long each step of the load took, in nanoseconds, by the clock it was given.
struct LoadTimes {
  core::Nanoseconds open = 0;           // the disc opened and the executable parsed
  core::Nanoseconds raceData = 0;       // `SimData` (the pad driver's tables included)
  core::Nanoseconds viewData = 0;       // the camera's constants and the draw data
  core::Nanoseconds renderAssets = 0;   // the course and the cars, painted, on `threads` threads
  core::Nanoseconds hudArt = 0;         // the HUD kind's pictures and sprite table
  core::Nanoseconds soundTables = 0;    // the sound tables the mode makes (`DiscGame::soundData`)
  core::Nanoseconds sound = 0;          // the banks, streams and clips the race wants, read and decoded
  core::Nanoseconds screens = 0;        // the data of the screens before the race: the Namco logo's file and words, the title's words and pictures (the flow's run only)
  core::Nanoseconds total = 0;
};

// What the screens' music plays from and at what level (`FlowMusic` is made of it): the cinematic's music (read from the disc as it plays), and the levels the options give it.
struct FlowMusicParts {
  SoundAssets assets;
  MusicLevels levels;
};

struct RaceLoad {
  std::unique_ptr<sim::SimData> data;
  sim::ViewData view;
  load::GridEntries entries;            // the cars' entries: car i is drawn as `entries[i].model`
  assets::RenderAssets assets;
  assets::HudArt hudArt;                // the HUD of `hudKind`
  SoundAssets sound;                    // what the mixer plays from: the banks and clips the race's sound tables name, and the reader the music streams from (empty when the load was not asked for sound assets: docs/behaviour/audio-host.md 3)
  std::optional<FlowData> flow;         // the data of the screens before the race, when the load was asked for it (the flow's run)
  std::optional<FlowMusicParts> flowMusic;   // the screens' music, when the load was asked for the flow and for sound assets
  LoadTimes times;
};

// The frames the original's sound load runs before the race's first call to the cars' sound: the loader reseeds the generator from the frame word then (docs/behaviour/fields-sound.md 18, D621).
// A race's load starts 120 frames before that call, the demo's 69 [observed, the oracle's snapshots].
inline constexpr std::uint32_t kRaceLoadLeadFrames = 120, kDemoLoadLeadFrames = 69;

// The frame word the original's sound load reseeds the generator from (`srand(frame word + 1)`, D621) for the race `start` names in `mode`: the start block's frame word of its first record is the
// tick before the first call to the cars' sound, so it is one less than that call's, and the load ran `lead` frames before the call (the demo's mode has its own lead). Unsigned, wrapping.
std::uint32_t soundLoadFrameWord(const RaceStart& start, core::RaceMode mode);

// The state of the C library's generator a race starts from (docs/behaviour/audio-host.md 9.2). A race the host designed and that is heard starts where the sound loader's draws leave it
// (`SoundData::libraryAfterLoad`, which the cars' sound start continues in the race's first tick), when it has sound tables. Any other keeps what its start block holds: a replay's is the generator's state
// at its first tick, already past those draws, and the demo's is replaced by the flow's stream at its first tick.
std::uint32_t libraryRandomAtStart(const RaceStart& start, bool fromReplay, bool heard, const sim::SoundData& sound);

// The part of a load done so far, from 0 to 1, said after each of its steps on the loading thread (the launch window's bar, host/live/launch_splash.h); empty: nobody listens.
using LoadProgress = std::function<void(float)>;

// `progress` said on the part [from, to] of a larger whole (empty when `progress` is).
inline LoadProgress progressPart(const LoadProgress& progress, float from, float to) {
  if (!progress) return {};
  return [progress, from, to](float done) { progress(from + (to - from) * done); };
}

// Which optional parts of the load a run asks for.
struct RaceLoadParts {
  bool flow = false;          // the data of the screens before the race (the flow's run)
  bool soundAssets = true;    // the mixer's assets (`RaceLoad::sound`: the banks, streams and clips the sound tables name): a race that is heard; the tables themselves are made for every car-sound race (D677)
  bool carSound = true;       // the cars' sound tables (the original's sound load 0x2998D0). The music player's preview skips that load: its `SoundData` stays disabled, so no car is heard and its sound draws
                              // no `rand` (the player's draws are the only ones of its ticks, music-player.md 4)
  LoadProgress progress;      // told the part of the load done after each step
};

// Opens `disc` (a CHD or a folder of its files) and loads the race `start` names, with the sound tables its mode makes (`DiscGame::soundData`, always: the simulation then makes sound, D677), and the art of
// the HUD kind `hudKind`; `parts` says what else. Fails, saying which step and why.
core::Outcome<RaceLoad> loadRace(const std::filesystem::path& disc, const RaceStart& start, std::int32_t hudKind, unsigned threads, const core::Clock& clock, RaceLoadParts parts = {});

// What the flow's screens take from the disc when no race is loaded with them (docs/status/k8/memory.md P2; the game loads no race at boot either: flow.md 2.4, the boot's ticks 4 to 31): the screens' data, the
// cinematic's music, and the HUD art of the default race, whose sheets the player's recorder is made with.
struct FlowScreensLoad {
  FlowData flow;
  std::optional<FlowMusicParts> music;
  assets::HudArt hudArt;
  core::Nanoseconds time = 0;
};

// Opens `disc` and loads the flow's screens' data and the art of the HUD kind `hudKind` of the race `start` names, and (with `music`) the cinematic's music at the levels that race's sound tables give it: the
// parts of `loadRace(..., {.flow = true})` that are not the race. Fails, saying which step and why.
core::Outcome<FlowScreensLoad> loadFlowScreens(const std::filesystem::path& disc, const RaceStart& start, std::int32_t hudKind, const core::Clock& clock, bool music);

// Which car model each pool car is drawn as: its entry's model (the paint is in the renderer's textures, docs/behaviour/view.md 8, so the facts carry no tint). Fails for a model the facts
// cannot hold.
core::Outcome<std::array<CarAppearance, sim::kMaxRaceCars>> carAppearance(const load::GridEntries& entries);

// D82: a car's model has two sources, the mesh the picture draws (`CarAppearance::model`, from the grid entry) and the model block the simulation's data was loaded from (`SimData::carModels[i]`, which gives the
// draw frame's centre shift and wheel anchors; `SimData::carModelNumbers[i]` is the disc model number it was loaded from). A disagreement would put the body and the wheels off the mesh and nothing else would see it.
// Fails, naming the first of the race's `carCount` cars whose two models differ, and for a `carCount` outside the pool (0 to `sim::kMaxRaceCars`). `RaceSession::start` runs it.
core::Status checkCarModelsAgree(const std::array<CarAppearance, sim::kMaxRaceCars>& appearance, const sim::SimData& data, std::int32_t carCount);

}  // namespace kamata::host

#include "host/prepared_race.h"

#include "assets/hud/hud_files.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "host/apply_settings.h"
#include "host/default_race.h"
#include "sim/pad_setup.h"
#include "host/demo_race.h"
#include "host/race_modes.h"
#include "host/sound_steps.h"

namespace kamata::host {

namespace {

// The race is the first of the run (the renderer sees a new scene by this count). The HUD kind is the owner's race's (0, the one-player kinds decoded), or the two-player race's, which the game forces (`0x251710`).
constexpr std::uint32_t kFirstSceneCut = 1;
constexpr std::int32_t kHudKind = 0;
std::int32_t hudKindOf(const RaceStart& start) { return start.config.mode == core::RaceMode::TwoPlayers ? assets::kTwoPlayerHudKind : kHudKind; }

}  // namespace

std::string discPath(const RaceOptions& options) {
  if (!options.disc.empty()) return options.disc;
  for (const char* name : {"KAMATA_DISC_FOLDER", "KAMATA_DISC_CHD"}) {   // the extracted folder first: the same bytes, read without decompressing (D1952)
    const char* value = std::getenv(name);
    if (value != nullptr && *value != 0) return value;
  }
  return {};
}

core::Status resolveEnvironment(RaceOptions& options) {
  const auto policy = characterSkinPolicyOf(std::getenv("KAMATA_CHARACTER_SKIN"));
  if (!policy.ok()) return core::failed(policy.error);
  options.characterSkin = policy.value;
  const char* value = std::getenv("KAMATA_DEBUG_CAMERA_CYCLE");
  options.debugCameraCycle = false;
  if (value == nullptr || value[0] == 0 || (value[0] == '0' && value[1] == 0)) return core::done();
  if (value[0] == '1' && value[1] == 0) {
    options.debugCameraCycle = true;
    return core::done();
  }
  return core::failed(std::string("KAMATA_DEBUG_CAMERA_CYCLE=") + value + " is neither 1 nor 0");
}

core::Status checkDebugOptions(const RaceOptions& options) {
  if (options.debugCameraCycle && !options.record.empty()) {
    return core::failed("KAMATA_DEBUG_CAMERA_CYCLE=1 and --record: a race recorded with the camera cycle would not reproduce without it (the camera's mode reaches the state hash through the cars' particle permission); unset the variable or leave out --record");
  }
  return core::done();
}

namespace {

// The designed race the options name (`--mode`, `--reverse`, `--time-of-day`, `--laps`; parsing checked them against the mode): none when they name nothing, so that the default race is what it always was.
std::optional<RaceStart> designedStartOf(const RaceOptions& options) {
  if (!options.mode && !options.reverse && !options.timeOfDay && !options.laps) return std::nullopt;
  const RaceModeEntry& entry = raceModes()[options.mode.value_or(0)];
  return raceStartOfMode(entry, options.reverse, options.timeOfDay.value_or(0), options.laps.value_or(defaultRaceStart().config.lapThreshold));
}

// Whose race is prepared. Both are heard (the demo since K8 A2: its sound assets are loaded and its `RaceSound` made, as the player's are); only the player's race starts its generator where the sound's load left it
// (`libraryRandomAtStart`): the demo's is the flow's, carried in at its first tick (`DemoFlowScreen`).
enum class RaceKind : std::uint8_t { Player, Demo };

// A source made ready: the load of the race its start names, the scene and frame builder over it, and the session set up. `withFlow` loads the screens' data with it.
// `progress` is told the part done: the load to 0.96, the scene and the session the rest (the scene is 0.16 s of 4.3 on the owner's PC).
core::Outcome<PreparedRace> prepareFrom(RaceSource source, const RaceOptions& options, const std::string& disc, const core::Clock& clock, std::optional<FlowData>* screens, std::optional<FlowMusicParts>* music, RaceKind kind,
                                        const LoadProgress& progress = {}) {
  using Result = core::Outcome<PreparedRace>;
  constexpr float kAfterLoad = 0.96f;
  PreparedRace race;
  const bool player = kind == RaceKind::Player;
  race.source = player ? source.withCameraCycle(options.debugCameraCycle) : std::move(source);   // (the attract's demo race has no player's button; a replay file's race takes no cycle)
  auto loaded = loadRace(disc, race.source.start(), hudKindOf(race.source.start()), options.threads, clock, {.flow = screens != nullptr, .soundAssets = true, .progress = progressPart(progress, 0.0f, kAfterLoad)});
  if (!loaded.ok()) return Result::failure(loaded.error);
  race.load = loaded.value.times;
  // The options' volume steps the race starts with are the start block's (the menus' at a choice, a replay file's, else the defaults): the words the race's sound reads in place.
  if (const core::Status applied = applySoundSteps(loaded.value.data->sound.rampLevels, race.source.start().soundSteps); !applied.ok()) return Result::failure(applied.error);
  if (screens != nullptr) {
    if (!loaded.value.flow) return Result::failure("the flow's load has no data of the screens");
    *screens = std::move(loaded.value.flow);
    if (music != nullptr) *music = std::move(loaded.value.flowMusic);
  }

  render::Settings settings;
  settings.renderWidth = options.width;
  settings.renderHeight = options.height;
  settings.temporal = options.temporal;
  carryGraphicsChoices(options, settings);
  const core::Nanoseconds sceneBegin = clock.now();
  auto frames = FrameBuilder::make(loaded.value.assets, std::move(loaded.value.hudArt), settings, render::MipRule::Lifted);
  if (!frames.ok()) return Result::failure(frames.error);
  race.frames = std::move(frames.value);
  race.sceneTime = clock.now() - sceneBegin;

  const auto appearance = carAppearance(loaded.value.entries);
  if (!appearance.ok()) return Result::failure(appearance.error);
  const RaceStart& start = race.source.start();
  sim::RaceConfig config = start.config;
  config.libraryRandom = libraryRandomAtStart(start, race.source.fromReplay(), player, loaded.value.data->sound);
  const SessionSetup setup{config, start.seed, race.source.setups(), appearance.value, kFirstSceneCut, hudKindOf(start), options.view, race.source.cameraCycle()};
  auto session = RaceSession::start(setup, std::move(loaded.value.data), std::move(loaded.value.view));
  if (!session.ok()) return Result::failure(session.error);
  race.session = std::move(session.value);
  race.sound = std::make_unique<RaceSound>(std::move(loaded.value.sound));
  if (progress) progress(1.0f);
  return Result::success(std::move(race));
}

}  // namespace

core::Outcome<PreparedRace> prepareDemoRace(const RaceOptions& options, const std::string& disc, const core::Clock& clock, const DemoPlan& plan, const LoadProgress& progress,
                                            const core::LiveSoundSteps& steps) {
  if (disc.empty()) return core::Outcome<PreparedRace>::failure("no disc: give --disc <CHD or folder> or set KAMATA_DISC_CHD or KAMATA_DISC_FOLDER");
  RaceStart start = demoRaceStart(plan);
  start.soundSteps = steps;   // the game's volume bytes are global: the demo plays at the player's
  return prepareFrom(RaceSource::designed(start, demoPadSetups()), options, disc, clock, nullptr, nullptr, RaceKind::Demo, progress);
}

sim::PadSetups playerPadSetups(Vibration vibration, const core::LivePadSetups* live) {
  if (live == nullptr) return defaultPadSetups(vibration);
  // The menus' controller pages edited the game's own set-up: the pads play with it. The vibration is the run's switch, not the set-up's (ours: the menus' set-up starts with the switch off and the keyboard's pad
  // cannot reach the vibration page, D2011).
  sim::PadSetups setups = *sim::padSetupsFromRecords(*live);
  for (sim::PadSetup& setup : setups) setup.vibrationOff = vibration == Vibration::On ? 0 : 1;
  return setups;
}

core::Outcome<PreparedRace> prepareRaceOf(const RaceStart& start, Vibration vibration, const RaceOptions& options, const std::string& disc, const core::Clock& clock, const core::LivePadSetups* live) {
  if (disc.empty()) return core::Outcome<PreparedRace>::failure("no disc: give --disc <CHD or folder> or set KAMATA_DISC_CHD or KAMATA_DISC_FOLDER");
  return prepareFrom(RaceSource::designed(start, playerPadSetups(vibration, live)), options, disc, clock, nullptr, nullptr, RaceKind::Player);
}

core::Outcome<PreparedRace> prepareDesignedRace(const RaceStart& start, const RaceOptions& options, const std::string& disc, const core::Clock& clock) {
  using Result = core::Outcome<PreparedRace>;
  if (disc.empty()) return Result::failure("no disc: give --disc <CHD or folder> or set KAMATA_DISC_CHD or KAMATA_DISC_FOLDER");
  auto source = RaceSource::open("", options.vibration(), start);   // the designed length (`kDefaultRaceTicks`) and idle pads, as `--race` runs
  if (!source.ok()) return Result::failure(source.error);
  return prepareFrom(std::move(source.value), options, disc, clock, nullptr, nullptr, RaceKind::Player);
}

core::Outcome<PreparedRace> prepareRace(const RaceOptions& options, const std::string& disc, const core::Clock& clock, const LoadProgress& progress) {
  using Result = core::Outcome<PreparedRace>;
  if (disc.empty()) return Result::failure("no disc: give --disc <CHD or folder> or set KAMATA_DISC_CHD or KAMATA_DISC_FOLDER");
  auto source = RaceSource::open(options.replay, options.vibration(), designedStartOf(options));
  if (!source.ok()) return Result::failure(source.error);
  return prepareFrom(std::move(source.value), options, disc, clock, nullptr, nullptr, RaceKind::Player, progress);
}

core::Outcome<FlowRun> prepareFlowRun(const RaceOptions& options, const std::string& disc, const core::Clock& clock, const LoadProgress& progress) {
  using Result = core::Outcome<FlowRun>;
  if (disc.empty()) return Result::failure("no disc: give --disc <CHD or folder> or set KAMATA_DISC_CHD or KAMATA_DISC_FOLDER");
  auto source = RaceSource::open(options.replay, options.vibration());   // the default race's start (a flow has no replay): its words, not its load
  if (!source.ok()) return Result::failure(source.error);
  const RaceStart& start = source.value.start();
  auto screens = loadFlowScreens(disc, start, hudKindOf(start), clock, /*music=*/true);
  if (!screens.ok()) return Result::failure(screens.error);
  if (progress) progress(1.0f);
  DemoPlanner planner(screens.value.flow.demoRamps, screens.value.flow.demoCars);   // the first demo is the selector's first pick
  const DemoPlan firstPlan = planner.next();
  FlowRun run{source.value.libraryRandom(), std::move(screens.value.hudArt), screens.value.time, firstPlan, std::optional<DemoPlanner>(planner), std::move(screens.value.flow), nullptr, nullptr};
  if (screens.value.music) {
    run.music = std::make_unique<FlowMusic>(std::move(screens.value.music->assets), screens.value.music->levels);
    run.cinematicMusic = std::make_unique<CinematicMusic>(*run.music);
  }
  return Result::success(std::move(run));
}

std::string describeLoad(const PreparedRace& race, unsigned threads) {
  const auto seconds = [](core::Nanoseconds ns) { return static_cast<double>(ns) / 1e9; };
  const LoadTimes& t = race.load;
  char text[320];
  std::snprintf(text, sizeof text, "load: open %.3f s, race data %.3f s, view data %.3f s, render assets %.3f s (%u threads), HUD art %.3f s, sound tables %.3f s, sound assets %.3f s, scene %.3f s; whole load %.3f s",
                seconds(t.open), seconds(t.raceData), seconds(t.viewData), seconds(t.renderAssets), threads, seconds(t.hudArt), seconds(t.soundTables), seconds(t.sound), seconds(race.sceneTime),
                seconds(t.total + race.sceneTime));
  // What the scene's texture crop did (docs/status/k8/memory.md P1).
  return std::string(text) + "\nscene: " + race.frames->textureCrops().summary();
}

}  // namespace kamata::host

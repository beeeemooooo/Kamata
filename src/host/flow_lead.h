#pragma once
// The screens before the race, made once (register D489, D496, D522, D541, D804): the Namco logo (`LogoFlowScreen`), the title (`TitleFlowScreen`), the "Now Loading" wait (`LoadingFlowScreen`) and the demo race (`DemoFlowScreen`), the mode machine over them and the lead-in the race loop
// asks. The windowed run, `kamatatool logo-draw` and the tests build this one object, so what a shot of the logo shows is what the program runs. Not
// movable (the machine and the lead-in refer to the screens). The library's random state at the first screen is the race's own start word: assumed until the oracle's value at the program's start is
// captured (docs/status/frontend-flow.md, capture C4).
#include <cassert>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <utility>

#include "assets/loading_art.h"
#include "assets/title_words.h"
#include "core/contract.h"
#include "core/status.h"
#include "flow/flow.h"
#include "host/attract_scenes.h"
#include "host/cinematic_flow_screen.h"
#include "host/game_ending.h"
#include "host/game_music_player.h"
#include "host/game_pause.h"
#include "host/game_replay_overlay.h"
#include "host/game_results.h"
#include "host/demo_flow_screen.h"
#include "host/demo_plan.h"
#include "host/control_script.h"
#include "host/flow_track.h"
#include "host/lead_in.h"
#include "host/loading_constants.h"
#include "host/loading_flow_screen.h"
#include "host/logo_flow_screen.h"
#include "host/menu_arrival.h"
#include "host/menu_entry_flow_screen.h"
#include "host/menu_flow_screen.h"
#include "host/menu_parts.h"
#include "host/player_race_flow_screen.h"
#include "host/race_pause.h"
#include "host/replay_flow_screen.h"
#include "host/race_failure.h"
#include "host/title_constants.h"
#include "host/screen_sound.h"
#include "host/title_flow_screen.h"

namespace kamata::host {

// The controls the screens of the player's races read, followed from the lead-in's (which is made after the screens, from the machine over them).
class FlowControls final : public RaceControls {
 public:
  const std::optional<ControlState>& controls() const override { return *source_; }
  void follow(const std::optional<ControlState>& source) { source_ = &source; }

 private:
  static inline const std::optional<ControlState> kNone{};
  const std::optional<ControlState>* source_ = &kNone;
};

// What a flow is made of. `logoData` is the logo's file and words, `titleWords` the words the title reads of the executable: what the screens step with (their pictures are the sink's: `host::live::ScreenPictures`).
// `demoSource` holds the demos of the attract and chooses and loads each (docs/behaviour/flow.md 5.3, D813), or is null for a run that has none (the tool that draws the logo, the tests of the screens before the
// race): the title's turn for the demo then leads to the race. `loadingWords` are the "Now Loading" screen's words, or null for a run that does not show the wait (D804): the title's turn for the demo then leads to
// the demo. `cinematicPlan` is the opening cinematic's plan (D870), or null for a run that does not show it: the logo then leads to the title and the title's attract turn to the demo; `cinematicStream` receives its music
// stream's events (null: none, a silent run, D899). `races`, when given, makes the player's race a screen of the machine (race-flow-host.md 2; D1040): the menus choose it, the wait loads it, and it ends in the game's results
// or back in the menus; it needs the wait (`loadingWords` and `demoSource`), which a choice and a restart load behind, and the menus (`menuArrival`), whose pause and results the race has: `checkFlowParts` refuses a set that has
// the races and not both, and the music word with them.
// Null: the race is the host loop's, as `--race` runs it. `script` is the controls of a run that has none (`--press`). Everything given outlives the flow.
struct FlowParts {
  const load::LogoData& logoData;
  const assets::TitleWords& titleWords;
  std::uint32_t libraryRandom = 0;
  std::optional<std::uint64_t> startAtTick;
  const assets::LoadingWords* loadingWords = nullptr;
  DemoSource* demoSource = nullptr;
  const ui::CinematicPlan* cinematicPlan = nullptr;
  CinematicStreamSink* cinematicStream = nullptr;
  CinematicSource* cinematicSource = nullptr;   // the cinematic's scene, loaded and dropped at run time (`AttractScenes`; the window's); null: not moved
  PlayerRaces* races = nullptr;
  MusicWord* music = nullptr;   // the game's one music word (music_word.h), made at the composition root and shared by the player's races (`races`: a load puts its track in it, a restart starts from it) and the pause; required with `races`
  std::span<const ScriptedPress> script = {};
  const FlowTrack* play = nullptr;       // --play-flow (ours): the recorded controls of a run played by hand, fed to the flow instead of `script`; the run fails where it drifts from the recording (lead_in.h)
  FlowTrackWriter* record = nullptr;     // --record-flow (ours): the controls of every tick and the changes of mode are noted here
  // The game's menus (K8 H0): the title's Start leads to them, through the menus' entry (`MenuEntryFlowScreen`, the game's `0x24D1D8`), and the race's exits back to them; with races they bring the game's results,
  // pause and replay overlay (K8 H3, H4). The entry asks `menuArrival` for them when it needs them (the windowed run builds them on a worker: fast boot C); null: a flow with no
  // menus (the tests of the screens before them, the tools). `holdLateMenus`: a run played by hand holds the entry while they are not there yet, any other waits for them there.
  MenuArrival* menuArrival = nullptr;
  bool holdLateMenus = false;
  // The attract screens' sound (playtest 1.3): the logo and the title render on it, and the menus' entry (null: silent).
  ScreenSound* screenSound = nullptr;
  // Told of a player's race given up for want of memory (K10 H1): the wait then goes back to the menus and the run goes on (null: that ends the run, as every other failed load does).
  ProblemSink* problems = nullptr;
};

// The results screen of the game's menus (`GameResults`, K8 H4) in the flow's Results slot, which is fixed when the flow is made, before the menus are there (fast boot): it forwards to the menus' results once they
// are attached. Results follow only a race the menus chose, so it is never stepped before; if it were, it ends at once and the menus follow.
class LateResults final : public flow::Screen, public ScreenPictureSource {
 public:
  void attach(GameResults* results) { results_ = results; }
  flow::ScreenStatus step(const flow::ScreenInput& input, flow::ScreenContext& context) override { return results_ != nullptr ? results_->step(input, context) : flow::ScreenStatus::Done; }
  flow::ScreenExit exit() const override { return results_ != nullptr ? results_->exit() : flow::ScreenExit::Next; }
  ScreenPicture picture() const override { return results_ != nullptr ? results_->picture() : ScreenPicture(&kNone); }

 private:
  static inline const view::LoadingFrame kNone{};   // nothing drawn
  GameResults* results_ = nullptr;
};

// The race's pause (`RacePause`), fixed when the flow is made, before the menus are there: it forwards to the game's pause (`GamePause`) once the menus' arrival has attached it. A race is entered only from the menus, so
// the pause is attached before any race; using it before is a contract violation.
class LatePause final : public RacePause {
 public:
  void attach(GamePause* pause) { pause_ = pause; }
  void reset() override { pause().reset(); }
  void feedPads(const std::optional<ControlState>& controls, bool paused) override { pause().feedPads(controls, paused); }
  void open() override { pause().open(); }
  Answer step(const Facts& facts) override { return pause().step(facts); }
  const MenuScenePicture* picture() const override { return pause().picture(); }
  std::vector<std::int16_t>* soundLane() override { return pause().soundLane(); }
  void startSound() override { pause().startSound(); }
  void stopSound() override { pause().stopSound(); }
  void beginSoundTick() override { pause().beginSoundTick(); }
  void endSoundTick() override { pause().endSoundTick(); }

 private:
  GamePause& pause() const {
    if (pause_ == nullptr) core::contractViolation("the race has no pause: the menus' arrival attaches the game's pause before any race is entered");
    return *pause_;
  }
  GamePause* pause_ = nullptr;
};

// Whether `parts` can be made into a `FlowLead`: the player's races need the wait, since the menus' choice and the pause's retire load a race behind it. (`flow::checkScreens` holds the rule too, but only asserts in a release build.) The caller says why a set was refused; `FlowLead` asserts it.
inline core::Status checkFlowParts(const FlowParts& parts) {
  if (parts.races != nullptr && (parts.loadingWords == nullptr || parts.demoSource == nullptr))
    return core::failed("flow: the player's races need the \"Now Loading\" wait (its words and the demo source it is built over): a choice and a retire load a race behind it");
  if (parts.races != nullptr && parts.music == nullptr) return core::failed("flow: the player's races need the game's music word: the pause writes it and a restart starts from it");
  if (parts.races != nullptr && parts.menuArrival == nullptr) return core::failed("flow: the player's races need the game's menus: they choose the race and give it its pause and its results");
  return core::done();
}

// The race and what comes after it in a run with the menus, made together when the flow is made and attached together when the menus arrive (`attach`): the player's race with its pause, the game's results in the
// Results slot, and the Replay with its overlay. The game's screens are made at the attach (they need the menus' state and data) and destroyed first.
struct RaceSide {
  RaceSide(PlayerRaces& races, MusicWord& music, const RaceControls& controls, RaceFailure& failure)
      : race(races, controls, failure, pause), replay(races, controls, failure), races_(races), music_(music), failure_(failure) {}

  // Over the menus' screen `menus` and the data `parts`: the results, the pause (over the menus' record, with their tables) and the replay's overlay; the race's end moves the career's odometer (K8 H4: `0x2144C0`'s `0x24D008`).
  void attach(MenuFlowScreen& menus, const MenuParts& parts) {
    gameResults = std::make_unique<GameResults>(GameResults::Parts{.menus = menus, .races = races_, .layers = parts.pauseLayers, .failure = failure_, .hasReplay = true});
    results.attach(gameResults.get());
    gamePause = std::make_unique<GamePause>(GamePause::Parts{.tables = parts.tables, .layers = parts.pauseLayers, .colours = parts.colours, .record = menus.record(), .music = music_, .quiet = false, .sound = parts.sound,
                                                             .onQuit = [m = &menus](const QuitLeave& leave) { m->takeQuitLeave(leave.state, leave.subMode, leave.leaveTo); }});
    pause.attach(gamePause.get());
    replayOverlay = std::make_unique<GameReplayOverlay>(GameReplayOverlay::Parts{.menus = menus, .layers = parts.pauseLayers});
    replay.useOverlay(replayOverlay.get());
    race.useRecord(&menus.record());
  }

  LatePause pause;
  PlayerRaceFlowScreen race;
  ReplayFlowScreen replay;
  LateResults results;
  std::unique_ptr<GameResults> gameResults;           // the game's results (K8 H4): over the menus' state
  std::unique_ptr<GamePause> gamePause;               // the race's pause (K8 H3): over the menus' record (destroyed before the menus, with the rest of this group)
  std::unique_ptr<GameReplayOverlay> replayOverlay;   // the replay's overlay (K8 RP): over the menus' state

 private:
  PlayerRaces& races_;
  MusicWord& music_;
  RaceFailure& failure_;
};

struct FlowLead {
  explicit FlowLead(const FlowParts& parts)
      : logo(parts.logoData, parts.screenSound), title(titleConstantsOf(parts.titleWords), parts.screenSound), demo(parts.demoSource != nullptr ? std::optional<DemoFlowScreen>(std::in_place, *parts.demoSource) : std::nullopt),
        attract(parts.demoSource != nullptr ? std::optional<AttractScenes>(std::in_place, *parts.demoSource, parts.cinematicSource) : std::nullopt),
        loading(parts.loadingWords != nullptr && parts.demoSource != nullptr ? std::optional<LoadingFlowScreen>(std::in_place, loadingConstantsOf(*parts.loadingWords), *parts.demoSource, parts.races, &failure, parts.cinematicSource, parts.problems) : std::nullopt),
        cinematic(parts.cinematicPlan != nullptr ? std::optional<CinematicFlowScreen>(std::in_place, *parts.cinematicPlan, parts.cinematicStream) : std::nullopt),
        raceSide(parts.races != nullptr && parts.music != nullptr ? std::make_unique<RaceSide>(*parts.races, *parts.music, controls, failure) : nullptr),
        ending(hasMenus(parts) ? std::make_unique<GameEnding>() : nullptr),
        musicPlayer(hasMenus(parts) && parts.demoSource != nullptr ? std::make_unique<GameMusicPlayer>(*parts.demoSource) : nullptr),
        loadingConstants(parts.loadingWords != nullptr ? loadingConstantsOf(*parts.loadingWords) : ui::LoadingConstants{}),
        menuEntry(hasMenus(parts) ? std::make_unique<MenuEntryFlowScreen>(MenuEntryFlowScreen::Parts{.arrival = *parts.menuArrival,
                                                                                                      .attach = [this, races = parts.races, demos = parts.demoSource](const MenuParts& menuParts) { return attachMenus(menuParts, races, demos); },
                                                                                                      .loading = loading ? &loadingConstants : nullptr,
                                                                                                      .sound = parts.screenSound,
                                                                                                      .holdLateLoad = parts.holdLateMenus,
                                                                                                      .failure = &failure})
                                  : nullptr),
        modes({.logo = logo,
               .cinematic = cinematic ? &*cinematic : nullptr,
               .title = title,
               .loading = loading ? &*loading : nullptr,
               .demo = demo ? &*demo : nullptr,
               .race = raceSide ? &raceSide->race : nullptr,
               .results = raceSide ? &raceSide->results : nullptr,
               .replay = raceSide ? &raceSide->replay : nullptr,
               .menus = menuEntry.get(),
               .ending = ending.get(),
               .musicPlayer = musicPlayer.get()},
              parts.libraryRandom),
        lead(modes, parts.startAtTick, picturesOf(*this), racesOf(*this), parts.script, &failure, soundsOf(*this), parts.play, parts.record) {
    assert(checkFlowParts(parts).ok());
    controls.follow(lead.controls());
    if (attract) title.useAttract(&*attract);
    logo.useCinematic(cinematic ? parts.cinematicSource : nullptr, failure);   // the first city loads during the logo
  }
  // The flow made over `parts`, or why they cannot make one (`checkFlowParts`): the way to make it in a run, where a refusal must reach the user in a release build too.
  static core::Outcome<std::unique_ptr<FlowLead>> make(const FlowParts& parts) {
    if (const core::Status checked = checkFlowParts(parts); !checked.ok()) return core::Outcome<std::unique_ptr<FlowLead>>::failure(checked.error);
    return core::Outcome<std::unique_ptr<FlowLead>>::success(std::make_unique<FlowLead>(parts));
  }
  FlowLead(const FlowLead&) = delete;
  FlowLead& operator=(const FlowLead&) = delete;

  LogoFlowScreen logo;
  TitleFlowScreen title;
  std::optional<DemoFlowScreen> demo;
  std::optional<AttractScenes> attract;   // which of the attract's scenes is loaded (docs/status/k8/memory.md P3, P4): the title tells it
  RaceFailure failure;     // before the screens that write it
  std::optional<LoadingFlowScreen> loading;
  std::optional<CinematicFlowScreen> cinematic;
  FlowControls controls;   // before the screens that read it
  // The game's menus' screens, made when the menus are there (`attachMenus`, from the entry): null before.
  std::unique_ptr<MenuFlowScreen> menus;   // (not movable: its picture points at itself) after the controls it reads and before the machine that steps it
  std::unique_ptr<RaceSide> raceSide;      // the race, the results and the replay (null in a flow with no races): after the menus whose state its screens step (destroyed first), before the machine
  std::unique_ptr<GameEnding> ending;                // the game's ending (K8) in a flow with the menus: attached to them when they are made
  std::unique_ptr<GameMusicPlayer> musicPlayer;      // the options' music player over its preview race, in a flow with the menus and the attract's demos (which hold the preview): attached with the ending
  ui::LoadingConstants loadingConstants{};           // the entry's animation (the loading screen's own words)
  std::unique_ptr<MenuEntryFlowScreen> menuEntry;    // the Menus slot: the menus' entry, then the menus (after the screens it forwards to: destroyed first)
  flow::Flow modes;
  LeadIn lead;

  // The game's results, once the menus are there (null before, and in a flow with no races).
  const GameResults* gameResults() const { return raceSide ? raceSide->gameResults.get() : nullptr; }

 private:
  static bool hasMenus(const FlowParts& parts) { return parts.menuArrival != nullptr; }
  static MenuFlowScreen::Parts menuPartsOf(const MenuParts& parts, PlayerRaces* races, DemoSource* demos, const FlowControls& controls, const ui::LoadingConstants* loading) {
    return {.tables = parts.tables, .layers = &parts.layers, .colours = parts.colours, .record = parts.record, .recordLoaded = parts.recordLoaded, .races = races, .demos = demos, .controls = &controls,
            .browse = parts.browse, .screen = parts.screen, .store = parts.store, .sound = parts.sound, .textBank = parts.textBank, .logStates = parts.logStates, .turntableFrames = parts.turntableFrames,
            .loading = loading, .heapMark = parts.heapMark};
  }
  // The menus' screens over `parts` (the entry calls it once, when the menus are there): the menus, and with races the game's results, the race's pause and the replay's overlay.
  core::Outcome<MenuEntryFlowScreen::Menus> attachMenus(const MenuParts& parts, PlayerRaces* races, DemoSource* demos) {
    menus = std::make_unique<MenuFlowScreen>(menuPartsOf(parts, races, demos, controls, loading ? &loadingConstants : nullptr));   // (the music player's hand-off draws the entry's animation)
    menus->useCarGate(parts.carGate);
    if (ending) ending->attach(menus.get(), &parts.layers);   // the ending steps the menus' state and draws through their conversion
    if (musicPlayer) musicPlayer->attach(menus.get(), &parts.pauseLayers);   // the player draws over its race through the race-side conversion
    if (raceSide) raceSide->attach(*menus, parts);
    return core::Outcome<MenuEntryFlowScreen::Menus>::success({.screen = menus.get(), .picture = menus.get()});
  }
  static LeadPictures picturesOf(FlowLead& flow) {
    LeadPictures pictures{};
    pictures[static_cast<std::size_t>(flow::Mode::Logo)] = &flow.logo;
    pictures[static_cast<std::size_t>(flow::Mode::Title)] = &flow.title;
    if (flow.cinematic) pictures[static_cast<std::size_t>(flow::Mode::Cinematic)] = &*flow.cinematic;
    if (flow.loading) pictures[static_cast<std::size_t>(flow::Mode::Loading)] = &*flow.loading;
    if (flow.raceSide) pictures[static_cast<std::size_t>(flow::Mode::Results)] = &flow.raceSide->results;
    if (flow.menuEntry) pictures[static_cast<std::size_t>(flow::Mode::Menus)] = flow.menuEntry.get();
    if (flow.ending) pictures[static_cast<std::size_t>(flow::Mode::Ending)] = flow.ending.get();
    return pictures;
  }
  // The modes whose screen renders its own sound block (`LeadSounds`), from the screens: the menus, and the logo and the title when they were given a sound; the demo's race; the game's results (`GameResults`, through
  // `RaceSide::results`: each tick is bracketed by the menus' sound, `MenuFlowScreen::stepRaceSide`); and the Replay, each of whose ticks renders the race's sound (`RaceStage::replayTick`). Without the last two
  // the screens' music wrote a second block in the same tick and the ring, filled twice as fast as it is read, dropped blocks of both (docs/status/k8/playtest-2.md 2).
  static LeadSounds soundsOf(const FlowLead& flow) {
    LeadSounds sounds{};
    sounds[static_cast<std::size_t>(flow::Mode::Menus)] = flow.menuEntry != nullptr;
    sounds[static_cast<std::size_t>(flow::Mode::Logo)] = flow.logo.rendersSound();
    sounds[static_cast<std::size_t>(flow::Mode::Title)] = flow.title.rendersSound();
    sounds[static_cast<std::size_t>(flow::Mode::Demo)] = flow.demo && flow.demo->rendersSound();
    sounds[static_cast<std::size_t>(flow::Mode::Results)] = flow.raceSide != nullptr;
    sounds[static_cast<std::size_t>(flow::Mode::Ending)] = flow.ending != nullptr;   // the ending's ticks are bracketed by the menus' sound (`MenuFlowScreen::stepHandler`): its music is the menus'
    sounds[static_cast<std::size_t>(flow::Mode::Replay)] = flow.raceSide != nullptr;
    sounds[static_cast<std::size_t>(flow::Mode::MusicPlayer)] = flow.musicPlayer != nullptr;   // each tick is bracketed by the menus' sound (`MenuFlowScreen::stepMusicRoom`)
    return sounds;
  }
  static LeadRaces racesOf(FlowLead& flow) {
    LeadRaces races{};
    if (flow.demo) races[static_cast<std::size_t>(flow::Mode::Demo)] = &*flow.demo;
    if (flow.musicPlayer) races[static_cast<std::size_t>(flow::Mode::MusicPlayer)] = flow.musicPlayer.get();
    if (flow.raceSide) {
      races[static_cast<std::size_t>(flow::Mode::Race)] = &flow.raceSide->race;
      races[static_cast<std::size_t>(flow::Mode::Replay)] = &flow.raceSide->replay;
    }
    return races;
  }
};

}  // namespace kamata::host

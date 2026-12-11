// The owner's playtest paths to a Grand Prix's round 2 (docs/status/k8/playtest-2-flow.md, playtest-3-loading.md), headless, over the user's disc: the whole flow with the game's menus (`FlowLead` with a `MenuLoader`,
// no GPU), from the logo through the title and a Grand Prix walk in the menus into round 1, which is the owner's three-lap drive (`KAMATA_OWNER_K5_REPLAY`, kept in place of the menus' choice: the pads cannot steer), to
// its finish; the game's results, the analysis replay and the results again; NEXT Rd.; the menus to round 2, its load, and round 2's first ticks. Every tick a race or the replay is in front builds its frame on the CPU
// (the frame builder, the HUD's layer), as the window does. Two setups:
//   - (no argument) playtest 2: a fresh record, h1.md's walk (STANDARD, class 0); checks that the run reaches round 2 and steps it with no failure (item A), and that the replay's frames have no HUD (item B:
//     `0x216620` never calls the HUD's driver `0x218060`) and the race's do;
//   - `--owner-career` playtest 3: the owner's set-up, the "all" career preset made over the executable's new-record defaults (`makePresetRecord`, written to a career file for `--save`), the
//     EXTRA row's first class (class 1: four rounds, the course order of row 6); on round 2's course card the music choice is moved two tracks on before the confirm. Checks that round 2 loads and steps, that the card's
//     list offered tracks (the choice reached a numbered track: the preset over empty defaults offered ALL and RANDOM alone), and that round 2's `trackChoice` is the card's choice (it was always the designed 0).
// Skipped, never passed, without the disc or the recording (exit 77). No window, no device.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include "career/rules/mode_gate.h"
#include "check.h"
#include "core/race_mode.h"
#include "core/clock.h"
#include "host/career_file.h"
#include "host/career_presets.h"
#include "host/demo_stage.h"
#include "host/file_bytes.h"
#include "host/flow_lead.h"
#include "host/menu_loader.h"
#include "host/menu_record_defaults.h"
#include "host/player_stage.h"
#include "host/prepared_race.h"
#include "host/race_recordings.h"
#include "ui/menu/kit/menu_state.h"
#include "ui/menu/machine/menu_screen.h"
#include "ui/menu/screens/select_course/select_course.h"

int g_failures = 0;

using namespace kamata;

namespace {

class FakeGpu final : public host::SceneGpu {
 public:
  host::TextureCompressionLoad textureCompression() const override { return {}; }   // (no device)
  std::unique_ptr<host::PreparedScene> prepare(const host::FrameBuilder&) override { return std::make_unique<host::PreparedScene>(); }
  bool upload(host::PreparedScene&, std::uint32_t) override { return true; }
  void retire() override {}
  void commit(host::PreparedScene&) override { ++committed; }
  int committed = 0;
};

// The player's races with the first choice of the menus answered by the race in place (the owner's recorded drive, which finishes); every later load is the real one.
class FirstKept final : public host::PlayerRaces {
 public:
  explicit FirstKept(host::PlayerStage& real) : real_(real) {}
  host::RaceStage& stage() override { return real_.stage(); }
  void load(const host::RaceStart& start) override {
    ++loads;
    if (loads == 1) return;   // round 1: the recording in place
    real_.load(start);
  }
  core::Status reload() override { return real_.reload(); }
  bool poll() override { return real_.poll(); }
  core::Status finish() override { return real_.finish(); }
  void ended(flow::ScreenExit exit) override { real_.ended(exit); }
  int loads = 0;

 private:
  host::PlayerStage& real_;
};

// A press held for `kPressTicks` from `at`.
bool pressedAt(std::uint64_t now, std::uint64_t at) { return now >= at && now < at + host::kPressTicks; }

// The Grand Prix runner (group 5, screen 27) and its course card (state 4).
constexpr std::uint32_t kRunnerGroup = 5, kRunnerScreen = 27, kCardState = 4;
constexpr std::uint32_t kCardMusicFrom = 0x1CD;   // the card's counter from which the music choice runs (select_course.md: the list's entry is read at 0x1CC)

// The record of the owner's career: the "all" preset over the new-record defaults of the disc's executable (as `kamatatool save-presets` makes it), written as a career file.
bool writeOwnerCareer(const std::string& disc, const std::filesystem::path& path) {
  const auto defaults = host::gameRecordDefaultsOf(disc);
  if (!defaults.ok()) return false;
  const auto record = host::makePresetRecord(host::CareerPreset::EverythingUnlocked, defaults.value);
  if (!record.ok()) return false;
  host::Careers careers;
  careers.slots[0] = record.value;  return host::writeFileBytes(path.string(), host::encodeCareerFile(careers)).ok();
}

// Round 1's walk in the menus, by the menus' own tick: h1.md's recorded Grand Prix path (STANDARD, class 0), or the owner's career's (the class list: Down to EXTRA, whose first round is class 1).
bool round1Press(bool ownerCareer, std::uint64_t t, host::ControlState& c) {
  if (!ownerCareer) {
    for (std::uint64_t p = 30; p <= 1590; p += 30) c.start = c.start || pressedAt(t, p);
    c.right = pressedAt(t, 435);
    return true;
  }
  for (std::uint64_t p = 30; p <= 420; p += 30) c.start = c.start || pressedAt(t, p);
  c.down = pressedAt(t, 470);
  for (std::uint64_t p = 520; p <= 1600; p += 30) c.start = c.start || pressedAt(t, p);
  return true;
}

int run(bool ownerCareer) {
  host::RaceOptions options;
  options.threads = 8;
  const std::string disc = host::discPath(options);
  const char* owner = std::getenv("KAMATA_OWNER_K5_REPLAY");
  if (disc.empty() || owner == nullptr || *owner == 0 || !std::filesystem::exists(owner)) {
    std::printf("no disc or no KAMATA_OWNER_K5_REPLAY: skipped\n");
    return 77;
  }
  const std::filesystem::path work = std::filesystem::temp_directory_path() / (ownerCareer ? "kamata_flow_owner_career_test" : "kamata_flow_second_race_test");
  std::filesystem::remove_all(work);
  std::filesystem::create_directories(work);
  host::RaceOptions menuOptions = options;
  if (ownerCareer) {
    const std::filesystem::path career = work / "play-all.kcar";
    CHECK(writeOwnerCareer(disc, career));
    menuOptions.save = career.string();
  }
  const core::CounterClock clock;
  auto prepared = host::prepareFlowRun(options, disc, clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  host::FlowRun& run = prepared.value;
  host::RaceOptions ownerOptions = options;
  ownerOptions.replay = owner;
  auto first = host::prepareRace(ownerOptions, disc, clock);
  CHECK(first.ok());
  if (!first.ok()) return 1;

  const host::RaceRecordings recordings{(work / "f.krpl").string(), (work / "last_race.krpl").string()};
  FakeGpu demoGpu, playerGpu;
  const std::uint32_t libraryRandom = run.libraryRandom;
  host::DemoStage demos(run.firstPlan, *run.planner, options, disc, nullptr, clock, demoGpu, false);
  host::MusicWord music;   // the run's word, shared by the player's races and the pause (`FlowParts::music`)
  host::PlayerStage stage(std::make_unique<host::RaceStage>(std::move(first.value), nullptr, true), music, options, disc, host::Vibration::Off, nullptr, nullptr, recordings, clock, playerGpu, false);
  FirstKept races(stage);
  host::MenuLoader menus(menuOptions, disc, "", nullptr, [](host::MenuSetup&) { return core::Outcome<const host::MenuCarGate*>::success(nullptr); });
  host::FlowLead lead({.logoData = run.screens.logo, .titleWords = run.screens.title.words, .libraryRandom = libraryRandom, .loadingWords = &run.screens.loading.words, .demoSource = &demos, .races = &races, .music = &music,
                       .menuArrival = &menus, .holdLateMenus = false});

  namespace word = ui::menu::word;
  const std::size_t cardRow = static_cast<std::size_t>(ui::menu::findScreenByName("select_course"));
  enum class Phase { ToMenus, Round1Menus, Round1, Results, ToRound2, Round2 } phase = Phase::ToMenus;
  std::uint64_t phaseFrom = 0, round2Ticks = 0, raceFrames = 0, raceHud = 0, replayFrames = 0, replayHud = 0, frameErrors = 0;
  std::uint64_t resultsTicksAtEntry = 0, cardMusicAt = 0;
  std::uint32_t cardDefault = 0, cardChosen = 0;
  std::int32_t cardTrack = -2;   // the card's track on the last tick of the card (the race's choice)
  bool sawReplay = false, sawResultsAgain = false;
  std::string firstFrameError;
  const std::uint64_t limit = 60000;
  for (std::uint64_t i = 0; i < limit; ++i) {
    const flow::Mode mode = lead.lead.mode();
    const std::uint64_t now = lead.lead.ticks();
    host::ControlState c{};
    switch (phase) {
      case Phase::ToMenus:   // Start every 40 ticks through the logo and the title, until the menus are in front
        if (mode == flow::Mode::Menus && lead.menus) phase = Phase::Round1Menus;
        else if (mode == flow::Mode::Logo || mode == flow::Mode::Title || mode == flow::Mode::Cinematic) c.start = (now % 40) < host::kPressTicks;
        break;
      case Phase::Round1Menus: {
        const std::uint64_t t = lead.menus->ticks();
        round1Press(ownerCareer, t, c);
        if (mode == flow::Mode::Race) {
          phase = Phase::Round1;
          phaseFrom = now;
        }
        CHECK(t < 4000);
        if (t >= 4000) i = limit;
        break;
      }
      case Phase::Round1:
        if (mode == flow::Mode::Replay) sawReplay = true;
        if (mode == flow::Mode::Results && sawReplay && lead.gameResults()) {
          if (!sawResultsAgain) resultsTicksAtEntry = lead.gameResults()->ticks();
          sawResultsAgain = true;
          c.confirm = pressedAt(lead.gameResults()->ticks() - resultsTicksAtEntry, 150);   // NEXT Rd.
        }
        if (sawResultsAgain && mode == flow::Mode::Menus) {
          std::printf("host_flow_second_race: round 1, its replay and its results done at flow tick %llu (round 1 began at %llu)\n", static_cast<unsigned long long>(now), static_cast<unsigned long long>(phaseFrom));
          phase = Phase::ToRound2;
          phaseFrom = now;
        }
        break;
      case Phase::ToRound2: {   // the menus until round 2 is chosen and loaded: Start every 30 ticks, but on the card of the owner's career the music choice is moved two tracks on, then confirmed
        if (mode == flow::Mode::Menus) {
          const auto& block = lead.menus->state().block;
          const bool onCard = block[word::kGroup] == kRunnerGroup && block[word::kScreen] == kRunnerScreen && block[word::kState] == kCardState;
          if (onCard) cardTrack = ui::menu::selectCourseTrack(lead.menus->state(), cardRow);
          if (ownerCareer && onCard) {
            if (block[word::kCounter] >= kCardMusicFrom && cardMusicAt == 0) {
              cardMusicAt = now;
              cardDefault = block[word::kSelH];
            }
            if (cardMusicAt != 0) {
              c.right = pressedAt(now, cardMusicAt + 10) || pressedAt(now, cardMusicAt + 40);
              c.start = pressedAt(now, cardMusicAt + 90);
              if (now == cardMusicAt + 80) cardChosen = block[word::kSelH];
            }
          } else {
            c.start = ((now - phaseFrom) % 30) == 29;
          }
        }
        if (mode == flow::Mode::Race) phase = Phase::Round2;
        if (now - phaseFrom > 8000) {
          std::printf("host_flow_second_race: the menus did not start round 2 in 8000 ticks (group %u screen %u state %u)\n", lead.menus->state().block[word::kGroup], lead.menus->state().block[word::kScreen],
                      lead.menus->state().block[word::kState]);
          i = limit;
        }
        break;
      }
      case Phase::Round2: break;
    }
    if (phase == Phase::Round2) break;
    if (lead.failure.any()) break;
    lead.lead.step(c);
    // The frame of a race or the replay in front, as the window builds it.
    if (const std::optional<host::RacePicture> picture = lead.lead.race(); picture && picture->frames != nullptr && picture->current->viewCount >= 1 && lead.lead.mode() != flow::Mode::Demo) {
      const bool replay = lead.lead.mode() == flow::Mode::Replay;
      const bool hud = picture->current->views[0].hud.shown;
      (replay ? replayFrames : raceFrames) += 1;
      (replay ? replayHud : raceHud) += hud ? 1 : 0;
      const auto built = picture->frames->build(*picture->previous, *picture->current, 1.0f);
      if (!built.ok() && frameErrors++ == 0) firstFrameError = built.error;
    }
  }
  CHECK(!lead.failure.any());
  if (lead.failure.any()) std::printf("host_flow_second_race: the run failed: %s\n", lead.failure.message().c_str());
  CHECK(phase == Phase::Round2 && races.loads == 2);
  if (ownerCareer && phase == Phase::Round2) {
    const host::RaceStart& start = stage.stage().source().start();
    std::printf("host_flow_second_race: round 2 is class %d round %d, course group %d sub %d; the card's music: list entry %u at first, %u chosen, the race's track %d (the card's %d)\n", start.selection.menuClass,
                start.selection.menuRound, start.selection.group, start.selection.courseSub, cardDefault, cardChosen, start.config.trackChoice, cardTrack);
    CHECK(start.selection.menuClass == 1 && start.selection.menuRound == 1);   // EXTRA's first class, its second round
    CHECK(cardMusicAt != 0 && cardChosen >= 2 && cardChosen != cardDefault);   // the list offered numbered tracks and the presses moved the choice
    CHECK(cardTrack >= 0 && start.config.trackChoice == cardTrack);            // the race plays the card's choice
  }
  // Round 2: its first ticks, with idle pads (past the flyover).
  for (; phase == Phase::Round2 && round2Ticks < 1500 && lead.lead.mode() == flow::Mode::Race && !lead.failure.any(); ++round2Ticks) {
    lead.lead.step(host::ControlState{});
    if (const std::optional<host::RacePicture> picture = lead.lead.race(); picture && picture->frames != nullptr) {
      const auto built = picture->frames->build(*picture->previous, *picture->current, 1.0f);
      if (!built.ok() && frameErrors++ == 0) firstFrameError = built.error;
    }
  }
  std::printf("host_flow_second_race: %llu flow ticks; race frames %llu (HUD on %llu), replay frames %llu (HUD on %llu), frame errors %llu%s%s; round 2 ran %llu ticks; %u races recorded\n",
              static_cast<unsigned long long>(lead.lead.ticks()), static_cast<unsigned long long>(raceFrames), static_cast<unsigned long long>(raceHud), static_cast<unsigned long long>(replayFrames),
              static_cast<unsigned long long>(replayHud), static_cast<unsigned long long>(frameErrors), frameErrors != 0 ? ", the first: " : "", firstFrameError.c_str(), static_cast<unsigned long long>(round2Ticks),
              stage.recordedRaces());
  CHECK(!lead.failure.any() && round2Ticks == 1500 && frameErrors == 0);
  CHECK(sawReplay && replayFrames > 1000 && replayHud == 0 && raceHud > 1000);
  stage.close();
  std::filesystem::remove_all(work);
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

// `--mode free-run|time-attack` (playtest 3: the modes routed): the owner's career, the mode list's item of the mode (Right until the list names it, then Start), Start through its course list, time of day and
// car select, the race loaded and stepped, then the game's pause: EXIT (the mode's own item), the leave page's second row (QUIT) and the menus again. Checks that the race in place is of the mode and steps
// `kModeRaceTicks` ticks with no failure and no refused frame, that the race is left through the pause and that the menus run on after it.
constexpr std::uint64_t kModeRaceTicks = 900;
constexpr std::uint32_t kModeListGroup = 4, kModeListScreen = 26, kModeListReady = 0x14;

int runModeWalk(std::string_view slug) {
  const bool freeRun = slug == "free-run";
  const std::uint32_t item = freeRun ? 0x2C : 0x2A;   // the mode list's items (race_mode_list.md): 0x2A TIME ATTACK, 0x2C FREE RUN
  const core::RaceMode mode = freeRun ? core::RaceMode::FreeRun : core::RaceMode::TimeAttack;
  const int exitRow = freeRun ? 2 : 3;                 // the pause's cursor row of EXIT (pause_game.cpp: the Free Run's fourth item, the Time Attack's fifth)
  host::RaceOptions options;
  options.threads = 8;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const std::filesystem::path work = std::filesystem::temp_directory_path() / ("kamata_flow_mode_" + std::string(slug));
  std::filesystem::remove_all(work);
  std::filesystem::create_directories(work);
  host::RaceOptions menuOptions = options;
  const std::filesystem::path career = work / "play-all.kcar";
  CHECK(writeOwnerCareer(disc, career));
  menuOptions.save = career.string();
  const core::CounterClock clock;
  auto prepared = host::prepareFlowRun(options, disc, clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  host::FlowRun& run = prepared.value;
  FakeGpu demoGpu, playerGpu;
  const std::uint32_t libraryRandom = run.libraryRandom;
  host::DemoStage demos(run.firstPlan, *run.planner, options, disc, nullptr, clock, demoGpu, false);
  host::MusicWord music;   // the run's word, shared by the player's races and the pause (`FlowParts::music`)
  host::PlayerStage stage(nullptr, music, options, disc, host::Vibration::Off, nullptr, nullptr, host::RaceRecordings{}, clock, playerGpu, false);   // no race before the menus choose one (P2)
  host::MenuLoader menus(menuOptions, disc, "", nullptr, [](host::MenuSetup&) { return core::Outcome<const host::MenuCarGate*>::success(nullptr); });
  host::FlowLead lead({.logoData = run.screens.logo, .titleWords = run.screens.title.words, .libraryRandom = libraryRandom, .loadingWords = &run.screens.loading.words, .demoSource = &demos, .races = &stage, .music = &music,
                       .menuArrival = &menus, .holdLateMenus = false});

  namespace word = ui::menu::word;
  enum class Phase { ToMenus, ToModeList, PickMode, ToRace, Race, Leave, After } phase = Phase::ToMenus;
  std::uint64_t phaseFrom = 0, raceTicks = 0, frameErrors = 0, afterTicks = 0;
  std::string firstFrameError;
  bool modeRight = false;
  for (std::uint64_t i = 0; i < 40000 && !lead.failure.any(); ++i) {
    const flow::Mode m = lead.lead.mode();
    const std::uint64_t now = lead.lead.ticks();
    host::ControlState c{};
    const auto* block = lead.menus ? &lead.menus->state().block : nullptr;
    switch (phase) {
      case Phase::ToMenus:
        if (m == flow::Mode::Menus && lead.menus) phase = Phase::ToModeList;
        else c.start = (now % 40) < host::kPressTicks;
        break;
      case Phase::ToModeList:   // Start every 30 ticks (the main menu, the status report, the carousel) until the mode list is in front
        if ((*block)[word::kGroup] == kModeListGroup && (*block)[word::kScreen] == kModeListScreen) phase = Phase::PickMode, phaseFrom = now;
        else c.start = (now % 30) == 29;
        break;
      case Phase::PickMode:
        if ((*block)[word::kGroup] != kModeListGroup) {
          phase = Phase::ToRace;
          phaseFrom = now;
        } else if ((*block)[word::kSubMode] == 1 && (*block)[word::kCounter] >= kModeListReady && (now - phaseFrom) % 20 == 19) {
          if (career::mode_list_item(lead.menus->record(), static_cast<std::int32_t>((*block)[word::kSelH])) == item) c.start = true;
          else c.right = true;
        }
        break;
      case Phase::ToRace:   // Start every 30 ticks through the course list, the time of day and the car select, until the race is in front
        if (m == flow::Mode::Menus) c.start = ((now - phaseFrom) % 30) == 29;
        if (m == flow::Mode::Race) {
          phase = Phase::Race;
          modeRight = stage.stage().source().start().config.mode == mode;
          std::printf("host_flow_mode_walk: %s chosen at flow tick %llu (%s)\n", std::string(slug).c_str(), static_cast<unsigned long long>(now), lead.menus->chosenChoice() ? host::describeMenuRace(*lead.menus->chosenChoice()).c_str() : "?");
        }
        if (now - phaseFrom > 8000) i = 40000;
        break;
      case Phase::Race:
        if (m != flow::Mode::Race) {
          i = 40000;
          break;
        }
        if (++raceTicks == kModeRaceTicks) phase = Phase::Leave, phaseFrom = now;
        break;
      case Phase::Leave: {   // the pause: Start, Down to EXIT once it reads its pads (counter 101), confirm; then the mode's results, which the retire runs in place, confirmed until the race is left
        const std::uint64_t t = now - phaseFrom;
        c.start = t == 10;
        for (int k = 0; k < exitRow; ++k) c.down = c.down || t == 150 + 30 * static_cast<std::uint64_t>(k);
        if (freeRun) {   // the retire runs the Free Run's results in its state 2: their choice from the third row up to the second (the leave; the first is RETRY), confirmed
          c.confirm = t == 260 || (t >= 800 && t % 200 == 0);
          c.up = t == 600;
        } else {   // the Time Attack's: the retire's page (state 3) to its second row and its decision, then the results' third row (the leave's list) and its confirmations
          c.confirm = t == 260 || t == 800 || (t >= 1100 && t % 200 == 0);
          c.down = c.down || t == 500 || t == 1000 || t == 1030;
        }
        if (m == flow::Mode::Menus) phase = Phase::After, phaseFrom = now;
        if (t > 3000) i = 40000;
        break;
      }
      case Phase::After:
        if (m == flow::Mode::Menus) c.start = false;
        if (++afterTicks == 600) i = 40000;
        break;
    }
    lead.lead.step(c);
    if (phase == Phase::Race) {
      if (const std::optional<host::RacePicture> picture = lead.lead.race(); picture && picture->frames != nullptr) {
        const auto built = picture->frames->build(*picture->previous, *picture->current, 1.0f);
        if (!built.ok() && frameErrors++ == 0) firstFrameError = built.error;
      }
    }
  }
  if (lead.failure.any()) std::printf("host_flow_mode_walk: the run failed: %s\n", lead.failure.message().c_str());
  std::printf("host_flow_mode_walk: %s: race of the mode %s, %llu race ticks, frame errors %llu%s%s, menus after the race %llu ticks (group %u screen %u state %u)\n", std::string(slug).c_str(), modeRight ? "yes" : "NO",
              static_cast<unsigned long long>(raceTicks), static_cast<unsigned long long>(frameErrors), frameErrors != 0 ? ", the first: " : "", firstFrameError.c_str(), static_cast<unsigned long long>(afterTicks),
              lead.menus ? lead.menus->state().block[word::kGroup] : 0u, lead.menus ? lead.menus->state().block[word::kScreen] : 0u, lead.menus ? lead.menus->state().block[word::kState] : 0u);
  CHECK(!lead.failure.any());
  CHECK(modeRight && raceTicks == kModeRaceTicks && frameErrors == 0);
  CHECK(phase == Phase::After && afterTicks == 600);
  // The runner took the leave the results chose (its leave state, then the screen `0x1E30870` names): it no longer stands at the race's results state.
  CHECK(lead.menus && !(lead.menus->state().block[word::kGroup] == kRunnerGroup && lead.menus->state().block[word::kState] == 0xB));
  stage.close();
  std::filesystem::remove_all(work);
  return g_failures == 0 ? 0 : 1;
}

int main(int argc, char** argv) {
  if (argc > 2 && std::string_view(argv[1]) == "--mode") return runModeWalk(argv[2]);
  const bool ownerCareer = argc > 1 && std::string_view(argv[1]) == "--owner-career";
  return run(ownerCareer);
}

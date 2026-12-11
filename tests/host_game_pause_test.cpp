// The game's own pause menu in the race (K8 H3, docs/status/k8/h3.md): `host::GamePause` over the race's screen.
//   --walk  the screen as the host wraps it (the lifecycle: feed every tick, open, step; the persistent words kept between two pauses) over walk W8's pad words: after every tick that the pause runs
//           (3601 to 4440 and 4561 to 4910 of the oracle's trace), the pause's ten words and the record's sound bytes equal the trace's. Skipped without the trace and the disc.
//   --race  the player's race screen with the pause over the designed default race: a scripted player pauses, walks the cursor, opens and leaves the sound page, resumes; the simulation advances exactly the
//           race ticks the unpaused run advances; the state the pause leaves is what the same pad samples and choices make with no screen; a retire reaches the flow's `Restart` through the unported page. Needs the disc.
// No window, no device.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <vector>

#include "career/codec.h"
#include "check.h"
#include "flow/screen.h"
#include "host/game_pause.h"
#include "host/menu_layers.h"
#include "host/menu_pad_driver.h"
#include "host/menu_setup.h"
#include "host/menu_sound.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_failure.h"
#include "core/replay.h"
#include "host/race_modes.h"
#include "host/race_stage.h"
#include "host/start_mask.h"
#include "menu/trace_reader.h"
#include "sim/pause_choice.h"
#include "ui/menu/screens/pause_game/pause_game.h"

int g_failures = 0;

using namespace kamata;

namespace {

namespace pg = ui::menu::pause_game;

std::uint32_t le32(const std::vector<std::uint8_t>& b, std::size_t at) { return b[at] | (b[at + 1] << 8) | (b[at + 2] << 16) | (static_cast<std::uint32_t>(b[at + 3]) << 24); }
std::uint16_t le16(const std::vector<std::uint8_t>& b, std::size_t at) { return static_cast<std::uint16_t>(b[at] | (b[at + 1] << 8)); }

class ScriptedControls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return now; }
  std::optional<host::ControlState> now;
};

// A set of races that can load another (a retire's reload succeeds): the one stage, as `SingleRace` but `reload` answers.
class ReloadingRace final : public host::PlayerRaces {
 public:
  ReloadingRace(host::RaceStage& stage, const host::MusicWord& music) : stage_(stage), music_(music) {}
  host::RaceStage& stage() override { return stage_; }
  void load(const host::RaceStart&) override {}
  core::Status reload() override {
    reloadedWith = music_.get();   // the word a restart starts from (the real stage puts it in the race's track)
    return core::done();
  }
  bool poll() override { return true; }
  core::Status finish() override { return core::done(); }
  void ended(flow::ScreenExit) override {}
  std::int32_t reloadedWith = -100;   // none yet

 private:
  host::RaceStage& stage_;
  const host::MusicWord& music_;
};

std::string traceOfWalk() {
  std::ifstream walk(std::string(KAMATA_MENU_WALKS_DIR) + "/W8.txt");
  std::string line;
  while (std::getline(walk, line))
    if (line.rfind("trace ", 0) == 0) return line.substr(6);
  return "race-side/k8-w8-b/menu.kmtr";
}

host::ControlState controlsOfHeld(std::uint16_t held) {
  host::ControlState c;
  c.up = (held & host::kMenuUp) != 0;
  c.down = (held & host::kMenuDown) != 0;
  c.left = (held & host::kMenuLeft) != 0;
  c.right = (held & host::kMenuRight) != 0;
  c.start = (held & host::kMenuStart) != 0;
  c.confirm = (held & host::kMenuCross) != 0;
  c.back = (held & host::kMenuTriangle) != 0;
  c.square = (held & host::kMenuSquare) != 0;
  return c;
}

core::Outcome<std::unique_ptr<host::MenuSetup>> makeSetup(const host::RaceOptions& options) { return host::makeMenuSetup(options, host::discPath(options), ""); }

int walkRun(const host::RaceOptions& options) {
  const char* traces = std::getenv("KAMATA_MENU_TRACES");
  if (traces == nullptr || host::discPath(options).empty()) {
    std::printf("host_game_pause --walk: SKIPPED, KAMATA_MENU_TRACES or the disc is not set\n");
    return 77;
  }
  const std::string path = std::string(traces) + "/" + traceOfWalk();
  if (!std::ifstream(path).good()) {
    std::printf("host_game_pause --walk: SKIPPED, no trace %s\n", path.c_str());
    return 77;
  }
  menutest::MenuTrace trace;
  std::string error;
  if (!trace.open(path, error)) {
    std::printf("FAIL: %s\n", error.c_str());
    return 1;
  }
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  constexpr std::uint32_t kFirst = 3591, kLast = 5600;
  if (!trace.readSpan(kFirst, kLast, ticks, before, error) || ticks.empty() || !before.hasEntry) {
    std::printf("FAIL: the trace's span: %s\n", error.c_str());
    return 1;
  }
  const int padBlock = trace.blockIndex(0x368380), recordBlock = trace.blockIndex(0x1E2D100);
  if (padBlock < 0 || recordBlock < 0) {
    std::printf("FAIL: the trace holds no pad block or record block\n");
    return 1;
  }
  const auto traceWord = [&](const menutest::TraceTick& at, std::uint32_t address, std::uint32_t& value) {
    const auto& infos = trace.blockInfo();
    for (std::size_t b = 0; b < infos.size(); ++b)
      if (!infos[b].indirect && address >= infos[b].address && address + 4 <= infos[b].address + infos[b].length && at.blocks[b].size() >= address - infos[b].address + 4) {
        value = le32(at.blocks[b], address - infos[b].address);
        return true;
      }
    return false;
  };

  auto made = makeSetup(options);
  CHECK(made.ok());
  if (!made.ok()) return 1;
  host::MenuSetup& setup = *made.value;
  const auto recordAt = [&](const menutest::TraceTick& at) {
    const std::vector<std::uint8_t>& block = at.blocks[static_cast<std::size_t>(recordBlock)];
    if (block.size() < 0x60 + career::kSlotSize) {
      std::fprintf(stderr, "FAIL: the trace's record block is %zu bytes, a slot after its prefix needs %zu\n", block.size(), static_cast<std::size_t>(0x60 + career::kSlotSize));
      std::exit(1);
    }
    return career::decode_record(std::span<const std::uint8_t>(block.data() + 0x60, career::kSlotSize));
  };
  setup.record = recordAt(before.entry);
  host::MusicWord music;   // (the walk's word: none until its sound page picks one)
  host::GamePause pause({.tables = *setup.data->tables, .layers = *setup.data->pauseLayers, .colours = setup.data->art.colours.words, .record = setup.record, .music = music, .quiet = true});

  // The pause runs in the race's ticks 3601 to 4440 (the first pause, ended by CANCEL's result 0) and 4561 to 4910 (the second, to the retire's page, which this screen does not port).
  const auto inScope = [](std::uint32_t tick) { return (tick >= 3601 && tick <= 4440) || (tick >= 4561 && tick <= 5600); };
  std::size_t compared = 0, ticksRun = 0, saved = 0;
  bool first = true;
  for (std::size_t i = 0; i < ticks.size(); ++i) {
    const menutest::TraceTick& tick = ticks[i];
    const menutest::TraceTick& previous = i == 0 ? before.entry : ticks[i - 1];
    const std::uint32_t at = tick.counter;
    const std::uint16_t held = le16(tick.blocks[static_cast<std::size_t>(padBlock)], 0x1C);
    pause.feedPads(controlsOfHeld(held), inScope(at));
    if (!inScope(at)) continue;
    if (at == 3601 || at == 4561) {
      pause.open();
      if (first) {   // the words the game's own code had made before the first pause: the persistent ones (the ring's place, the saved bytes, the music choice, the scroll) and the chances
        first = false;
        for (std::size_t w = 0; w < pg::kPoolAddresses.size(); ++w) {
          std::uint32_t value = 0;
          CHECK(traceWord(previous, pg::kPoolAddresses[w], value));
          if (w >= pg::kPointerX) pause.setPoolWord(w, value);
        }
        std::uint32_t chances = 0;
        CHECK(traceWord(previous, 0x1E2D140, chances));
        pause.setChances(chances);
      }
    }
    ui::menu::RaceFacts race;   // the retire page's words from the trace (the host names them from the simulation: the race screen, D1630)
    {
      const auto direct = [&](std::uint32_t address, std::size_t offset, std::uint32_t& out) {
        const int block = trace.blockIndex(address);
        if (block >= 0 && tick.blocks[static_cast<std::size_t>(block)].size() >= offset + 4) out = le32(tick.blocks[static_cast<std::size_t>(block)], offset);
      };
      const auto behind = [&](std::uint32_t pointer, std::size_t offset, std::uint32_t& out) {
        const int block = trace.indirectBlockIndex(pointer);
        if (block >= 0 && tick.blocks[static_cast<std::size_t>(block)].size() >= offset + 4) out = le32(tick.blocks[static_cast<std::size_t>(block)], offset);
      };
      direct(0x1DBFD0C, 0, race.lapCount);
      behind(0x1DBFD18, 0x204, race.lapRecordCount);
      behind(0x1DC0A28, 0x204, race.altRecordCount);
      direct(0x1DBFCF0, 0, race.direction);
      direct(0x1DBFCF0, 8, race.course);
      direct(0x1DC098C, 0, race.raceTime);
      direct(0x1DC09FC, 0, race.modeSub);
      direct(0x1DBFD14, 0, race.position);
      direct(0x1DC09F0, 4, race.finishPosition);
      for (std::size_t i = 0; i < race.lapTimes.size(); ++i) behind(0x1DC09EC, i * 4, race.lapTimes[i]);
    }
    const host::GamePause::Answer answer = pause.step({.raceMode = 0, .port = 0, .race = race});
    ++ticksRun;
    for (std::size_t w = 0; w < pg::kPoolAddresses.size(); ++w) {
      std::uint32_t want = 0;
      if (!traceWord(tick, pg::kPoolAddresses[w], want)) continue;
      ++compared;
      if (pause.poolWord(w) != want) {
        std::printf("FAIL: tick %u: pause word %zu (%X) is %X, the trace's is %X\n", at, w, pg::kPoolAddresses[w], pause.poolWord(w), want);
        ++g_failures;
        return 1;   // the first difference
      }
    }
    const career::Record want = recordAt(tick);
    if (setup.record.volume_0 != want.volume_0 || setup.record.volume_1 != want.volume_1 || setup.record.volume_2 != want.volume_2 || setup.record.sound_output_mode != want.sound_output_mode) {
      std::printf("FAIL: tick %u: the sound bytes of the record are %u %u %u %u, the trace's %u %u %u %u\n", at, setup.record.volume_0, setup.record.volume_1, setup.record.volume_2, setup.record.sound_output_mode,
                  want.volume_0, want.volume_1, want.volume_2, want.sound_output_mode);
      ++g_failures;
      return 1;
    }
    if (setup.record.volume_0 != recordAt(before.entry).volume_0 || setup.record.sound_output_mode != recordAt(before.entry).sound_output_mode) ++saved;
    if (at == 4440) CHECK(answer.kind == host::GamePause::Kind::Exit && answer.code == 0);   // CANCEL: the race goes on
    else if (at == 5600) CHECK(answer.kind == host::GamePause::Kind::Exit && answer.code == 4);   // QUIT GP: the leave ends
    else CHECK(answer.kind == (pause.poolWord(pg::kState) == pg::kStateSound ? host::GamePause::Kind::SoundPage : host::GamePause::Kind::Stay));   // the screen's result is state + 6: 16 on the sound page (state 10), which the race answers every tick
  }
  std::printf("host_game_pause --walk: %zu ticks of the pause stepped, %zu words equal the trace's (ten each tick), the sound bytes equal on all (%zu with a changed byte)\n", ticksRun, compared, saved);
  CHECK(!ticks.empty() && before.hasEntry);
  CHECK(ticksRun == 840 + 1040 && saved > 0);
  return g_failures == 0 ? 0 : 1;
}

// One scripted race: the entering press, idle to tick 900, then the taps of `taps` (tick, control) after it.
struct Tap {
  std::uint64_t tick;
  host::ControlState controls;
};

int raceRun(const host::RaceOptions& options) {
  if (host::discPath(options).empty()) {
    std::printf("host_game_pause --race: SKIPPED, no disc\n");
    return 77;
  }
  auto made = makeSetup(options);
  CHECK(made.ok());
  if (!made.ok()) return 1;
  host::MenuSetup& setup = *made.value;
  auto madeSound = host::makeMenuSound(*setup.data->game, setup.data->image);   // the menus' sound is made apart from their setup (fast boot)
  CHECK(madeSound.ok());
  if (!madeSound.ok()) return 1;
  host::MenuSound& sound = *madeSound.value;
  const core::CounterClock clock;
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};

  host::ControlState start, down, up, confirm, back;
  start.start = true;
  down.down = true;
  up.up = true;
  confirm.confirm = true;
  back.back = true;
  host::ControlState entering = start;
  // The script: Start pauses at 900; the pause ignores input for its first 100 ticks; Down (SOUND), Cross (the sound page), Triangle (back to the list), Up (CANCEL), Cross (resume).
  const std::vector<Tap> taps = {{900, start}, {1010, down}, {1030, confirm}, {1060, back}, {1080, up}, {1100, confirm}};
  constexpr std::uint64_t kSteps = 1200;
  const auto controlsAt = [&](std::uint64_t t) {
    if (t < 5) return entering;
    for (const Tap& tap : taps)
      if (tap.tick == t) return tap.controls;
    return host::ControlState{};
  };

  // Run B: the player's race screen with the game's pause.
  auto preparedB = host::prepareRace(options, host::discPath(options), clock);
  CHECK(preparedB.ok());
  if (!preparedB.ok()) return 1;
  host::RaceStage stageB(std::move(preparedB.value), nullptr, true);   // recording: run C takes the choices (the sound page's, the resume's word) from it
  host::MusicWord musicB;
  musicB.set(stageB.session().state().race.trackChoice);   // (the word is the track the race was started with)
  ReloadingRace racesB(stageB, musicB);
  ScriptedControls controls;
  host::RaceFailure failureB;
  // K8 F1 (D1886): with the menus' sound lent, the pause's cues play into the lane the race's sound adds to its ring block; the replay and audio hashes below must not move.
  host::GamePause pause({.tables = *setup.data->tables, .layers = *setup.data->pauseLayers, .colours = setup.data->art.colours.words, .record = setup.record, .music = musicB, .quiet = true, .sound = &sound, .onQuit = nullptr});
  host::PlayerRaceFlowScreen screenB(racesB, controls, failureB, pause);
  const std::uint64_t cuesBefore = sound.cues();
  std::uint64_t pausedSteps = 0;
  bool sawList = false, sawSound = false, backToList = false, resumed = false;
  std::uint32_t cursorAfterDown = 99;
  for (std::uint64_t t = 0; t < kSteps; ++t) {
    controls.now = controlsAt(t);
    const bool wasPaused = screenB.paused();
    if (wasPaused) ++pausedSteps;
    CHECK(screenB.step({}, context) == flow::ScreenStatus::Running);
    if (wasPaused) {
      const std::uint32_t state = pause.poolWord(pg::kState), cursor = pause.poolWord(pg::kCursor);
      sawList = sawList || state == pg::kStateList;
      if (t == 1011) cursorAfterDown = cursor;
      if (t == 1031) sawSound = state == pg::kStateSound;
      if (t == 1031) pause.setPoolWord(pg::kMusicChoice, 7);   // a track picked on the sound page (the game's word 0x1DC0040: the pause writes it to the race's loads at its next step)
      if (t == 1061) backToList = state == pg::kStateList && cursor == 1;
      if (t == 1100) resumed = !screenB.paused();
    }
    if (t == 900) CHECK(screenB.paused() && pause.picture() == nullptr);   // the pause began at the end of the Start tick: no picture of it yet
    if (t == 905) CHECK(pause.picture() != nullptr && !pause.frame().calls.empty());
  }
  std::printf("host_game_pause --race: list %d, cursor after Down %u, sound page %d, back to the list %d, resumed %d\n", sawList, cursorAfterDown, sawSound, backToList, resumed);
  CHECK(sawList && cursorAfterDown == 1 && sawSound && backToList && resumed && !screenB.paused());
  // B1 (round 3): the pick is the game's word, which the race's loads hold (a Retry's set-up copies it), and the resume copied it into the race's track: the track the race plays is the pick, not the one it started with.
  CHECK(musicB.get() == 7 && stageB.session().state().race.trackChoice == 7);
  CHECK(!failureB.any());
  CHECK(stageB.sound() != nullptr);   // the run has sound (a run without it would check nothing of the music)
  if (stageB.sound() != nullptr) {   // the track the pause picked streams from the disc: nothing was missing, slot 0 plays it, and the race's sound holds no music entry
    CHECK(stageB.sound()->ignored().missingStream == 0 && stageB.sound()->ignored().streamFailed == 0);
    CHECK(stageB.sound()->streamStates()[0].state == audio::StreamState::Playing);
    CHECK(stageB.sound()->heldStreamBytes() < 4 * 1024 * 1024);
  }
  const std::uint64_t pauseCues = sound.cues() - cuesBefore;
  CHECK((stageB.sound() == nullptr || pauseCues >= 4) && sound.failure().empty());   // the opening (0xB), the cursor, the sound page's and the resume's cues were made on the menus' sound
  CHECK(sound.ignoredByMixer() == 0);   // every cue's sample was in memory: the lane carried the sound, not silence
  std::printf("host_game_pause --race: %llu cues of the pause made on the menus' sound (the lane), %llu ignored by its mixer, its failure \"%s\"\n", static_cast<unsigned long long>(pauseCues),
              static_cast<unsigned long long>(sound.ignoredByMixer()), sound.failure().c_str());
  const std::int32_t clockB = stageB.session().state().race.raceClock;

  // Run A: the same race with no pause: it advances exactly the ticks the paused run's race advanced.
  auto preparedA = host::prepareRace(options, host::discPath(options), clock);
  CHECK(preparedA.ok());
  if (!preparedA.ok()) return 1;
  host::RaceStage stageA(std::move(preparedA.value), nullptr, false);
  host::SingleRace racesA(stageA);   // (its pause is never made: it never pauses)
  host::RaceFailure failureA;
  host::NeverPause never;   // run A never pauses
  host::PlayerRaceFlowScreen screenA(racesA, controls, failureA, never);
  for (std::uint64_t t = 0; t < kSteps - pausedSteps; ++t) {
    controls.now = t < 5 ? entering : host::ControlState{};
    CHECK(screenA.step({}, context) == flow::ScreenStatus::Running);
  }
  CHECK(stageA.session().state().race.raceClock == clockB && stageA.session().state().race.worldCount == stageB.session().state().race.worldCount);
  std::printf("host_game_pause --race: %llu paused steps of %llu, the race clock %d equals the unpaused run's after %llu steps, the world count %d\n", static_cast<unsigned long long>(pausedSteps),
              static_cast<unsigned long long>(kSteps), clockB, static_cast<unsigned long long>(kSteps - pausedSteps), stageB.session().state().race.worldCount);

  // Run C: the same controls and the same choices with no screen at all (the stage directly): the state hash chain is the screen's.
  auto preparedC = host::prepareRace(options, host::discPath(options), clock);
  CHECK(preparedC.ok());
  if (!preparedC.ok()) return 1;
  host::RaceStage stageC(std::move(preparedC.value), nullptr, false);
  // Replayed from what run B did: the same pad samples and the pause choices run B's recording holds (the sound page's ticks, the resume with the menus' music word), while the menu is up.
  const auto recordedB = stageB.recording();
  CHECK(recordedB.ok());
  if (!recordedB.ok()) return 1;
  const auto replayB = core::decodeReplay(recordedB.value);
  CHECK(replayB.ok());
  if (!replayB.ok()) return 1;
  host::StartMask mask;
  mask.arm();
  bool paused = false;
  for (std::uint64_t t = 0; t < kSteps; ++t) {
    host::ControlState live = mask.apply(controlsAt(t));
    std::optional<sim::PauseInput> choice;
    if (paused) {
      choice = sim::decodePauseInput(replayB.value.tickRecord(t)[0]);
      live.start = false;
    }
    const host::TickResult result = stageC.tick(live, choice);
    CHECK(result.kind == host::TickKind::Stepped);
    paused = result.paused;
  }
  CHECK(stageC.replay().value() == stageB.replay().value());
  if (stageB.sound() != nullptr && stageC.sound() != nullptr) {   // the race's own audio (its hash chain over the blocks) is the same with the lane: only the ring's copy has the cues
    CHECK(stageB.sound()->hash() == stageC.sound()->hash());
    std::printf("host_game_pause --race: the race's audio hash with the pause's cues %016llx equals the run with no screen %016llx\n", static_cast<unsigned long long>(stageB.sound()->hash()),
                static_cast<unsigned long long>(stageC.sound()->hash()));
  } else {
    std::printf("host_game_pause --race: this race has no sound: the lane was not used\n");
  }
  std::printf("host_game_pause --race: the replay hash with the game's pause %016llx equals the same samples and choices with no screen %016llx\n", static_cast<unsigned long long>(stageB.replay().value()),
              static_cast<unsigned long long>(stageC.replay().value()));

  // The exits: pause, RETIRE (Down twice, Cross), the retire's fade of 160 ticks, then the page (state 3, ported in U2b): RETRY (Cross) ends the race screen as the flow's `Restart`; QUIT GP (Down, Cross) as `Left`.
  // The page takes input from about 100 ticks after the fade, so its taps are late.
  struct Exit {
    const char* name;
    std::vector<Tap> taps;
    flow::ScreenExit want;
    bool pickTrack;   // the sound page picks track 7 first (note 7): a Retry starts from the game's word
  };
  // (the first goes by the sound page: Down, Cross (the page, where the pick is made at 1031), Triangle, Down to RETIRE, Cross; the page's taps are shifted by the 50 ticks that takes)
  const std::vector<Exit> exits = {{"SOUND (track 7), RETIRE then RETRY", {{900, start}, {1010, down}, {1030, confirm}, {1060, back}, {1080, down}, {1100, confirm}, {1450, confirm}}, flow::ScreenExit::Restart, true},
                                   {"RETIRE then RETRY", {{900, start}, {1010, down}, {1030, down}, {1050, confirm}, {1400, confirm}}, flow::ScreenExit::Restart, false},
                                   {"RETIRE then QUIT GP", {{900, start}, {1010, down}, {1030, down}, {1050, confirm}, {1400, down}, {1450, confirm}}, flow::ScreenExit::Left, false}};
  for (const Exit& exit : exits) {
    auto preparedD = host::prepareRace(options, host::discPath(options), clock);
    CHECK(preparedD.ok());
    if (!preparedD.ok()) return 1;
    host::RaceStage stageD(std::move(preparedD.value), nullptr, false);
    host::MusicWord musicD;
    musicD.set(stageD.session().state().race.trackChoice);   // (the word is the track the race was started with)
    const std::int32_t startedWith = musicD.get();
    ReloadingRace racesD(stageD, musicD);
    host::RaceFailure failureD;
    host::GamePause pauseD({.tables = *setup.data->tables, .layers = *setup.data->pauseLayers, .colours = setup.data->art.colours.words, .record = setup.record, .music = musicD, .quiet = true});
    host::PlayerRaceFlowScreen screenD(racesD, controls, failureD, pauseD);
    flow::ScreenStatus status = flow::ScreenStatus::Running;
    std::uint64_t endedAt = 0;
    for (std::uint64_t t = 0; t < 3000 && status == flow::ScreenStatus::Running; ++t) {
      host::ControlState c = t < 5 ? entering : host::ControlState{};
      for (const Tap& tap : exit.taps)
        if (tap.tick == t) c = tap.controls;
      controls.now = c;
      if (exit.pickTrack && t == 1031 && pauseD.poolWord(pg::kState) == pg::kStateSound) pauseD.setPoolWord(pg::kMusicChoice, 7);   // (as run B's pick: the pause writes the game's word at its next step)
      status = screenD.step({}, context);
      endedAt = t;
    }
    CHECK(status == flow::ScreenStatus::Done && screenD.exit() == exit.want && !failureD.any());
    // B1, note 7: the retire's reload starts from the game's word: the pick on the sound page (7), else the track the race started with.
    if (exit.want == flow::ScreenExit::Restart) CHECK(racesD.reloadedWith == (exit.pickTrack ? 7 : startedWith) && musicD.get() == racesD.reloadedWith);
    else CHECK(racesD.reloadedWith == -100);
    std::printf("host_game_pause --race: %s ended the race screen at step %llu with exit %d (wanted %d)\n", exit.name, static_cast<unsigned long long>(endedAt), static_cast<int>(screenD.exit()), static_cast<int>(exit.want));
  }

  // Kamata#20: a Free Run retired from the pause (Down twice to EXIT, Cross) runs its results page in the pause (state 2, `0x270910`), which draws the information line. The pause is a race-side handler, so
  // each such frame also records the send of the line's glyph sheet (`0x21F980`, slot gp - 0x5668), from which the layer builder draws the glyphs; without it they took the course backdrop's upload.
  {
    host::RaceOptions freeRun = options;
    freeRun.mode = host::raceModeIndexOf("free-run");
    auto preparedF = host::prepareRace(freeRun, host::discPath(freeRun), clock);
    CHECK(preparedF.ok());
    if (!preparedF.ok()) return 1;
    host::RaceStage stageF(std::move(preparedF.value), nullptr, false);
    host::MusicWord musicF;
    musicF.set(stageF.session().state().race.trackChoice);
    ReloadingRace racesF(stageF, musicF);
    host::RaceFailure failureF;
    host::GamePause pauseF({.tables = *setup.data->tables, .layers = *setup.data->pauseLayers, .colours = setup.data->art.colours.words, .record = setup.record, .music = musicF, .quiet = true});
    host::PlayerRaceFlowScreen screenF(racesF, controls, failureF, pauseF);
    const std::vector<Tap> retire = {{900, start}, {1010, down}, {1030, down}, {1050, confirm}};
    std::uint32_t infoFrames = 0, sentFrames = 0;
    flow::ScreenStatus status = flow::ScreenStatus::Running;
    for (std::uint64_t t = 0; t < 1500 && status == flow::ScreenStatus::Running; ++t) {
      host::ControlState c = t < 5 ? entering : host::ControlState{};
      for (const Tap& tap : retire)
        if (tap.tick == t) c = tap.controls;
      controls.now = c;
      status = screenF.step({}, context);
      const auto& calls = pauseF.frame().calls;
      if (!std::any_of(calls.begin(), calls.end(), [](const auto& call) { return call.primitive == view::MenuPrimitive::InfoLine; })) continue;
      ++infoFrames;
      if (std::any_of(calls.begin(), calls.end(), [](const auto& call) { return call.primitive == view::MenuPrimitive::DirectPacket && call.ints[0] == 0x21F980u && call.ints[1] == 0xFFFFA998u; })) ++sentFrames;
    }
    CHECK(infoFrames >= 400 && sentFrames == infoFrames);   // (417 frames of the page in this script: a floor, so that a page that stops drawing the line fails too)
    std::printf("host_game_pause --race: the Free Run's results page drew the information line in %u frames, its glyph sheet sent in %u\n", infoFrames, sentFrames);
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  host::RaceOptions options;
  options.threads = 8;
  const std::string mode = argc > 1 ? argv[1] : "--race";
  return mode == "--walk" ? walkRun(options) : raceRun(options);
}

// The demo race of the attract loop over the user's disc (docs/behaviour/flow.md 5; src/host/demo_race.h, demo_flow_screen.h): it is set up from its own words, runs 7,200 ticks and ends by its clock, with the white
// fade-in first, the black fade-out last and no HUD; starting it over gives the same ticks; Start ends it at once; the flow's screen over it carries the random stream and ends as it should. Skipped, never passed,
// without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER (exit code 77). No window and no device.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include <vector>

#include "check.h"
#include "fixed_demo_source.h"
#include "core/clock.h"
#include "flow/screen.h"
#include "host/default_race.h"
#include "host/demo_flow_screen.h"
#include "host/demo_race.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "load/disc_game.h"
#include "host/sound_wants.h"
#include "sim/race_music_ids.h"
#include "sim/spark_burst_log.h"
#include "sanitizer_budget.h"

int g_failures = 0;

using namespace kamata;

namespace {

constexpr std::uint32_t kDemoTicks = 7200;

std::uint32_t g_firstFrameWord = 0;   // the first demo's, from the selector's plan

sim::TickInput inputAt(std::uint32_t tick) { return host::demoTickInput(tick, g_firstFrameWord); }


// Runs the whole demo; `chain` takes the hashes of the first `chained` ticks and the facts of the fades are noted at the ends.
struct Whole {
  std::uint32_t ticks = 0;
  bool over = false;
  std::string refusal;
  host::HashChain first;                       // the first 300 ticks' state and event hashes
  view::ScreenFadeFact firstFade, lastFade;
  bool hudEver = false, postedAlways = true;
  std::array<std::int8_t, 11> indices{};         // the status records' indices at tick 999 (the cars' classes, then the end of the list)
  float amountOfCar6 = 0.0f, amountOfCar9 = 0.0f;   // how far the pop-up lamps are up (the status record's amount) at tick 999
  std::uint32_t sparkBurstsMax = 0, sparkAgeMax = 0, sparkFreeTicks = 0;   // the bursts of sparks alive at most, the oldest age seen, and the ticks with none alive after the first
  bool sparksEver = false;
  std::uint32_t soundStarts = 0;                 // the voice starts and stream events of the whole demo
  std::uint32_t loudBlocks = 0;                  // the ticks whose rendered block peaks over 1000 (of 32767)
  std::array<std::int32_t, 4> litLevels{};       // the lamps' level of the cars 6 to 9 at tick 999
  // The music (docs/status/k8/playtest-2.md 1): the ticks of the stream events (-1: none), the entry the start names and whether it started running.
  std::int64_t musicStartTick = -1, musicRunTick = -1, musicStopTick = -1;
  std::uint32_t musicStarts = 0, musicStops = 0, musicEntry = 0;
  bool musicStartedRunning = true;
};

// Each tick is heard (`stepHeardDemo`, the flow screen's step): the tick reads what `sound` said of the tick before, and `sound` renders it.
Whole runWhole(host::RaceSession& session, host::RaceSound& sound, std::uint32_t limit = kDemoTicks + 5) {
  Whole whole;
  std::vector<std::int16_t> block;
  sound.captureInto(&block);
  for (std::uint32_t tick = 0; tick < limit; ++tick) {
    block.clear();
    const auto stepped = host::stepHeardDemo(session, &sound, tick, g_firstFrameWord, false);
    if (!stepped.ok()) {
      whole.refusal = stepped.error;
      break;
    }
    ++whole.ticks;
    std::int32_t peak = 0;
    for (const std::int16_t s : block) peak = std::max(peak, std::abs(std::int32_t{s}));
    if (peak > 1000) ++whole.loudBlocks;
    for (const sim::SoundEvent& event : session.events().sound) {
      const auto* change = std::get_if<sim::VoiceChange>(&event);
      const bool levelOrReverb = (change != nullptr && !change->fields.sample) || std::holds_alternative<sim::VoiceReverb>(event) || std::holds_alternative<sim::ReverbMode>(event) ||
                                 std::holds_alternative<sim::ReverbDepth>(event) || std::holds_alternative<sim::MasterVolume>(event);
      if (!levelOrReverb) ++whole.soundStarts;   // a voice start, a key or a stream event: something to play
      if (const auto* start = std::get_if<sim::StreamDiscStart>(&event)) {
        if (whole.musicStarts++ == 0) {
          whole.musicStartTick = tick;
          whole.musicEntry = start->entry;
          whole.musicStartedRunning = start->running;
        }
      }
      if (std::holds_alternative<sim::StreamDiscRun>(event) && whole.musicRunTick < 0) whole.musicRunTick = tick;
      if (std::holds_alternative<sim::StreamDiscStop>(event)) {
        ++whole.musicStops;
        whole.musicStopTick = tick;
      }
    }
    if (tick == 999) {   // the oracle's snapshot at the attract's tick 5602 (full-demo-5602) is the entry of this demo's tick 1000: the four last cars are in the tunnel
      const sim::SimState& s = session.state();
      for (std::size_t car = 0; car < whole.indices.size(); ++car) whole.indices[car] = s.status[car].index;
      whole.amountOfCar6 = s.status[6].slotAmount;
      whole.amountOfCar9 = s.status[9].slotAmount;
      whole.litLevels = {s.status[6].slotFirst, s.status[7].slotFirst, s.status[8].slotFirst, s.status[9].slotFirst};
    }
    const view::ViewFacts& facts = session.current().views[0];
    if (tick == 0) whole.firstFade = facts.screenFade.fades[0];
    whole.lastFade = facts.screenFade.fades[0];
    whole.hudEver = whole.hudEver || facts.hud.shown;
    whole.postedAlways = whole.postedAlways && view::isPosed(facts.camera);
    // The bursts of sparks of the picture age and go (playtest 5: the demo's race clock never counts, and its bursts stayed where they were thrown for good).
    whole.sparkBurstsMax = std::max<std::uint32_t>(whole.sparkBurstsMax, facts.sparks.count);
    for (std::uint32_t i = 0; i < facts.sparks.count; ++i) whole.sparkAgeMax = std::max(whole.sparkAgeMax, facts.sparks.bursts[i].age);
    if (facts.sparks.count != 0) whole.sparksEver = true;
    else if (whole.sparksEver) ++whole.sparkFreeTicks;   // a tick with none alive after one had been
    if (tick < 300) {
      const host::TickHashes hashes = session.hashes();   // (the heard step makes none: the flow reads none)
      whole.first.add(hashes.state);
      whole.first.add(hashes.events);
    }
    if (stepped.value) {
      whole.over = true;
      break;
    }
  }
  sound.captureInto(nullptr);
  return whole;
}

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto game = load::DiscGame::open(disc);
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const auto ramps = game.value->demoRamps();
  const auto demoCars = game.value->demoCars();
  CHECK(ramps.ok() && demoCars.ok());
  if (!ramps.ok() || !demoCars.ok()) return 1;
  host::DemoPlan plan = host::DemoPlanner(ramps.value, demoCars.value).next();   // the first demo
  plan.frameWord = 4602;   // the oracle's frame word at its first tick (the wait sets it from the flow's tick in the program: `host_attract_timeline`)
  g_firstFrameWord = plan.frameWord;
  auto prepared = host::prepareDemoRace(options, disc, clock, plan);
  CHECK(prepared.ok());
  if (!prepared.ok()) {
    std::printf("%s\n", prepared.error.c_str());
    return 1;
  }
  host::RaceSession& session = *prepared.value.session;
  CHECK(prepared.value.source.start().config.mode == core::RaceMode::Demo && !prepared.value.source.fromReplay());

  // The line-up the set-up made from the executable's class table agrees with the ten cars the source says: ten computer cars and no player.
  CHECK(session.state().race.carCount == 10 && session.state().race.computerCount == 10 && session.state().race.playerCount == 0);

  // The whole demo: 7,200 ticks and the clock ends it, no refusal; the picture has a camera from the first tick; the white fade opens it (alpha 127) and the black one closes it (alpha 126); no HUD.
  CHECK(prepared.value.sound != nullptr);   // the demo is heard (K8 A2)
  if (prepared.value.sound == nullptr) return 1;
  host::RaceSound& sound = *prepared.value.sound;
  // Under ASan this first run stops at tick 1,100 (past the snapshot at tick 999): the end of the demo (the clock, the black fade, the music's stop) is reached by the flow screen's run below, which goes
  // through all 7,200 ticks too, and the checks that need the end of this run are left out.
  constexpr std::uint32_t kFirstRunTicks = test::forSanitized<std::uint32_t>(kDemoTicks + 5, 1100);
  test::announceShortForm("host_demo_race", "the first run stops at tick 1,100 (no end-of-demo fade, clock or music-stop checks); the flow screen's run to the end stays");
  const Whole a = runWhole(session, sound, kFirstRunTicks);
  if (!a.refusal.empty()) std::printf("refused at tick %u: %s\n", a.ticks, a.refusal.c_str());
  if (test::kSanitized) {
    CHECK(a.refusal.empty() && !a.over && a.ticks == kFirstRunTicks);
  } else {
    CHECK(a.refusal.empty() && a.over && a.ticks == kDemoTicks);
  }
  CHECK(a.firstFade.alpha == 127 && a.firstFade.colour == (std::array<std::uint8_t, 3>{255, 255, 255}));
  if (!test::kSanitized) CHECK(a.lastFade.alpha == 126 && a.lastFade.colour == (std::array<std::uint8_t, 3>{0, 0, 0}));
  CHECK(!a.hudEver && a.postedAlways);
  // The demo throws bursts of sparks (8 at most alive in the first demo), and every one ages and goes within the life of 60 ticks: before the fix the demo's race clock (which never counts) was the age's clock, every
  // burst stayed at age 0 for good and the log stayed full (playtest 5: sparks stuck in the middle of the road).
  std::printf("host_demo_race: sparks: %u bursts alive at most, the oldest %u ticks, %u ticks with none alive after the first\n", a.sparkBurstsMax, a.sparkAgeMax, a.sparkFreeTicks);
  CHECK(a.sparksEver && a.sparkBurstsMax > 0 && a.sparkAgeMax < sim::kSparkBurstLife && (test::kSanitized || a.sparkFreeTicks > 0));

  // The pop-up lamps (D1090). The status records carry the cars' classes (the oracle's demo snapshots, full-demo-5602: 2 6 4 0 8 2 4 6 0 8, then the end of the list), so that in the tunnel the lamps of the classes 4 and 8
  // come up to their ceilings (the oracle's amounts 0.611 and 0.559 at the attract's tick 5602, the demo's tick 1000) and the cars that have lit lamps have their level at 255; without the class every ceiling was the first row's, 0.
  const std::array<std::int8_t, 11> classes{2, 6, 4, 0, 8, 2, 4, 6, 0, 8, -1};
  CHECK(a.indices == classes);
  CHECK(std::fabs(a.amountOfCar6 - 0.611f) < 0.0005f && std::fabs(a.amountOfCar9 - 0.559f) < 0.0005f);
  CHECK(a.litLevels == (std::array<std::int32_t, 4>{255, 255, 255, 255}));

  // The demo is heard (K8 A2; D698 and D1091 were its silence): its listener (0x2169E0's silent branch) and the camera's notice bytes reach the cars' sound, which starts voices, and the blocks are loud. Every start
  // finds its sample and the adapter handles every event.
  const host::IgnoredCommands ignored = sound.ignored();
  const host::SoundAdapterCounts unhandled = sound.unhandled();
  std::printf("host_demo_race: %u sound starts, %u of %u blocks loud, mixer ignored %llu, audio hash %016llx\n", a.soundStarts, a.loudBlocks, a.ticks, static_cast<unsigned long long>(ignored.total()),
              static_cast<unsigned long long>(sound.hash()));
  CHECK(a.soundStarts > 0 && (test::kSanitized ? a.loudBlocks > 0 : a.loudBlocks > a.ticks / 2));
  CHECK(ignored.total() == 0);
  CHECK(unhandled.badVoice == 0 && unhandled.badHalf == 0 && unhandled.badStream == 0 && unhandled.startWithoutFields == 0);

  // Its music (docs/status/k8/playtest-2.md 1; 0x218FA8, demo_sound_stage.h): the title's demo starts the selector's track, `0x2A1118(trackChoice + 6, 1)`, paused, and tells it to go, with the set-up's events on the first tick. The first demo's
  // ramp word is 5 (demo-selector.md 1), so stream 11, archive entry 10: the oracle's music id (0x3343D0) is 11 in its snapshots of this demo (full-demo-4602, 5602 and 11602). The fade out starts after the clock passes
  // 7,079 (the tick index 7,079) and at its counter's 10 (110 ticks later) the music stops (0x219070). Nothing is ignored: the host read the stream from the disc (`soundWantsOf`), and the mixer played it.
  std::printf("host_demo_race: music entry %u started at tick %lld (running %d), go at %lld, %u starts, %u stops, the last at %lld\n", a.musicEntry, static_cast<long long>(a.musicStartTick),
              a.musicStartedRunning ? 1 : 0, static_cast<long long>(a.musicRunTick), a.musicStarts, a.musicStops, static_cast<long long>(a.musicStopTick));
  CHECK(a.musicStarts == 1 && a.musicStartTick == 0 && a.musicEntry == 10 && !a.musicStartedRunning && a.musicRunTick == 0);
  if (!test::kSanitized) CHECK(a.musicStops == 1 && a.musicStopTick == 7079 + 110);
  CHECK(sound.summary().find("a stream playing in 0 blocks") == std::string::npos);
  CHECK(sim::demoMusicId(prepared.value.source.start().config) == 11);
  std::printf("host_demo_race: stream bytes held in memory %zu\n", sound.heldStreamBytes());
  CHECK(sound.heldStreamBytes() < 4 * 1024 * 1024);   // the race's sound holds no whole music entry: the stream is read from the disc in pieces as it plays

  // Starting it over (the restart each entry makes, with the sound started over as the screen does it): the same ticks, bit for bit, and the renderer is told it is a cut (the scene-cut count is larger).
  const view::CutGeneration firstCut = session.current().views[0].sceneCut;
  sound.restart();
  CHECK(session.restart().ok() && session.ticks() == 0);
  const Whole b = runWhole(session, sound, 300);   // the first 300 ticks are what the chains cover
  CHECK(b.ticks == 300 && !b.over && b.first.value() == a.first.value());
  CHECK(session.current().views[0].sceneCut > firstCut);

  // Start ends it at once, on the tick it is held, whatever the clock says.
  CHECK(session.restart().ok());
  CHECK(!session.stepDemo(inputAt(0), false).value);
  const auto pressed = session.stepDemo(inputAt(1), true);
  CHECK(pressed.ok() && pressed.value);

  // The flow's screen over the session: it runs, carries the flow's random stream into the race and back, says Next when the clock ends it and Menus when Start does, and starts the race over at its end (the
  // next entry begins at its first tick: the picture in front has no camera).
  CHECK(session.restart().ok());
  test::FixedDemo demoSource(session, plan, nullptr, &sound);
  host::DemoFlowScreen screen(demoSource);
  CHECK(screen.rendersSound());   // the flow keeps the screens' music off in the demo's ticks
  core::LibraryRandomStream random{0x1234};
  flow::ScreenContext context{random};
  const std::uint64_t soundTicks = sound.ticks();
  for (int t = 0; t < 600; ++t) CHECK(screen.step({}, context) == flow::ScreenStatus::Running);   // long enough for the engines to sound
  CHECK(session.ticks() == 600 && sound.ticks() == soundTicks + 600);   // the screen renders a block each tick
  CHECK(random.state == session.state().libraryRandom);
  CHECK(screen.step({true}, context) == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Menus);
  CHECK(session.ticks() == 0 && !view::isPosed(session.current().views[0].camera));
  {   // Start started the demo's sound over: no voice sounds and the read-back is a fresh sound's; a block rendered with nothing asked starts no voice (only the reverb's tail is left in it)
    const host::SoundReadBack fresh{};
    CHECK(sound.report().voices == fresh.report.voices);
    sound.step(sim::Events{});
    bool anyKeyed = false;
    for (std::size_t v = 0; v < 45; ++v) anyKeyed = anyKeyed || sound.report().voices[v] != 0;   // (the stream voices 45 to 47 always say on)
    CHECK(!anyKeyed);
    sound.restart();
  }
  for (std::uint32_t t = 0; t < kDemoTicks - 1; ++t) CHECK(screen.step({}, context) == flow::ScreenStatus::Running);
  CHECK(screen.step({}, context) == flow::ScreenStatus::Done && screen.exit() == flow::ScreenExit::Next);
  CHECK(random.state != 0x1234);   // the demo drew from the stream (its camera switched cars five times, the cars' effects drew), and the stream is the flow's afterwards

  // A race that cannot start over: the restart says why and keeps it as the cause of every later tick (not "the race is not the demo"), and the screen over it ends its turn at once, as `Next`, on every entry,
  // and says so once.
  {
    const host::RaceStart start = host::demoRaceStart(plan);
    auto loaded = host::loadRace(disc, start, 0, options.threads, clock, {.flow = false, .soundAssets = false});
    CHECK(loaded.ok());
    if (!loaded.ok()) return 1;
    const auto appearance = host::carAppearance(loaded.value.entries);
    CHECK(appearance.ok());
    sim::SimData* const data = loaded.value.data.get();
    // The load made the cars' engines from the line-up (K4 I3): a block of banks for the ten computer cars, and the wants name the bank of each block's first group.
    CHECK(!data->sound.engineBanks.empty());
    const host::SoundWants wants = host::soundWantsOf(data->sound);
    for (const sim::EngineBank& engine : data->sound.engineBanks) {
      const std::uint32_t bank = data->sound.groups[static_cast<std::size_t>(engine.firstGroup)].sample.bank;
      CHECK(bank != 0 && std::find(wants.banks.begin(), wants.banks.end(), bank) != wants.banks.end());
    }
    auto broken = host::RaceSession::start({start.config, start.seed, host::demoPadSetups(), appearance.value, 1, 0}, std::move(loaded.value.data), std::move(loaded.value.view));
    CHECK(broken.ok());
    if (!broken.ok()) return 1;
    data->course.nodes.clear();   // the set-up of the next start refuses a course with no nodes
    const core::Status again = broken.value->restart();
    CHECK(!again.ok() && again.error.find("no nodes") != std::string::npos);
    const auto next = broken.value->stepDemo(inputAt(0), false);
    CHECK(!next.ok() && next.error.find("no nodes") != std::string::npos && next.error.find("not the demo") == std::string::npos);
    test::FixedDemo brokenSource(*broken.value, plan);
    host::DemoFlowScreen skipped(brokenSource);
    core::LibraryRandomStream stream{1};
    flow::ScreenContext context{stream};
    CHECK(skipped.step({}, context) == flow::ScreenStatus::Done && skipped.exit() == flow::ScreenExit::Next && broken.value->ticks() == 0);
    CHECK(skipped.step({}, context) == flow::ScreenStatus::Done && skipped.exit() == flow::ScreenExit::Next);
  }
  return g_failures == 0 ? 0 : 1;
}

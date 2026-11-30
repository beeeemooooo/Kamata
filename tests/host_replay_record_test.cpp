// The recorder of a race played by hand (src/host/replay_recorder.h, docs/behaviour/host-race.md 4d; V3): the race loop over fakes with a scripted player (a gamepad's analog report for a while, then the
// keyboard's digital one, pressures and sticks that move every tick), recording the samples each tick consumed and giving the controller's motors a fake sink; the file it writes is then run
// headless, and its replay hash must be the live run's. It needs the user's disc for the race (skipped, never passed, without KAMATA_DISC_CHD or KAMATA_DISC_FOLDER: exit code 77). No window, no device.
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

#include "check.h"
#include "host/default_race.h"
#include "host/file_bytes.h"
#include "host/headless_run.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/race_loop.h"
#include "host/replay_input.h"
#include "host/tick_observers.h"
#include "render/present/plan/pacer.h"

int g_failures = 0;

using namespace kamata;

namespace {

// One picture to a tick on a clock the pacer advances itself.
class OnePicturePacer final : public render::FramePacer {
 public:
  render::FrameTiming beginFrame() override {
    const render::PacerStep step = render::advancePacer(pacing_, state_, clock_.now());
    state_ = step.next;
    clock_.advance(pacing_.framePeriod);
    return step.timing;
  }
  void endFrame() override {}

 private:
  render::Pacing pacing_ = render::fixedPacing(1);
  core::CounterClock clock_;
  render::PacerState state_;
};

class NullSink final : public host::FrameSink {
 public:
  core::Outcome<std::uint64_t> draw(const render::CommandStream*, host::SceneId) override { return core::Outcome<std::uint64_t>::success(++draws); }
  core::Outcome<std::uint64_t> drawScreen(const host::ScreenPicture&, bool) override { return core::Outcome<std::uint64_t>::success(++draws); }
  const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const override { return times_; }
  std::uint64_t draws = 0;

 private:
  std::array<std::int64_t, render::kLoggedPassCount> times_{};
};

class NullLog final : public host::FrameLogger {
 public:
  void submitted(const render::FrameLogRecord&, std::uint64_t) override {}
};

// The player: a gamepad for the first 300 samples, then the keyboard; the throttle, the brake, the stick and the buttons move with the sample's number so that no two ticks are alike.
class ScriptedPlayer final : public host::LoopHost {
 public:
  bool pump(std::uint64_t, bool) override { return true; }
  core::Outcome<host::SizeFollow> follow() override { return core::Outcome<host::SizeFollow>::success({}); }
  void idle() override {}
  host::ControlState controls() override {
    const unsigned n = samples++;
    host::ControlState c;
    c.gamepad = n < 300;
    c.throttle = static_cast<std::uint8_t>((n * 7) % 256);
    c.brake = static_cast<std::uint8_t>(n % 97 == 0 ? 255 : 0);
    c.stickX = static_cast<std::uint8_t>((n * 13) % 256);
    c.stickY = static_cast<std::uint8_t>((n * 5) % 256);
    c.left = n % 11 < 3;
    c.right = n % 11 > 8;
    c.up = c.throttle > 200;
    c.l1 = n % 31 == 0;
    c.r1 = n % 37 == 0;
    c.triangle = n % 53 == 0;   // the view button reaches the pad (the game's camera toggle, pads.md 4.6), so the recording holds its presses and its replay toggles the camera as the race did
    c.lookBack = n % 59 == 0;
    return c;
  }
  unsigned samples = 0;
};

class FakeMotors final : public host::RumbleSink {
 public:
  void set(const host::RumbleLevels& levels) override {
    ++calls;
    last = levels;
  }
  unsigned calls = 0;
  host::RumbleLevels last{1, 1};
};

constexpr std::uint64_t kTicks = 800;   // past the flyover's 720: the start block's countdown record is recorded and checked on replay

}  // namespace

int main() {
  host::RaceOptions options;
  options.threads = 8;   // the default options are a race played by hand: the vibration is on in its setups
  if (host::discPath(options).empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  const core::CounterClock clock;
  auto prepared = host::prepareRace(options, host::discPath(options), clock);
  CHECK(prepared.ok());
  if (!prepared.ok()) return 1;
  FakeMotors motors;
  host::RaceStage race(std::move(prepared.value), &motors, true);   // records and drives the motors
  CHECK(race.source().setups()[0].vibrationOff == 0);

  OnePicturePacer pacer;
  NullSink sink;
  ScriptedPlayer player;
  NullLog log;
  const host::RaceLoop loop{.race = &race,
                            .pacer = pacer,
                            .sink = sink,
                            .host = player,
                            .log = log,
                            .clock = clock,
                            .limit = kTicks,
                            .playedByHand = true};
  const auto live = host::runRaceLoop(loop);
  CHECK(live.ok());
  if (!live.ok()) return 1;
  CHECK(live.value.verdict.refusal.empty());
  if (!live.value.verdict.refusal.empty()) std::printf("the simulation refused a tick: %s\n", live.value.verdict.refusal.c_str());
  CHECK(live.value.ticks == kTicks && race.recordedTicks() == kTicks && player.samples == kTicks);
  CHECK(motors.calls == kTicks + 1 && motors.last == host::RumbleLevels{});   // after every tick, and none when the loop ended

  // The file the recorder writes, read back: the header says how the race started, the countdown's record is the computed one, and the samples are the player's.
  const auto bytes = race.recording();
  CHECK(bytes.ok());
  if (!bytes.ok()) return 1;
  const std::filesystem::path path = std::filesystem::temp_directory_path() / "kamata_host_replay_record_test.krpl";
  const core::Status written = host::writeFileBytes(path.string(), bytes.value);
  CHECK(written.ok());
  const auto opened = host::openPadDriverReplay(bytes.value);
  CHECK(opened.ok());
  if (!written.ok() || !opened.ok()) return 1;
  CHECK(opened.value.replay.tickCount() == kTicks && opened.value.start.introTicks == 721);
  CHECK(opened.value.start.config.libraryRandom == race.session().libraryRandomAtStart() && opened.value.setups[0].vibrationOff == 0);
  const auto first = host::tickInputOf(opened.value, 0), later = host::tickInputOf(opened.value, 400);
  CHECK(first.ok() && later.ok() && first.value.pads[0].type == 2 && later.value.pads[0].type == 0);   // the gamepad's report, then the keyboard's

  // V3: the file, run headless, reaches the live run's replay hash.
  host::RaceOptions replayed;
  replayed.threads = 8;
  replayed.replay = path.string();
  replayed.headless = true;
  auto again = host::prepareRace(replayed, host::discPath(replayed), clock);
  CHECK(again.ok());
  if (!again.ok()) return 1;
  const auto report = host::runHeadless(*again.value.session, *again.value.frames, again.value.source, kTicks, clock, again.value.sound.get());
  CHECK(report.ok());
  if (!report.ok()) return 1;
  std::printf("live replay hash %016llx, replayed %016llx (%llu ticks)\n", static_cast<unsigned long long>(live.value.replay.value()), static_cast<unsigned long long>(report.value.replayHash),
              static_cast<unsigned long long>(report.value.ticks));
  CHECK(report.value.ticks == kTicks && report.value.refusal.empty() && report.value.replayHash == live.value.replay.value());
  std::filesystem::remove(path);

  // A race whose library random state the screens carried in (what the hand-over does for a race with no sound tables): the recording says the state the race began from, not the set-up's, and
  // the file replays to the same hash.
  auto carried = host::prepareRace(options, host::discPath(options), clock);
  CHECK(carried.ok());
  if (!carried.ok()) return 1;
  constexpr std::uint32_t kCarried = 777;
  host::RaceStage carriedRace(std::move(carried.value), nullptr, true);
  CHECK(carriedRace.session().carryLibraryRandom(kCarried).ok() && carriedRace.session().libraryRandomAtStart() == kCarried);
  OnePicturePacer carriedPacer;
  ScriptedPlayer carriedPlayer;
  const host::RaceLoop carriedLoop{.race = &carriedRace, .pacer = carriedPacer, .sink = sink, .host = carriedPlayer,
                                   .log = log, .clock = clock, .limit = 60, .playedByHand = true};
  const auto carriedRun = host::runRaceLoop(carriedLoop);
  CHECK(carriedRun.ok());
  const auto carriedBytes = carriedRace.recording();
  CHECK(carriedBytes.ok());
  if (!carriedRun.ok() || !carriedBytes.ok()) return 1;
  const auto carriedFile = host::openPadDriverReplay(carriedBytes.value);
  CHECK(carriedFile.ok() && carriedFile.value.start.config.libraryRandom == kCarried);
  const std::filesystem::path carriedPath = std::filesystem::temp_directory_path() / "kamata_host_replay_record_carried.krpl";
  CHECK(host::writeFileBytes(carriedPath.string(), carriedBytes.value).ok());
  host::RaceOptions carriedReplay;
  carriedReplay.threads = 8;
  carriedReplay.replay = carriedPath.string();
  carriedReplay.headless = true;
  auto carriedAgain = host::prepareRace(carriedReplay, host::discPath(carriedReplay), clock);
  CHECK(carriedAgain.ok());
  if (!carriedAgain.ok()) return 1;
  const auto carriedReport = host::runHeadless(*carriedAgain.value.session, *carriedAgain.value.frames, carriedAgain.value.source, 60, clock, carriedAgain.value.sound.get());
  CHECK(carriedReport.ok() && carriedReport.value.replayHash == carriedRun.value.replay.value());
  std::filesystem::remove(carriedPath);
  return g_failures == 0 ? 0 : 1;
}

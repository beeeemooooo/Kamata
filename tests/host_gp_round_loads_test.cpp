// Every course a Grand Prix loads, one after another, as the player's races load them in a run (playtest 3, docs/status/k8/playtest-3-loading.md): the races of every class and round the runner's tables give
// (`0x305368` the course, `0x3053D8` the time of day, `0x305518` the laps, read from the disc's executable), then classes 1 to 3 on every course and variant the course order of a career past the fifth milestone
// can draw (row 6, as the owner's career), then the other runners' races (the Duel's five opponents, the Time Attack forward and reverse and the Free Run on every course group, the 99 Trial, Pac-Man: 91 races in
// all), each made by `raceStartOfMenus` at difficulty 1 (the presets') with a music track of its own, loaded by the real `PlayerStage` (`load`, the wait's `poll`, `finish`) and
// put on a real device through the player's recorder (`live::RecorderSceneGpu`: the scene and the HUD's sheets), then stepped and drawn. What it checks, for every race after the first:
//   - the load and the swap succeed (playtest 2 A was the HUD's sheets; playtest 3 found course 14's props) but for the one race the game's data cannot make (D1981), which is refused with its cause;
//   - the race in place is the one chosen (its mode, course, time of day, class and round for a Grand Prix, direction, laps and track) and has its sound;
//   - 120 ticks step with idle pads, and a frame every 30 ticks is built and recorded on the GPU with no refusal (the scene, the HUD's sheets and maps, the pipelines).
// Skipped (77) without the disc or without an adapter.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "career/record.h"
#include "check.h"
#include "core/clock.h"
#include "core/race_mode.h"
#include "host/live/recorder_scene_gpu.h"
#include "host/loading_constants.h"
#include "host/menu_race_start.h"
#include "host/player_stage.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "load/disc_game.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

int g_failures = 0;

using namespace kamata;

namespace {

// A car table whose every row is class 0 variant 0 (the race the tests stored their figures with).
const kamata::host::MenuCarRows kNoCars{};

constexpr std::uint32_t kCourseByRound = 0x305368, kTimeByRound = 0x3053D8, kLapsByClass = 0x305518;   // the runner's tables (`0x2824B0` state 3)
constexpr std::uint32_t kClasses = 6, kRounds = 4, kLateRow = 6;   // row 6: classes 1 to 3 of a career past the fifth milestone
constexpr std::uint32_t kNoRow = 0xFF;
constexpr std::uint32_t kDuelCourses = 0x305530;   // the Duel's course of each opponent: the group and the course within it (`0x27FEC8`)
constexpr std::uint32_t kCourseVariants = 0x30527A, kCourseRecordBytes = 0x24;   // the course records: the count of variants (times of day) the shuffle draws from, then the list
// The one race the game's data cannot make (register D1981): archive entry 143, the class table of difficulty 1, class 5 (MAXIMUM) and course group 4 (its round 3), holds malformed records 11 and 12, which
// computer cars 11 and 12 read (13 computer cars take records 0 to 12). The load refuses it, naming the table; the test holds it to that refusal.
constexpr std::uint32_t kMalformedClass = 5, kMalformedGroup = 4;
constexpr const char* kMalformedRefusal = "the class table (archive entry 143): class 11: a specification has 0 gears";
constexpr std::uint32_t kWidth = 320, kHeight = 224;
constexpr std::uint64_t kTicks = 120, kFrameEvery = 30;
constexpr std::int32_t kTracks = 10;   // the tracks of a new record's music list (`list_unlock_level` 10)

struct Planned {
  host::MenuRaceChoice choice;
  std::uint32_t row = 0;              // the runner's table row (the Grand Prix's), `kNoRow` for another mode
  std::optional<std::uint32_t> laps;  // the race's laps when they are not the choice's (the Free Run writes none)
};

// The Grand Prix's races in the runner's order: each class's rounds on its own row, then classes 1 to 3 on row 6.
core::Outcome<std::vector<Planned>> grandPrixRaces(const std::string& disc) {
  using Result = core::Outcome<std::vector<Planned>>;
  auto game = load::DiscGame::open(disc);
  if (!game.ok()) return Result::failure(game.error);
  assets::ImageReader read(game.value->image());
  std::vector<Planned> out;
  const auto add = [&](std::uint32_t classId, std::uint32_t row) {
    for (std::uint32_t round = 0; round < kRounds; ++round) {
      const std::uint32_t at = row * 0x10 + round * 4;
      Planned p;
      p.row = row;
      p.choice.course = read.u32(kCourseByRound + at);
      p.choice.timeOfDay = read.u32(kTimeByRound + at);
      p.choice.classId = classId;
      p.choice.round = round;
      p.choice.laps = read.u32(kLapsByClass + classId * 4);
      p.choice.reverse = classId == 3 ? 1 : 0;
      p.choice.track = static_cast<std::int32_t>(out.size()) % (kTracks + 1) - 1;   // -1 (ALL: no track) and the ten tracks in turn
      out.push_back(p);
    }
  };
  for (std::uint32_t c = 0; c < kClasses; ++c) add(c, c);
  // Row 6 is the course order `0x265A20` draws for each career (select_class_round's `shuffleCourses`): four of courses 0 to 5, each with one of its variants (the course record's count at `0x30527A` and list at
  // `0x30527B`; course 5 always its first). Every pair it can draw, for each of the classes that take row 6.
  for (std::uint32_t c = 1; c <= 3; ++c) {
    for (std::uint32_t course = 0; course < 6; ++course) {
      const std::uint32_t count = read.u8(kCourseVariants + course * kCourseRecordBytes);
      const std::uint32_t variants = (course != 5 && count != 0) ? count : 1;
      for (std::uint32_t v = 0; v < variants; ++v) {
        Planned p;
        p.row = kLateRow;
        p.choice.course = course;
        p.choice.timeOfDay = read.u8(kCourseVariants + 1 + v + course * kCourseRecordBytes);
        p.choice.classId = c;
        p.choice.round = static_cast<std::uint32_t>(out.size()) % kRounds;
        p.choice.laps = read.u32(kLapsByClass + c * 4);
        p.choice.reverse = c == 3 ? 1 : 0;
        p.choice.track = static_cast<std::int32_t>(out.size()) % (kTracks + 1) - 1;
        out.push_back(p);
      }
    }
  }
  // The other runners' races (playtest 3: routed by the mode word): the Duel's five opponents on their courses (`0x305530`: two words an opponent), the Time Attack forward and reverse and the Free Run on every course
  // group's first variant, the 99 Trial and Pac-Man on their own.
  const auto other = [&](std::uint32_t mode, std::uint32_t course, std::uint32_t timeOfDay, std::uint32_t classId, std::uint32_t laps, std::uint32_t reverse, std::uint32_t expectedLaps) {
    Planned p;
    p.row = kNoRow;
    p.choice.mode = mode;
    p.choice.course = course;
    p.choice.timeOfDay = timeOfDay;
    p.choice.classId = classId;
    p.choice.laps = laps;
    p.choice.reverse = reverse;
    p.choice.track = static_cast<std::int32_t>(out.size()) % (kTracks + 1) - 1;
    p.laps = expectedLaps;
    out.push_back(p);
  };
  for (std::uint32_t opponent = 0; opponent < 5; ++opponent) other(1, read.u32(kDuelCourses + opponent * 8), read.u32(kDuelCourses + opponent * 8 + 4), opponent, 3, 0, 3);
  for (std::uint32_t course = 0; course < 7; ++course) {
    const std::uint32_t firstVariant = read.u8(kCourseVariants + 1 + course * kCourseRecordBytes);
    other(2, course, firstVariant, 0, 3, 0, 3);
    other(2, course, firstVariant, 0, 3, 1, 3);
    other(3, course, firstVariant, 0, 0, 0, 3);   // the Free Run writes no laps: its recording's 3
  }
  other(4, 0, 0, 4, 99, 0, 99);
  other(5, 2, 0, 4, 3, 0, 3);
  if (const core::Status status = read.status(); !status.ok()) return Result::failure(status.error);
  return Result::success(std::move(out));
}

std::string describe(const Planned& p) { return host::describeMenuRace(p.choice) + " (row " + std::to_string(p.row) + ")"; }

// The race in place is the one `p` names.
bool isChosen(host::RaceStage& stage, const Planned& p) {
  const host::RaceStart& s = stage.source().start();
  const bool grandPrix = p.choice.mode == 0;
  return core::word(s.config.mode) == static_cast<std::int32_t>(p.choice.mode) && s.selection.group == static_cast<std::int32_t>(p.choice.course) &&
         s.selection.courseSub == static_cast<std::int32_t>(p.choice.timeOfDay) && s.selection.reverse == (p.choice.reverse != 0) &&
         (!grandPrix || (s.selection.menuClass == static_cast<std::int32_t>(p.choice.classId) && s.selection.menuRound == static_cast<std::int32_t>(p.choice.round))) &&
         s.config.lapThreshold == static_cast<std::int32_t>(p.laps.value_or(p.choice.laps)) && s.config.trackChoice == p.choice.track;
}

// `kTicks` ticks of the race in place with idle pads, a frame every `kFrameEvery` built and recorded on the device. Says what failed first, or "".
std::string runRace(rhi::Device& device, render::FrameRecorder& recorder, rhi::Texture& target, host::RaceStage& stage) {
  for (std::uint64_t t = 0; t < kTicks; ++t) {
    const host::TickResult r = stage.tick(std::nullopt, std::nullopt);
    if (r.kind == host::TickKind::Refused) return "tick " + std::to_string(t) + " refused: " + r.message;
    if (t % kFrameEvery != kFrameEvery - 1) continue;
    const auto built = stage.frames().build(stage.session().previous(), stage.session().current(), 1.0f);
    if (!built.ok()) return "tick " + std::to_string(t) + ": the frame: " + built.error;
    if (built.value == nullptr) continue;
    const auto fence = recorder.record(*built.value, target, rhi::UseCopySrc);
    if (!fence.ok()) return "tick " + std::to_string(t) + ": the GPU refused the frame: " + fence.error;
    device.flush();
  }
  return {};
}

int run(rhi::Device& device, const std::string& disc) {
  const auto races = grandPrixRaces(disc);
  CHECK(races.ok());
  if (!races.ok()) {
    std::printf("the Grand Prix's tables: %s\n", races.error.c_str());
    return 1;
  }
  host::RaceOptions options;
  options.threads = 8;
  options.width = kWidth;
  options.height = kHeight;
  const core::CounterClock clock;
  career::Record record;
  record.difficulty = 1;
  const auto startOf = [&](const Planned& p) { return host::raceStartOfMenus(p.choice, record, kNoCars); };

  auto firstStart = startOf(races.value.front());
  CHECK(firstStart.ok());
  if (!firstStart.ok()) return 1;
  auto first = host::prepareRaceOf(firstStart.value, host::Vibration::Off, options, disc, clock);
  CHECK(first.ok());
  if (!first.ok()) {
    std::printf("the first race: %s\n", first.error.c_str());
    return 1;
  }
  render::FrameRecorder recorder(device, first.value.frames->scene(), first.value.frames->hudArt().sheets, kWidth, kHeight, clock, render::deterministicAa());
  host::live::RecorderSceneGpu gpu(device, recorder, &first.value.frames->hudArt(), nullptr);   // (no texture compression)
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = kWidth;
  desc.h = kHeight;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.name = "gp round loads target";
  const std::shared_ptr<rhi::Texture> target = device.createTexture(desc);
  host::MusicWord music;
  host::PlayerStage stage(std::make_unique<host::RaceStage>(std::move(first.value), nullptr, false), music, options, disc, host::Vibration::Off, nullptr, nullptr, host::RaceRecordings{}, clock, gpu, false);

  unsigned loaded = 0, refusedAsExpected = 0;
  for (std::size_t i = 0; i < races.value.size(); ++i) {
    const Planned& p = races.value[i];
    if (i > 0) {
      const auto start = startOf(p);
      CHECK(start.ok());
      if (!start.ok()) {
        std::printf("race %zu, %s: no start: %s\n", i, describe(p).c_str(), start.error.c_str());
        continue;
      }
      stage.load(start.value);
      for (std::uint32_t tick = 0; tick < host::kPlayerWaitTicks; ++tick) stage.poll();   // the wait's ticks: the scene's copies in slices
      const core::Status swapped = stage.finish();
      if (p.choice.mode == 0 && p.choice.classId == kMalformedClass && p.choice.course == kMalformedGroup && record.difficulty == 1) {   // the game's malformed table (D1981): refused, the race in place kept
        const bool refused = !swapped.ok() && swapped.error.find(kMalformedRefusal) != std::string::npos;
        CHECK(refused);
        ++refusedAsExpected;
        std::printf("race %zu, %s: %s\n", i, describe(p).c_str(), refused ? ("refused as expected (D1981): " + swapped.error).c_str() : "NOT REFUSED AS EXPECTED");
        continue;
      }
      CHECK(swapped.ok());
      if (!swapped.ok()) {
        std::printf("race %zu, %s: the load failed: %s\n", i, describe(p).c_str(), swapped.error.c_str());
        continue;
      }
      ++loaded;
    }
    const bool chosen = isChosen(stage.stage(), p);
    CHECK(chosen);
    CHECK(stage.stage().sound() != nullptr);
    const std::string failed = runRace(device, recorder, *target, stage.stage());
    CHECK(failed.empty());
    std::printf("race %zu, %s: %s%s\n", i, describe(p).c_str(), chosen ? "" : "NOT THE RACE CHOSEN; ", failed.empty() ? "ran and drew" : failed.c_str());
  }
  CHECK(refusedAsExpected == 1);
  stage.close();
  device.flush();
  std::printf("host_gp_round_loads: %zu races, %u loaded after the first, %u refused as expected (D1981), %s on %s\n", races.value.size(), loaded, refusedAsExpected, g_failures == 0 ? "passed" : "FAILED",
              device.adapterName().c_str());
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main() {
  host::RaceOptions discOptions;
  const std::string disc = host::discPath(discOptions);
  if (disc.empty() || !std::filesystem::exists(disc)) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  rhi::DeviceOptions options;
  options.debug = true;
  // The retire queue frees an old scene's parked resources under a budget of wall time (0.5 ms a 1/60 s, spent in `begin`): a run frees a race's scene during the next race's minutes. This test swaps a race every
  // few seconds and records six frames a race, so with that budget the old scenes pile up (measured: about 650 parked objects a race, 200 freed, out of memory at the eleventh race). The budget is lifted here: the
  // test is about the loads and swaps, not the pacing of the frees.
  options.parkedMs = 1000.0;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    std::printf("no device: %s\n", e.what());
    return e.code == rhi::kUnsupportedAdapter ? 77 : 1;
  }
  try {
    return run(*device, disc);
  } catch (const rhi::Error& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
  }
}

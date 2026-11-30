#include "commands/cinematic_run_command.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "command.h"
#include "host/cinematic_plan.h"
#include "survey_options.h"
#include "ui/cinematic/cinematic_screen.h"

namespace kamata::tool {
namespace {

constexpr long long kFirstSetupTick = 360;  // the game's tick of the set-up's first case (measured by the study)

class ReadyStream : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  kamata::core::LibraryRandomStream& random() override { return stream; }
  kamata::core::LibraryRandomStream stream{1};   // the C library's initial seed: the state at the game's tick 366 (docs/behaviour/cinematic.md 4.4)
};

struct Range {
  long long first = -1, last = -1;
  void note(long long tick) {
    if (first < 0) first = tick;
    last = tick;
  }
};

float dot(const core::Vec4& a, const core::Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

}  // namespace

int runCinematicRun(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool cinematic-run <disc: CHD or folder> [--skip-at N] [--expect key=value]...\n";
  long long skipAt = -1;
  std::vector<std::string_view> rest;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--skip-at" && i + 1 < args.size()) {
      skipAt = std::atoll(std::string(args[++i]).c_str());
    } else {
      rest.push_back(args[i]);
    }
  }
  SurveyOptions options;
  if (!parseSurveyOptions(rest, usage, options)) return kExitError;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto planned = host::cinematicPlanOf(*game.value);
  if (!planned.ok()) { std::fprintf(stderr, "kamatatool: %s\n", planned.error.c_str()); return kExitError; }
  const ui::CinematicPlan& plan = planned.value;
  if (const auto checked = ui::checkCinematicPlan(plan); !checked.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", checked.error.c_str());
    return kExitError;
  }

  ui::CinematicScreen screen(plan);
  ReadyStream stream;
  std::map<int, Range> shotRange;
  Range cars, flash;
  long long particlesDrawn = 0, sceneTicks = 0, letterboxTicks = 0, endTick = -1, firstScript = -1, setupTicks = 0;
  float worstOrthonormal = 0.0f;
  long long skippedAt = -1;
  for (long long t = 0; t < 20000 && endTick < 0; ++t) {
    ui::CinematicInput input;
    input.start = skipAt >= 0 && kFirstSetupTick + t >= skipAt;
    input.fieldOffset = (t & 1) != 0 ? 0u : 8u;
    const view::CinematicFrame& f = screen.step(input, stream);
    const long long tick = kFirstSetupTick + t;
    if (f.phase == view::CinematicPhase::Setup) ++setupTicks;
    if (f.phase == view::CinematicPhase::Script) {
      if (firstScript < 0) firstScript = tick;
      if (f.shotKind != view::CinematicShot::None) shotRange[f.shot].note(tick);
      if (f.cars != 0) cars.note(tick);
      if (f.flashStrength != 0) flash.note(tick);
      if (f.scene) {
        ++sceneTicks;
        particlesDrawn += static_cast<long long>(f.particles.size());
        const auto& p = f.camera.pose;
        for (const float e : {dot(p.row[0], p.row[0]) - 1.0f, dot(p.row[1], p.row[1]) - 1.0f, dot(p.row[2], p.row[2]) - 1.0f, dot(p.row[0], p.row[1]), dot(p.row[1], p.row[2]), dot(p.row[0], p.row[2])}) {
          worstOrthonormal = std::max(worstOrthonormal, std::fabs(e));
        }
      }
      if (f.letterbox) ++letterboxTicks;
    }
    if (f.done()) {
      endTick = tick;
      if (skipAt >= 0) skippedAt = tick;
    }
  }

  std::map<std::string, std::string> figures;
  const auto put = [&](const std::string& key, long long value) { figures[key] = std::to_string(value); };
  put("setup_ticks", setupTicks);
  put("first_script_tick", firstScript);
  put("end_tick", endTick);
  put("title_start", endTick + 1);
  put("shot_2_start", shotRange[2].first);
  put("card_0_start", shotRange[6].first);
  put("first_car", cars.first);
  put("last_car", cars.last);
  put("card_3_first", shotRange[32].first);
  put("card_3_last", shotRange[32].last);
  put("shot_37_start", shotRange[37].first);
  put("shot_38_start", shotRange[38].first);
  put("card_4_start", shotRange[39].first);
  put("scene_ticks", sceneTicks);
  put("letterbox_ticks", letterboxTicks);
  put("flash_first", flash.first);
  put("flash_last", flash.last);
  put("rand_draws", static_cast<long long>(screen.machine().randomDraws()));
  put("particles_drawn", particlesDrawn);
  figures["worst_orthonormal_error_e6"] = std::to_string(static_cast<long long>(worstOrthonormal * 1e6f));
  std::printf("set-up ticks       %lld, the script from the game's tick %lld, its End step at %lld, the title from %lld\n", setupTicks, firstScript, endTick, endTick + 1);
  std::printf("3D ticks           %lld with the scene (the camera's rows), %lld with the bars\n", sceneTicks, letterboxTicks);
  std::printf("cars drawn         ticks %lld to %lld; flash ticks %lld to %lld\n", cars.first, cars.last, flash.first, flash.last);
  std::printf("camera poses       worst orthonormality error %.2e (the oracle comparison is cinematic_camera_lockstep, docs/behaviour/cinematic.md 5)\n", static_cast<double>(worstOrthonormal));
  std::printf("library rand       %llu draws by the particles of shots 13 and 36 and the rings of shot 37 (the stream from the C library's seed 1: cinematic_fx_lockstep checks it against the oracle); %lld particles drawn\n", static_cast<unsigned long long>(screen.machine().randomDraws()), particlesDrawn);
  if (skipAt >= 0) std::printf("skip               Start from the game's tick %lld ended the cinematic at %lld\n", skipAt, skippedAt);
  for (const auto& [shot, range] : shotRange) std::printf("shot %2d            ticks %lld to %lld\n", shot, range.first, range.last);

  return options.expectations.check([&](const std::string& key) {
    const auto it = figures.find(key);
    return it == figures.end() ? std::string() : it->second;
  }, kExitOk);
}

}  // namespace kamata::tool

#include "commands/logo_run_command.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/logo_file.h"
#include "assets/logo_words.h"
#include "command.h"
#include "survey_options.h"
#include "ui/logo/logo_screen.h"

namespace kamata::tool {
namespace {

// The screen's tick on which the game's set-up runs is the attract loop's tick 31 (docs/behaviour/logo-screen.md 8): the screen's own ticks are counted from its load step.
constexpr int kSetUpScreenTick = 4, kSetUpAttractTick = 31;
constexpr int kFieldsAfterTick = 3;   // the oracle's field of a tick's picture (measured)

std::string figureOf(const std::map<std::string, std::string>& figures, const std::string& key) {
  const auto it = figures.find(key);
  return it == figures.end() ? std::string() : it->second;
}

}  // namespace

int runLogoRun(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool logo-run <disc: CHD or folder> [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  const auto logo = assets::loadLogoFile(*game.value);
  if (!logo.ok()) { std::fprintf(stderr, "kamatatool: %s\n", logo.error.c_str()); return kExitError; }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto words = assets::readLogoWords(image.value, game.value->release());
  if (!words.ok()) { std::fprintf(stderr, "kamatatool: %s\n", words.error.c_str()); return kExitError; }

  ui::LogoConstants constants;
  constants.anchorY = words.value.anchorY;
  constants.expansion = words.value.expansion;
  constants.partStartAngle = words.value.partStartAngle;
  constants.partSweepAngle = words.value.partSweepAngle;
  constants.letterX = words.value.letterX;
  constants.letterY = words.value.letterY;
  std::vector<ui::LogoDot> dots;
  for (const assets::LogoPoint& point : logo.value.points) dots.push_back({point.x, point.y, point.intensity, point.group});

  std::map<std::string, std::string> figures;
  const auto put = [&](const std::string& key, long long value) { figures[key] = std::to_string(value); };
  put("dots", static_cast<long long>(dots.size()));
  put("letter_x_0", constants.letterX[0]);
  put("letter_x_4", constants.letterX[4]);
  put("letter_y", constants.letterY);

  ui::LogoScreen screen(dots, constants);
  std::array<long long, 5> phase{};
  std::array<long long, view::kLogoGroups> onset{};
  onset.fill(-1);
  long long firstDone = -1, maxStreaks = 0, setUpLoad = -1;
  std::vector<std::uint32_t> fadeLevel;   // the white level "PRODUCED BY" leaves, by attract tick
  std::vector<long long> fadeTick;
  float xMin = 1e9f, xMax = -1e9f, yMin = 1e9f, yMax = -1e9f;
  for (int n = 0; n < 5 + 141 + 122 + 62 + 3; ++n) {
    const view::LogoFrame frame = screen.step({});
    const long long attract = n - kSetUpScreenTick + kSetUpAttractTick;
    ++phase[static_cast<std::size_t>(frame.phase)];
    if (frame.loadNext && setUpLoad < 0) setUpLoad = attract;
    if (frame.done && firstDone < 0) firstDone = attract;
    maxStreaks = std::max<long long>(maxStreaks, static_cast<long long>(frame.streaks.size()));
    for (const view::LogoStreak& s : frame.streaks) {
      if (onset[s.group] < 0) onset[s.group] = attract;
    }
    if (frame.phase == view::LogoPhase::Settled && frame.tick == 146) {
      for (const view::LogoDotPoint& p : frame.dots) {
        xMin = std::min(xMin, p.x), xMax = std::max(xMax, p.x), yMin = std::min(yMin, p.y), yMax = std::max(yMax, p.y);
      }
    }
    if (frame.phase == view::LogoPhase::FadeOut && frame.produced) {
      const std::uint32_t alpha = frame.producedSprite.colour >> 24;
      fadeTick.push_back(attract);
      fadeLevel.push_back((alpha * 255u + 64u) / 128u);
    }
  }
  put("phase_waiting", phase[0]);
  put("phase_build_up", phase[1]);
  put("phase_settled", phase[2]);
  put("phase_fade_out", phase[3]);
  put("phase_ending", phase[4]);
  put("load_next_tick", setUpLoad);
  put("done_tick", firstDone);
  put("max_streaks", maxStreaks);
  for (std::size_t g = 0; g < onset.size(); ++g) put("onset_group_" + std::to_string(g), onset[g]);
  put("dots_x_min", static_cast<long long>(std::floor(xMin)));
  put("dots_x_max", static_cast<long long>(std::floor(xMax)));
  put("dots_y_min", static_cast<long long>(std::floor(yMin)));
  put("dots_y_max", static_cast<long long>(std::floor(yMax)));
  for (std::size_t i = 0; i < fadeTick.size(); ++i) put("fade_level_field_" + std::to_string(fadeTick[i] + kFieldsAfterTick), fadeLevel[i]);
  for (const auto& [key, value] : figures) {
    if (key.rfind("fade_level_field_", 0) != 0) std::printf("%-18s %s\n", key.c_str(), value.c_str());
  }
  std::printf("fade levels by oracle field:");
  for (std::size_t i = 0; i < fadeTick.size(); i += 6) std::printf(" %lld:%u", fadeTick[i] + kFieldsAfterTick, fadeLevel[i]);
  std::printf("\n");
  return options.expectations.check([&](const std::string& key) { return figureOf(figures, key); }, kExitOk);
}

}  // namespace kamata::tool

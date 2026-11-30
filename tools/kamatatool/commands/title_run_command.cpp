#include "commands/title_run_command.h"

#include <cmath>
#include <cstdio>
#include <map>
#include <string>

#include "assets/game_files.h"
#include "assets/title_art.h"
#include "assets/title_words.h"
#include "command.h"
#include "host/title_constants.h"
#include "survey_options.h"
#include "ui/title/title_look.h"
#include "ui/title/title_screen.h"

namespace kamata::tool {
namespace {

constexpr int kFirstAttractRecord = 3517;   // the attract loop's record of the title's first call (measured)

std::string figureOf(const std::map<std::string, std::string>& figures, const std::string& key) {
  const auto it = figures.find(key);
  return it == figures.end() ? std::string() : it->second;
}

}  // namespace

int runTitleRun(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool title-run <disc: CHD or folder> [--expect key=value]...\n";
  SurveyOptions options;
  if (!parseSurveyOptions(args, usage, options)) return kExitError;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) { std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str()); return kExitError; }
  auto bytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  if (!bytes.ok()) { std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str()); return kExitError; }
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) { std::fprintf(stderr, "kamatatool: %s\n", image.error.c_str()); return kExitError; }
  const auto words = assets::readTitleWords(image.value, game.value->release());
  if (!words.ok()) { std::fprintf(stderr, "kamatatool: %s\n", words.error.c_str()); return kExitError; }

  const ui::TitleConstants constants = host::titleConstantsOf(words.value);

  std::map<std::string, std::string> figures;
  const auto put = [&](const std::string& key, long long value) { figures[key] = std::to_string(value); };
  // The pictures of the executable's run (docs/behaviour/title-screen.md 3a): how many, how many of them indexed, and each one's size.
  const auto art = assets::readTitleArt(image.value, game.value->release());
  if (!art.ok()) { std::fprintf(stderr, "kamatatool: %s\n", art.error.c_str()); return kExitError; }
  put("art_pictures", static_cast<long long>(art.value.pictures.size()));
  long long indexed = 0;
  for (std::size_t i = 0; i < art.value.pictures.size(); ++i) {
    const assets::RunPicture& picture = art.value.pictures[i];
    indexed += picture.texture.indexed ? 1 : 0;
    figures["art_" + std::to_string(i) + "_size"] = std::to_string(picture.texture.width) + "x" + std::to_string(picture.texture.height);
  }
  put("art_indexed", indexed);
  for (int i = 0; i < view::kTitleSprites; ++i) {
    const view::TitleSprite s = ui::titleSprite(constants, i, 0x80);
    const std::string k = "sprite_" + std::to_string(i) + "_";
    put(k + "delay", constants.spriteDelay[static_cast<std::size_t>(i)]);
    put(k + "x0", static_cast<long long>(std::floor(s.x0)));
    put(k + "y0", static_cast<long long>(std::floor(s.y0)));
    put(k + "x1", static_cast<long long>(std::floor(s.x1)));
    put(k + "y1", static_cast<long long>(std::floor(s.y1)));
    put(k + "texels_wide", static_cast<long long>(std::floor(s.u1 - s.u0)));
    put(k + "texels_high", static_cast<long long>(std::floor(s.v1 - s.v0)));
  }

  ui::TitleScreen screen(constants);
  long long running = -1, fadeFirst = -1, done = -1, exitKind = -1, counterAtDone = -1, spritesAtEnd = 0;
  for (int n = 0; n < 1500 && done < 0; ++n) {
    const view::TitleFrame frame = screen.step(false);
    if (frame.drawn && running < 0) running = kFirstAttractRecord + n;
    if (frame.fading && fadeFirst < 0) fadeFirst = kFirstAttractRecord + n;
    if (frame.done()) {
      done = kFirstAttractRecord + n;
      exitKind = static_cast<long long>(frame.exit);
      counterAtDone = frame.counter;
      spritesAtEnd = static_cast<long long>(frame.sprites.size());
    }
  }
  put("running_from_record", running);
  put("fade_from_record", fadeFirst);
  put("done_at_record", done);
  put("exit_demo", exitKind == static_cast<long long>(view::TitleExit::Demo) ? 1 : 0);
  put("counter_at_done", counterAtDone);
  put("sprites_at_done", spritesAtEnd);
  for (const auto& [key, value] : figures) std::printf("%-22s %s\n", key.c_str(), value.c_str());
  return options.expectations.check([&](const std::string& key) { return figureOf(figures, key); }, kExitOk);
}

}  // namespace kamata::tool

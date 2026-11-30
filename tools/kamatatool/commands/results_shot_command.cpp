// `kamatatool results-shot <disc> --replay <file.krpl> --out <file.png> [--laps N] [--size WxH] [--shots T1,T2,...] [--adapter name] [--no-debug]` (K8 H4, docs/status/k8/h4.md): the race of the replay file run through the
// player's race screen to its end (with `--laps N` its start block's lap threshold is set to N first: 0 ends the race at its first line crossing, as walk W9c's poke does on the oracle), then the game's own results
// (`host::GameResults` over the menus' state, the analysis replay skipped) with idle pads, and the picture of each results tick of --shots (the last one to --out, the others to `<--out stem>-t<tick>.png`) drawn as the
// window draws it: the race-side layer conversion on black. Exit 0 with the pictures, 2 on a usage or file error.
#include "commands/results_shot_command.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "core/replay.h"
#include "host/file_bytes.h"
#include "host/game_pause.h"
#include "host/game_results.h"
#include "host/menu_flow_screen.h"
#include "host/menu_layers.h"
#include "host/menu_setup.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/race_start.h"
#include "host/steady_clock.h"
#include "render/execute/readback.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "rhi/error.h"

namespace kamata::tool {

namespace {

constexpr const char* kUsage = "usage: kamatatool results-shot <disc> --replay <file.krpl> --out <file.png> [--laps N] [--size WxH] [--shots T1,T2,...] [--calls] [--difficulty N] [--adapter name] [--no-debug]\n";

class NoControls final : public host::RaceControls {
 public:
  const std::optional<host::ControlState>& controls() const override { return none; }
  std::optional<host::ControlState> none;
};

// The replay with its start block's lap threshold set to `laps`, written next to `out`.
core::Outcome<std::string> withLaps(const std::string& source, std::int32_t laps, const std::string& out) {
  using Result = core::Outcome<std::string>;
  const auto bytes = host::readFileBytes(source);
  if (!bytes.ok()) return Result::failure(bytes.error);
  auto replay = core::decodeReplay(bytes.value);
  if (!replay.ok()) return Result::failure(replay.error);
  auto start = host::decodeRaceStart(replay.value.header.race_start);
  if (!start.ok()) return Result::failure(start.error);
  start.value.config.lapThreshold = laps;
  replay.value.header.race_start = host::encodeRaceStart(start.value);
  const auto encoded = core::encodeReplay(replay.value);
  if (!encoded.ok()) return Result::failure(encoded.error);
  const std::string path = out + ".laps.krpl";
  if (const core::Status written = host::writeFileBytes(path, encoded.value); !written.ok()) return Result::failure(written.error);
  return Result::success(path);
}

struct ResultsArgs {
  std::string replayPath;
  std::optional<std::int32_t> laps;
  std::vector<std::uint64_t> shots;
  bool listCalls = false;   // K8 R7: print each shot tick's calls (primitive, site, arguments, extra) and scene requests
  std::optional<std::int8_t> difficulty;   // K8 R7: the record's difficulty (0 to 2; the stock walk's record is 1, normal: the "FRONTAL" plate)
  ShotOptions options;
};

// False (with the usage printed) for anything the options do not accept.
bool parseResultsArgs(std::span<const std::string_view> args, ResultsArgs& parsed) {
  std::vector<std::string> kept;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--replay" && i + 1 < args.size()) parsed.replayPath = std::string(args[++i]);
    else if (args[i] == "--calls") parsed.listCalls = true;
    else if (args[i] == "--difficulty" && i + 1 < args.size()) parsed.difficulty = static_cast<std::int8_t>(std::strtol(std::string(args[++i]).c_str(), nullptr, 10));
    else if (args[i] == "--laps" && i + 1 < args.size()) parsed.laps = static_cast<std::int32_t>(std::strtol(std::string(args[++i]).c_str(), nullptr, 10));
    else if (args[i] == "--shots" && i + 1 < args.size()) {
      std::string list(args[++i]);
      for (std::size_t at = 0; at < list.size();) {
        const std::size_t comma = list.find(',', at);
        parsed.shots.push_back(std::strtoull(list.substr(at, comma - at).c_str(), nullptr, 10));
        at = comma == std::string::npos ? list.size() : comma + 1;
      }
    } else kept.emplace_back(args[i]);
  }
  kept.emplace_back("--field");
  kept.emplace_back("0");
  std::vector<std::string_view> views(kept.begin(), kept.end());
  if (parsed.replayPath.empty() || !parseShotOptions(views, parsed.options)) {
    std::fputs(kUsage, stderr);
    return false;
  }
  if (parsed.shots.empty()) parsed.shots.push_back(200);
  return true;
}

// The race's options: the replay as given, or with its lap threshold rewritten (`--laps`). False (with the reason printed) when the rewrite fails.
bool makeRaceOptions(const ResultsArgs& args, host::RaceOptions& raceOptions) {
  raceOptions.threads = 8;
  raceOptions.disc = args.options.disc;
  raceOptions.replay = args.replayPath;
  if (args.laps) {
    const auto rewritten = withLaps(args.replayPath, *args.laps, args.options.out);
    if (!rewritten.ok()) { std::fprintf(stderr, "kamatatool: %s\n", rewritten.error.c_str()); return false; }
    raceOptions.replay = rewritten.value;
  }
  return true;
}

// `--calls`: the shot tick's calls, scene requests and the primitives that were not drawn.
void printPictureCalls(const host::MenuScenePicture& picture, const render::menu::MenuLayerResult& built) {
  std::size_t index = 0;
  for (const view::MenuCall& c : picture.frame->calls) {
    std::printf("  call %zu: primitive %u site %06X ints", index++, static_cast<unsigned>(c.primitive), c.site);
    for (std::size_t k = 0; k < c.intCount; ++k) std::printf(" %X", c.ints[k]);
    std::printf(" extra %X %X %X %X\n", c.extra[0], c.extra[1], c.extra[2], c.extra[3]);
  }
  for (const view::MenuSceneRequest& r : picture.frame->scenes) std::printf("  scene kind %X site %06X index %u words %X %X %X %X\n", r.kind, r.site, r.index, r.words[0], r.words[1], r.words[2], r.words[3]);
  for (const auto& kv : built.stats.notDrawn) std::printf("  not drawn: primitive %u x %zu\n", static_cast<unsigned>(kv.first), kv.second);
}

// What drawing the shots draws with.
struct ShotRun {
  const ResultsArgs& args;
  rhi::Device& gpu;
  render::MenuRecorder& recorder;
  rhi::Texture& output;
  host::GameResults& results;
  const std::string& stem;
  std::uint64_t last;
};

// Draws the results' picture of tick `t` and writes it (the last shot to --out, the others to `<stem>-t<tick>.png`). False (with the reason printed) when the draw or the write fails.
bool drawResultsShot(const ShotRun& run, std::uint64_t t) {
  const ShotOptions& options = run.args.options;
  const host::MenuScenePicture& picture = *std::get<const host::MenuScenePicture*>(run.results.picture());
  const render::menu::MenuLayerResult built = picture.layers->build(*picture.frame, render::menu::menuLayerWidth(options.width, options.height));
  const auto fence = run.recorder.draw(built.layer, true, run.output, rhi::UseCopySrc);
  if (!fence.ok()) { std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str()); return false; }
  run.gpu.flush();
  ShotOptions one = options;
  if (t != run.last) one.out = run.stem + "-t" + std::to_string(t) + ".png";
  const auto pixels = writeShot(run.gpu, run.output, one);
  if (!pixels.ok()) { std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str()); return false; }
  std::size_t notDrawn = 0;
  for (const auto& kv : built.stats.notDrawn) notDrawn += kv.second;
  if (run.args.listCalls) printPictureCalls(picture, built);
  std::printf("results tick %llu: %zu calls, %zu quads, %zu calls not drawn; place %u of %u; %s, pixel hash %s\n", static_cast<unsigned long long>(t), picture.frame->calls.size(), built.layer.quads.size(), notDrawn,
              run.results.facts().finishPosition + 1, run.results.facts().position, one.out.c_str(), core::toHex16(pixels.value).c_str());
  return true;
}

}  // namespace

int runResultsShot(std::span<const std::string_view> args) {
  ResultsArgs parsed;
  if (!parseResultsArgs(args, parsed)) return kExitError;
  const ShotOptions& options = parsed.options;
  const std::vector<std::uint64_t>& shots = parsed.shots;
  const std::uint64_t last = *std::max_element(shots.begin(), shots.end());

  host::RaceOptions raceOptions;
  if (!makeRaceOptions(parsed, raceOptions)) return kExitError;
  auto setup = host::makeMenuSetup(raceOptions, options.disc, "");
  if (!setup.ok()) { std::fprintf(stderr, "kamatatool: %s\n", setup.error.c_str()); return kExitError; }
  if (parsed.difficulty) setup.value->record.difficulty = *parsed.difficulty;
  host::SteadyClock clock;
  auto prepared = host::prepareRace(raceOptions, options.disc, clock);
  if (!prepared.ok()) { std::fprintf(stderr, "kamatatool: %s\n", prepared.error.c_str()); return kExitError; }
  host::RaceStage stage(std::move(prepared.value), nullptr, true);
  host::SingleRace races(stage);
  NoControls controls;
  host::RaceFailure failure;
  host::MenuFlowScreen menus({.tables = *setup.value->data->tables, .layers = nullptr, .colours = setup.value->data->art.colours.words, .record = setup.value->record, .controls = &controls, .screen = "runner_grand_prix", .quiet = true,
                               .textBank = setup.value->data->textBank.get()});   // K8 R7: the information line as the window has it
  core::LibraryRandomStream random{1};
  std::uint64_t tick = 0;
  flow::ScreenContext context{random, flow::ScreenExit::Menus, tick};
  menus.step({}, context);
  menus.startRaceWords();
  // A recording that pauses stays paused with these idle pads (a real, quiet pause, as the pause shot lends): the run then ends in the "did not finish" error below, not in an abort.
  host::MusicWord music;
  music.set(stage.session().state().race.trackChoice);   // (the word is the track the race was started with)
  host::GamePause pause({.tables = *setup.value->data->tables, .layers = *setup.value->data->pauseLayers, .colours = setup.value->data->art.colours.words, .record = setup.value->record, .music = music, .quiet = true});
  host::PlayerRaceFlowScreen screen(races, controls, failure, pause);
  screen.useRecord(&menus.record());
  flow::ScreenStatus status = flow::ScreenStatus::Running;
  while (status == flow::ScreenStatus::Running && stage.ticks() < stage.source().ticks()) {
    context.tick = ++tick;
    status = screen.step({}, context);
  }
  if (status != flow::ScreenStatus::Done || screen.exit() != flow::ScreenExit::Finished) {
    std::fprintf(stderr, "kamatatool: the replay's race did not finish (status %d, exit %d)\n", static_cast<int>(status), static_cast<int>(screen.exit()));
    return kExitError;
  }
  host::GameResults results({.menus = menus, .races = races, .layers = *setup.value->data->pauseLayers, .failure = failure, .hasReplay = false, .quiet = false});
  std::string stem = options.out;
  if (stem.size() > 4 && stem.compare(stem.size() - 4, 4, ".png") == 0) stem.resize(stem.size() - 4);
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    const auto gpu = rhi::Device::create(rhi::Backend::D3D12, device);
    render::MenuRecorder recorder(*gpu, setup.value->data->art.sheets, 1);
    const auto output = gpu->createTexture(shotOutputDesc(options, "results-shot output"));
    const ShotRun shotRun{parsed, *gpu, recorder, *output, results, stem, last};
    context.entered = flow::ScreenExit::Finished;
    tick += 5;
    for (std::uint64_t t = 0; t <= last; ++t) {
      context.tick = ++tick;
      flow::ScreenInput input;   // idle pads
      if (results.step(input, context) == flow::ScreenStatus::Done) {
        std::fprintf(stderr, "kamatatool: the results ended at their tick %llu (exit %d)\n", static_cast<unsigned long long>(t), static_cast<int>(results.exit()));
        return kExitError;
      }
      if (std::find(shots.begin(), shots.end(), t) == shots.end()) continue;
      if (!drawResultsShot(shotRun, t)) return kExitError;
    }
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool

#include "commands/cinematic_frame_command.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "command.h"
#include "commands/shot_options.h"
#include "core/hash.h"
#include "core/library_random.h"
#include "host/character_skin_policy.h"
#include "host/cinematic_plan.h"
#include "host/cinematic_scene.h"
#include "host/live/cinematic_pictures.h"
#include "host/live/device_support.h"
#include "host/options.h"
#include "host/steady_clock.h"
#include "render/frame/frame_recorder.h"
#include "rhi/error.h"
#include "ui/cinematic/cinematic_screen.h"

namespace kamata::tool {
namespace {

void printUsage() {
  std::fputs("usage: kamatatool cinematic-frame <disc: CHD or folder> --tick N --out <file.png> [--from F] [--out-dir <dir>] [--size WxH] [--adapter name] [--no-debug] [--fill] [--scene-parts N] [--scene-part-weight N] [--dev-car-split on|off] [--texture-compression]\n", stderr);
  std::fputs(kSceneOptionsUsage, stderr);
  std::fputs(kCarSplitUsage, stderr);
}
constexpr std::uint32_t kFirstTick = 360;   // the game's tick of the set-up's first case

class ReadyStream final : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  core::LibraryRandomStream& random() override { return stream_; }

 private:
  core::LibraryRandomStream stream_{1};   // the library's state at the game's tick 366 is 1 (cinematic.md 4.2b, D857): the flow's too, so shots 13 and 36's sparks are the flow's
};

double secondsSince(std::chrono::steady_clock::time_point since) { return std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count(); }

struct FrameArgs {
  ShotOptions options;
  std::string outDir;
  bool fill = false;   // `--fill`: the band fills a wide picture, as in the window (host::live::CinematicPictures)
  std::optional<bool> carSplit;   // `--dev-car-split on|off`: the developer's switch of the device (`rhi::DeviceOptions::carSplit`), as the window's; not given, the backend's default
  SceneChoice scene;   // `--scene-parts N`, `--scene-part-weight N` (as the race's options): one list unless asked
  bool textureCompression = false;   // `--texture-compression`: the city's textures as BC7 with an exact alpha (render/texture_codec), as the window's switch
};

// The option is `--tick N`, the game's tick; the shared shot options take it as the field they call it.
// `--out-dir <dir>` writes every tick drawn (`--from` to `--tick`) as `<dir>/k-<tick>.png`, for a comparison over a range; the shared options still ask for a file, which a placeholder satisfies.
// False (with the usage printed) for anything the options do not accept.
bool parseFrameArgs(std::span<const std::string_view> args, FrameArgs& parsed) {
  std::vector<std::string> own;
  bool outFile = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    outFile = outFile || args[i] == "--out";
    if (const SceneOptionRead read = readSceneOption(args, i, parsed.scene); read != SceneOptionRead::NotOne) {
      if (read == SceneOptionRead::Refused) {
        printUsage();
        return false;
      }
    } else if (const SceneOptionRead split = readCarSplit(args, i, parsed.carSplit); split != SceneOptionRead::NotOne) {
      if (split == SceneOptionRead::Refused) {
        printUsage();
        return false;
      }
    } else if (args[i] == "--fill") {
      parsed.fill = true;
    } else if (args[i] == "--texture-compression") {
      parsed.textureCompression = true;
    } else if (args[i] == "--out-dir" && i + 1 < args.size()) {
      parsed.outDir = std::string(args[++i]);
      own.emplace_back("--out");
      own.emplace_back(parsed.outDir);
    } else {
      own.emplace_back(args[i] == "--tick" && i + 1 < args.size() ? "--field" : std::string(args[i]));
    }
  }
  const std::vector<std::string_view> shared(own.begin(), own.end());
  const ShotOptions& options = parsed.options;
  if ((outFile && !parsed.outDir.empty()) || !parseShotOptions(shared, parsed.options) || options.from > options.field || options.from < kFirstTick) {
    printUsage();
    return false;
  }
  return true;
}

// What the tick loop draws with.
struct TickRun {
  const FrameArgs& args;
  rhi::Device& gpu;
  ui::CinematicScreen& screen;
  ReadyStream& stream;
  host::live::CinematicPictures& pictures;
  rhi::Texture& output;
};

// Every tick from `--from` to the tick is drawn into the one output, as the run draws them: the cards' bars read the picture before, so a card's picture is the whole run of ticks before it.
// False (with the reason printed) when the cinematic ends early or a draw or a write fails.
bool drawTicks(const TickRun& run, view::CinematicFrame& frame) {
  const ShotOptions& options = run.args.options;
  const std::string& outDir = run.args.outDir;
  for (std::uint32_t tick = kFirstTick; tick <= options.field; ++tick) {
    ui::CinematicInput input;
    input.fieldOffset = ((tick - kFirstTick) & 1u) != 0 ? 0u : 8u;
    frame = run.screen.step(input, run.stream);
    if (frame.done() && tick < options.field) {
      std::fprintf(stderr, "kamatatool: the cinematic ends at the game's tick %u\n", tick);
      return false;
    }
    if (tick < options.from) continue;
    const auto fence = run.pictures.draw(frame, run.output, rhi::UseCopySrc);
    if (!fence.ok()) {
      std::fprintf(stderr, "kamatatool: tick %u: %s\n", tick, fence.error.c_str());
      return false;
    }
    if (!outDir.empty() && tick < options.field) {
      run.gpu.flush();
      ShotOptions each = options;
      each.out = outDir + "/k-" + std::to_string(tick) + ".png";
      if (const auto written = writeShot(run.gpu, run.output, each); !written.ok()) {
        std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
        return false;
      }
    }
  }
  return true;
}

void printFrameState(const view::CinematicFrame& frame) {
  for (std::size_t r = 0; r < frame.rings.size(); ++r) {
    const auto& ring = frame.rings[r];
    const auto& sprite = ring.particles[0].steps[0];
    std::printf("ring %zu alpha %u colour %u %u %u first sprite %.1f %.1f %.1f %.1f\n", r, static_cast<unsigned>(ring.alpha), static_cast<unsigned>(ring.colour[0]), static_cast<unsigned>(ring.colour[1]), static_cast<unsigned>(ring.colour[2]), sprite.x0, sprite.y0, sprite.x1, sprite.y1);
  }
  std::printf("grade gain %.4f %.4f %.4f blend %.4f curve %.4f %.4f\n", frame.grade.gain[0], frame.grade.gain[1], frame.grade.gain[2], frame.grade.blend, frame.grade.curveA, frame.grade.curveB);
  std::printf("depth of field trips %u planes %.4f %.1f rect %.2f %.2f %.2f %.2f\n", static_cast<unsigned>(frame.depthOfField.roundTrips), frame.depthOfField.projectionNear, frame.depthOfField.projectionFar, frame.depthOfField.rect[0], frame.depthOfField.rect[1], frame.depthOfField.rect[2], frame.depthOfField.rect[3]);
}

// The seconds the three loading steps took, for the report line.
struct LoadSeconds {
  double plan = 0, city = 0, gpu = 0;
};

void printFrameSummary(const ShotOptions& options, rhi::Device& gpu, const view::CinematicFrame& frame, std::uint64_t pixelHash, const LoadSeconds& seconds) {
  std::printf("%s on %s: game tick %u (record %u), shot %u scene chunk %u card %u counter %u, %ux%u, pixel hash %s, ticks %u to %u; plan %.3f s, city %.3f s, scene on the GPU %.3f s\n", options.out.c_str(), gpu.adapterName().c_str(),
              options.field, options.field + 1, static_cast<unsigned>(frame.shot), static_cast<unsigned>(frame.sceneChunk), static_cast<unsigned>(frame.card), static_cast<unsigned>(frame.cardCounter), options.width, options.height,
              core::toHex16(pixelHash).c_str(), options.from, options.field, seconds.plan, seconds.city, seconds.gpu);
}

}  // namespace

int runCinematicFrame(std::span<const std::string_view> args) {
  FrameArgs parsed;
  if (!parseFrameArgs(args, parsed)) return kExitError;
  const ShotOptions& options = parsed.options;
  const std::string& outDir = parsed.outDir;
  auto game = assets::GameFiles::open(options.disc);
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  const auto began = std::chrono::steady_clock::now();
  const auto loaded = host::cinematicLoadOf(*game.value);
  if (!loaded.ok() || !ui::checkCinematicPlan(loaded.value.plan).ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", loaded.ok() ? ui::checkCinematicPlan(loaded.value.plan).error.c_str() : loaded.error.c_str());
    return kExitError;
  }
  const double planSeconds = secondsSince(began);
  render::Settings settings;
  settings.renderWidth = options.width;
  settings.renderHeight = options.height;
  settings.temporal = false;
  settings.jitter = false;
  settings.textureCompression = parsed.textureCompression;
  const auto cityBegan = std::chrono::steady_clock::now();
  auto scene = host::CinematicScene::load(*game.value, loaded.value, settings, 8, std::nullopt);   // (compressed below, once the device is made)
  if (!scene.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", scene.error.c_str());
    return kExitError;
  }
  const double cityLoadSeconds = secondsSince(cityBegan);
  std::printf("the city's scene: %s\n", scene.value->frames().textureCrops().summary().c_str());   // what the texture crop did (docs/status/k8/memory.md P1)

  ui::CinematicScreen screen(loaded.value.plan);
  ReadyStream stream;
  view::CinematicFrame frame;
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    device.carSplit = parsed.carSplit;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), device);
    // The window compresses on the loader's thread, with the city's load (`loadCinematicScene`); here the device is made after the load, so the same last step comes now, before the upload.
    const auto textureEncoder = host::live::textureEncoderFor(parsed.textureCompression, options.adapter);
    scene.value->frames().compressTextures({gpu->supports(rhi::Format::BC7, rhi::FormatSample), textureEncoder.get()});
    const host::SteadyClock clock;
    const auto gpuBegan = std::chrono::steady_clock::now();
    const auto policy = host::characterSkinPolicyOf(std::getenv("KAMATA_CHARACTER_SKIN"));   // the window's setting, for the comparisons with it
    if (!policy.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", policy.error.c_str());
      return kExitError;
    }
    host::live::CinematicPictures pictures(*gpu, scene.value->frames().hudArt().sheets, options.width, options.height, clock, parsed.fill ? host::live::CinematicFraming::FillOutput : host::live::CinematicFraming::Game,
                                           policy.value, render::deterministicAa());
    pictures.setSceneParts(parsed.scene.parts, parsed.scene.minWeight);
    pictures.placeFirst(*scene.value);
    const double gpuSeconds = secondsSince(gpuBegan);
    const auto output = gpu->createTexture(shotOutputDesc(options, "cinematic-frame output"));
    if (!drawTicks(TickRun{parsed, *gpu, screen, stream, pictures, *output}, frame)) return kExitError;
    gpu->flush();
    ShotOptions last = options;
    if (!outDir.empty()) last.out = outDir + "/k-" + std::to_string(options.field) + ".png";
    const auto pixels = writeShot(*gpu, *output, last);
    if (!pixels.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", pixels.error.c_str());
      return kExitError;
    }
    printFrameState(frame);
    printFrameSummary(options, *gpu, frame, pixels.value, LoadSeconds{planSeconds, cityLoadSeconds, gpuSeconds});
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool

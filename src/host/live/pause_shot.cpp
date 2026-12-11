#include "host/apply_settings.h"
#include "host/live/pause_shot.h"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>

#include "core/hash.h"
#include "core/png_writer.h"
#include "host/control_script.h"
#include "host/game_pause.h"
#include "host/live/device_support.h"
#include "host/live/menu_shot_rig.h"
#include "host/ray_tracing_load.h"
#include "host/menu_layers.h"
#include "host/player_race_flow_screen.h"
#include "host/prepared_race.h"
#include "host/race_stage.h"
#include "host/steady_clock.h"
#include "render/execute/readback.h"
#include "render/frame/frame_recorder.h"
#include "render/frame/menu_recorder.h"
#include "render/menu/menu_layer.h"
#include "render/present/plan/pacer.h"
#include "ui/menu/screens/pause_game/pause_game.h"

namespace kamata::host::live {

namespace {

// The controls of the race tick being stepped: the --race-press script's.
class ScriptedRaceControls final : public RaceControls {
 public:
  const std::optional<ControlState>& controls() const override { return now_; }
  void set(const ControlState& controls) { now_ = controls; }

 private:
  std::optional<ControlState> now_;
};

}  // namespace

int runPausedRaceShot(const RaceStart& start, const RaceOptions& options, MenuSetup& setup, career::Record& record) {
  SteadyClock clock;
  RaceOptions raceOptions = options;
  raceOptions.menus = false;
  auto prepared = prepareDesignedRace(start, raceOptions, discPath(options), clock);
  if (!prepared.ok()) return reportError(prepared.error);
  auto device = makeDevice(options);
  if (!device.ok()) return reportError(device.error);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = options.width;
  desc.h = options.height;
  desc.usage = rhi::UseRenderTarget | rhi::UseCopySrc;
  desc.clear.colour[3] = 1.0f;
  desc.name = "pause shot target";
  const std::shared_ptr<rhi::Texture> target = device.value->createTexture(desc);

  RaceStage stage(std::move(prepared.value), nullptr, false);
  const std::unique_ptr<render::DeviceTextureEncoder> textureEncoder = textureEncoderFor(options.textureCompression, options.adapter);
  const auto decided = decideSceneLoadFor(stage.frames(), device.value->caps().rayQuery, /*refuseDowngrade=*/true, textureCompressionOn(*device.value, textureEncoder.get()));   // K9: decided before the scene is uploaded (the reflections' mip levels are made by the decision and must be in the upload)
  if (!decided.ok()) return reportError(decided.error);
  const render::RtOptions rayTracing = decided.value;
  render::FrameRecorder recorder(*device.value, stage.frames().scene(), stage.frames().hudArt().sheets, options.width, options.height, clock, carriedAntiAliasing(options));
  recorder.setFixedPictureInterval(1.0f / static_cast<float>(render::kTicksPerSecond));   // as the deterministic run: the tick's time, not the wall clock's
  if (rayTracing.enabled) recorder.enableRayTracing(stage.frames().scene(), rayTracing, stage.frames().rayTracingTable());   // K9: a pause shot with --ray-shadows is ray traced, as the race is
  checkSceneMipsUploaded(recorder, stage.frames(), rayTracing);
  stage.frames().releaseTexels();   // the recorder has uploaded them, as the window's run does
  render::MenuRecorder menuRecorder(*device.value, setup.data->art.sheets, 1);
  FlushOnExit flush(*device.value);   // after the recorders: the GPU is idle before they are released

  ScriptedRaceControls controls;
  SingleRace races(stage);
  RaceFailure failure;
  MusicWord music;
  music.set(stage.session().state().race.trackChoice);   // (the word is the track the race was started with)
  GamePause pause({.tables = *setup.data->tables, .layers = *setup.data->pauseLayers, .colours = setup.data->art.colours.words, .record = record, .music = music, .quiet = true});
  PlayerRaceFlowScreen screen(races, controls, failure, pause);
  core::LibraryRandomStream random{1};
  flow::ScreenContext context{random};

  const std::uint64_t last = *options.shotRace;
  for (std::uint64_t tick = 0; tick <= last; ++tick) {
    controls.set(scriptedControls(options.raceScript, tick));
    const flow::ScreenStatus status = screen.step({}, context);
    const bool listed = std::find(options.raceShotList.begin(), options.raceShotList.end(), tick) != options.raceShotList.end();
    if (listed || tick == last) {
      const RacePicture picture = screen.race();
      render::FrameViews views = picture.frames->buildViews(*picture.previous, *picture.current, 1.0f).value;
      core::Outcome<std::uint64_t> fence = views.count == 0 ? recorder.recordBlank(*target, rhi::UseCopySrc)
                                                            : views.count == 1 ? recorder.record(*views.stream[0], *target, rhi::UseCopySrc) : recorder.recordViews(views, *target, rhi::UseCopySrc);
      if (!fence.ok()) return reportError(fence.error);
      std::size_t quads = 0;
      if (picture.gameOverlay != nullptr) {
        const render::menu::MenuLayerResult built = picture.gameOverlay->layers->build(*picture.gameOverlay->frame, render::menu::menuLayerWidth(options.width, options.height));
        quads = built.layer.quads.size();
        std::size_t notDrawn = 0, directPackets = 0;   // what the builder says of the frame's direct packets (K8 R6: the helpers it draws add pieces)
        for (const view::MenuCall& call : picture.gameOverlay->frame->calls) directPackets += call.primitive == view::MenuPrimitive::DirectPacket ? 1 : 0;
        for (const auto& kv : built.stats.notDrawn) notDrawn += kv.second;
        std::printf("pause shot: %zu direct packets: %zu state only, %zu drawing nothing, %zu calls not drawn (all primitives), %zu triangles, %zu pieces\n", directPackets, built.stats.helpersStateOnly,
                    built.stats.helpersNotDrawing, notDrawn, built.layer.triangles.size(), built.pieces.size());
        fence = menuRecorder.draw(built.layer, false, *target, rhi::UseCopySrc);
        if (!fence.ok()) return reportError(fence.error);
      }
      device.value->flush();
      const std::vector<std::uint8_t> image = render::readTexture(*device.value, *target);
      const std::string path = tick == last ? options.out : MenuShotRig::seriesPath(options.out, "r" + std::to_string(tick));
      if (const core::Status written = core::writePng(path, options.width, options.height, image); !written.ok()) return reportError(written.error);
      std::printf("pause shot: race tick %llu %s%s, %zu pause quads, pause words cursor %u counter %u state %u, %s, pixel hash %s\n", static_cast<unsigned long long>(tick), screen.paused() ? "PAUSED" : "running",
                  picture.gameOverlay != nullptr ? " (the pause drawn)" : "", quads, pause.poolWord(ui::menu::pause_game::kCursor), pause.poolWord(ui::menu::pause_game::kCounter),
                  pause.poolWord(ui::menu::pause_game::kState), path.c_str(), core::toHex16(core::fnv1a64(image.data(), image.size())).c_str());
    }
    if (status == flow::ScreenStatus::Done) {
      std::printf("pause shot: the race screen ended at race tick %llu (exit %d)\n", static_cast<unsigned long long>(tick), static_cast<int>(screen.exit()));
      return tick >= last ? 0 : reportError("the race ended before the shot's tick");
    }
  }
  return 0;
}

}  // namespace kamata::host::live

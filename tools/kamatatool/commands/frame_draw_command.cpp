#include "commands/frame_draw_command.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include "command.h"
#include "parse_number.h"
#include "commands/frame_facts.h"
#include "commands/frame_hud.h"
#include "commands/frame_source.h"
#include "commands/shot_options.h"
#include "frame_submit.h"
#include "core/hash.h"
#include "core/png_writer.h"
#include "render/execute/executor.h"
#include "render/execute/readback.h"
#include "render/frontend/rt_frame.h"
#include "render/pass_names.h"
#include "render/frontend/build_frame.h"
#include "render/frontend/material_table.h"
#include "render/frontend/prepare_scene.h"
#include "render/hud/hud_coverage.h"
#include "render/raytrace/rt_debug_pass.h"
#include "render/raytrace/rt_material_palette.h"
#include "rhi/error.h"
#if KAMATA_RHI_METAL
#include "commands/frame_metal_bench.h"
#endif

namespace kamata::tool {
namespace {

// The threads that lift the course (the result does not depend on the count).
constexpr unsigned kLiftThreads = 4;

struct DrawOptions {
  std::string disc, out, adapter;
  std::size_t course = 0;
  std::uint32_t width = 960, height = 540;
  bool debug = true;
  bool hud = false;   // the owner's race HUD over the picture
  bool hudLit = false;   // with --hud: the car is in the dark (the tunnel): the lit tachometer and panels
  int hudKind = -1;      // with --hud: the HUD kind (0 to 26) in place of the owner's frame's 0
  int hudRevs = -1;      // with --hud: the revs in place of the owner's frame's 6,250
  int hudGear = -1, hudSpeed = -1, hudManual = -1;   // with --hud: the gear, the speed word and the manual flag of a picture to match
  std::string hudOut;  // with --hud: the HUD target alone over black, as a PNG (for tools/study/measure_hud.py)
  std::string rtView, rtOut;   // K9 RT1's check picture: the view (distance, instance, material) and the PNG it is written to
  unsigned rtBench = 0;        // K9 RT1's numbers: the frame recorded this many times with ray tracing off and on (and the cost of making the structures)
  unsigned gpuBench = 0;       // Metal only (K13 slice 7): the frame recorded this many times, with the GPU time of each from the command buffer
  unsigned rtCarLevels = 1;    // with --rt-view or --rt-bench: the levels of detail of a car that get structures
  std::optional<bool> carSplit;   // --dev-car-split on|off: the developer's switch of the device (`rhi::DeviceOptions::carSplit`), as the window's; not given, the backend's default
  FrameFactsOptions facts;
};

// "a,b,c" as three floats.
bool parseVector(const std::string& text, core::Vec4& v) {
  const char* at = text.c_str();
  float parts[3];
  for (int i = 0; i < 3; ++i) {
    char* end = nullptr;
    parts[i] = std::strtof(at, &end);
    if (end == at || (i < 2 && *end != ',')) return false;
    at = i < 2 ? end + 1 : end;
  }
  v = {parts[0], parts[1], parts[2], 0.0f};
  return *at == 0;
}

// "WxH" as two positive numbers.
bool parseSize(const std::string& text, std::uint32_t& width, std::uint32_t& height) {
  char* end = nullptr;
  const unsigned long w = std::strtoul(text.c_str(), &end, 10);
  if (end == text.c_str() || *end != 'x') return false;
  char* end2 = nullptr;
  const unsigned long h = std::strtoul(end + 1, &end2, 10);
  if (end2 == end + 1 || *end2 != 0 || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
  width = static_cast<std::uint32_t>(w);
  height = static_cast<std::uint32_t>(h);
  return true;
}

bool parseOptions(std::span<const std::string_view> args, DrawOptions& o) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string a(args[i]);
    const bool hasValue = i + 1 < args.size();
    const std::string value = hasValue ? std::string(args[i + 1]) : std::string();
    if (const SceneOptionRead split = readCarSplit(args, i, o.carSplit); split != SceneOptionRead::NotOne) {
      if (split == SceneOptionRead::Refused) return false;
    } else if (a == "--no-debug") {
      o.debug = false;
    } else if (a == "--hud") {
      o.hud = true;
    } else if (a == "--hud-lit") {
      o.hudLit = true;
    } else if (a == "--hud-kind" && hasValue) {
      if (!parseWholeNumber(value, o.hudKind)) return false;
      ++i;
    } else if (a == "--hud-revs" && hasValue) {
      if (!parseWholeNumber(value, o.hudRevs)) return false;
      ++i;
    } else if (a == "--hud-gear" && hasValue) {
      if (!parseWholeNumber(value, o.hudGear)) return false;
      ++i;
    } else if (a == "--hud-speed" && hasValue) {
      if (!parseWholeNumber(value, o.hudSpeed)) return false;
      ++i;
    } else if (a == "--hud-manual" && hasValue) {
      if (!parseWholeNumber(value, o.hudManual)) return false;
      ++i;
    } else if (a == "--hud-out" && hasValue) {
      o.hudOut = value, ++i;
    } else if ((a == "--rt-view" || a == "--rt-debug") && hasValue) {
      o.rtView = value, ++i;
    } else if (a == "--rt-out" && hasValue) {
      o.rtOut = value, ++i;
    } else if (a == "--rt-bench" && hasValue) {
      if (!parseWholeNumber(value, o.rtBench)) return false;
      ++i;
    } else if (a == "--gpu-bench" && hasValue) {
      if (!parseWholeNumber(value, o.gpuBench)) return false;
#if !KAMATA_RHI_METAL
      std::fprintf(stderr, "kamatatool: --gpu-bench is for the Metal backend (use --rt-bench for the scope times)\n");   // refused here, before the disc loads
      return false;
#endif
      ++i;
    } else if (a == "--rt-car-levels" && hasValue) {
      if (!parseWholeNumber(value, o.rtCarLevels)) return false;
      ++i;
    } else if (a == "--out" && hasValue) {
      o.out = value, ++i;
    } else if (a == "--adapter" && hasValue) {
      o.adapter = value, ++i;
    } else if ((a == "--map" || a == "--course") && hasValue) {   // the map's number is the race's group (`--course` is the old name, kept as an alias for one release: D112)
      {
      if (!parseWholeNumber(value, o.course)) return false;
      ++i;
    }
    } else if (a == "--section" && hasValue) {
      {
      if (!parseWholeNumber(value, o.facts.section)) return false;
      ++i;
    }
    } else if (a == "--octant" && hasValue) {
      {
      if (!parseWholeNumber(value, o.facts.octant)) return false;
      ++i;
    }
    } else if (a == "--yaw" && hasValue) {
      {
      char* end = nullptr;
      o.facts.yaw = std::strtof(value.c_str(), &end);
      if (end == value.c_str() || *end != 0) return false;
      ++i;
    }
    } else if (a == "--eye" && hasValue) {
      if (!parseVector(value, o.facts.eyeOffset)) return false;
      ++i;
    } else if (a == "--size" && hasValue) {
      if (!parseSize(value, o.width, o.height)) return false;
      ++i;
    } else if (o.disc.empty() && a.rfind("--", 0) != 0) {
      o.disc = a;
    } else {
      return false;
    }
  }
  return !o.disc.empty() && !o.out.empty() && o.rtView.empty() == o.rtOut.empty() && (o.rtView.empty() || o.rtView == "distance" || o.rtView == "instance" || o.rtView == "material" || o.rtView == "materials");
}

double medianOf(std::vector<double> v) {
  if (v.empty()) return 0.0;
  std::sort(v.begin(), v.end());
  return v[v.size() / 2];
}

// K9 RT1's numbers: `iterations` frames of the stream recorded and waited for one at a time, the CPU time of `Executor::record` and the GPU time of the scopes `tlas_build` and `scene`, medians (the first frame is a warm-up).
void benchStream(rhi::Device& gpu, render::Executor& executor, const render::CommandStream& stream, const render::SceneTargets& targets, unsigned iterations, const char* label) {
  std::vector<double> cpu, tlas, scene;
  std::vector<rhi::ScopeTime> times;
  gpu.takeScopeTimes(times);
  for (unsigned i = 0; i <= iterations; ++i) {
    rhi::CommandList* cl = gpu.begin();
    const auto t0 = std::chrono::steady_clock::now();
    const core::Status status = executor.record(*cl, stream, targets, 0);
    const auto t1 = std::chrono::steady_clock::now();
    const std::uint64_t fence = gpu.submit(cl);
    gpu.wait(fence);
    if (!status.ok()) return;
    times.clear();
    gpu.takeScopeTimes(times);
    if (i == 0) continue;
    cpu.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
    for (const rhi::ScopeTime& t : times) {
      if (std::string(t.name) == render::kTlasBuildPassName) tlas.push_back(static_cast<double>(t.ns) / 1.0e6);
      if (std::string(t.name) == render::kScenePassName) scene.push_back(static_cast<double>(t.ns) / 1.0e6);
    }
  }
  std::printf("%s: record CPU %.3f ms, scene GPU %.3f ms, tlas build GPU %.4f ms (medians of %u frames)\n", label, medianOf(cpu), medianOf(scene), medianOf(tlas), iterations);
}

// --gpu-bench (Metal only): the command buffer's times need the hook set before the first submit.
void startGpuBench(rhi::Device& gpu) {
#if KAMATA_RHI_METAL
  metalBenchStart(gpu);
#else
  (void)gpu;
#endif
}

// The build's numbers, then the frame recorded `rtBench` times without and with the ray-tracing record.
int runRtBench(rhi::Device& gpu, render::Executor& executor, const DrawOptions& options, const render::Settings& settings, const render::Scene& scene, const view::ViewFacts& facts, const render::CommandStream& stream,
               const render::SceneTargets& targets) {
  const render::RtBuildStats& s = *executor.rayTracingStats();
  std::printf("structures %zu (%zu geometries, %llu triangles): made %.2f MiB, kept %.2f MiB (%zu compacted), scratch %.2f MiB, tables %.2f MiB, build %.3f ms GPU, compaction %.3f ms GPU\n", s.structures, s.geometries,
              static_cast<unsigned long long>(s.triangles), static_cast<double>(s.prebuildBytes) / 1048576.0, static_cast<double>(s.finalBytes) / 1048576.0, s.compacted, static_cast<double>(s.scratchBytes) / 1048576.0,
              static_cast<double>(s.tablesBytes) / 1048576.0, s.buildGpuMs, s.compactGpuMs);
  render::Settings plain = settings;
  plain.rayShadows = false;
  render::Layer2d layer;
  auto off = render::buildFrame({facts, facts, 1.0f, 0, layer}, {}, plain, scene);
  if (!off.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", off.error.c_str());
    return kExitError;
  }
  std::printf("%zu ray-tracing instances in the frame\n", stream.rayTracing.instances.size());
  benchStream(gpu, executor, off.value.stream, targets, options.rtBench, "ray tracing off (stream without the record)");
  benchStream(gpu, executor, stream, targets, options.rtBench, "ray tracing on ");
  for (const bool on : {false, true}) {   // the swap: the staged scene's copies finished first, then `replaceScene` (the ray-traced world is built there, before the swap)
    render::RtOptions rt = render::rtOptionsOf(settings);
    rt.enabled = on;
    render::StagedScene staged(gpu, scene, render::kTextureRingBytes, false, nullptr, rt);
    executor.uploadRest(staged);
    gpu.flush();
    if (on) {   // the staged hand-over (RT2): the builds in slices of 2 ms with no wait, a few "ticks" apart (the GPU passes them); then the swap
      double worst = 0, total = 0;
      int steps = 0;
      for (bool done = false; !done && steps < 10000; ++steps) {
        const auto t0 = std::chrono::steady_clock::now();
        done = executor.stepRayTracing(staged, 2.0);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        worst = std::max(worst, ms);
        total += ms;
        if (!done) gpu.flush();
      }
      std::printf("staged ray-tracing build: %d steps, %.2f ms of this thread in all, the longest step %.2f ms\n", steps, total, worst);
    }
    const auto start = std::chrono::steady_clock::now();
    executor.replaceScene(staged);
    std::printf("replaceScene with ray tracing %s (copies already done): %.2f ms\n", on ? "on" : "off", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }
  return kExitOk;
}

render::RtDebugView rtViewOf(const std::string& name) {
  return name == "materials" ? render::RtDebugView::Classes : name == "instance" ? render::RtDebugView::Instance : name == "material" ? render::RtDebugView::Material : name == "distance" ? render::RtDebugView::Distance : render::RtDebugView::None;
}

// RT M4: the materials view's data: the runtime table of this scene, its palette to the executor (the data reaches the GPU only here, with ray tracing and this view on), and the legend and the counts on stdout.
void setMaterialsView(render::Executor& executor, const render::Scene& scene, const assets::RenderAssets& assets, std::size_t course) {
  const render::MaterialTable table = render::buildMaterialTable(scene, assets, course);
  executor.setRayTracingDebug(render::RtDebugView::Classes, render::rtMaterialPalette(scene, table));
  std::fputs(render::rtMaterialLegend().c_str(), stdout);
  std::array<std::size_t, render::kMaterialClasses> materialsByClass{};   // the scene's materials (what a hit reads), by the class of their texture
  for (std::size_t m = 0; m < scene.materials.size(); ++m) ++materialsByClass[static_cast<std::size_t>(table.ofMaterial(scene, render::MaterialId{static_cast<std::uint32_t>(m)}).classId)];
  std::printf("%zu materials by class:", scene.materials.size());
  for (std::size_t k = 0; k < render::kMaterialClasses; ++k)
    if (materialsByClass[k] != 0) std::printf(" %s %zu", std::string(render::className(static_cast<render::MaterialClass>(k))).c_str(), materialsByClass[k]);
  std::printf("\n");
  const render::TableCounts counts = render::countTable(table, 0, table.courseKeys + table.carTextures);
  std::printf("course %zu: %zu course keys and %zu car textures; by source: signal %zu, label %zu, fallback %zu; unclassified: %zu\n", course, table.courseKeys, table.carTextures,
              counts.bySource[static_cast<std::size_t>(render::ClassSource::Signal)], counts.bySource[static_cast<std::size_t>(render::ClassSource::Label)], counts.bySource[static_cast<std::size_t>(render::ClassSource::Fallback)],
              table.unclassifiedCourse.size() + table.unclassifiedCar.size() + table.unclassifiedOther.size());
}

// K9 RT1: the check picture of the ray-traced world, written once the frame is done (the structure is built from the stream's instances before the scene's pass).
int writeRtPicture(rhi::Device& gpu, render::Executor& executor, const DrawOptions& options) {
  const std::shared_ptr<rhi::Texture> picture = executor.rayTracingDebugPicture();
  if (!picture) {
    std::fprintf(stderr, "kamatatool: no ray-tracing picture was drawn\n");
    return kExitError;
  }
  const std::vector<std::uint8_t> image = render::readTexture(gpu, *picture);
  if (auto written = core::writePng(options.rtOut, options.width, options.height, image); !written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  const render::RtBuildStats& s = *executor.rayTracingStats();
  std::printf("%s: ray-traced %s view; %zu structures, %zu geometries, %llu triangles, %.2f MiB made, %.2f MiB kept (%zu compacted), build %.3f ms, compaction %.3f ms\n", options.rtOut.c_str(), options.rtView.c_str(), s.structures, s.geometries,
              static_cast<unsigned long long>(s.triangles), static_cast<double>(s.prebuildBytes) / 1048576.0, static_cast<double>(s.finalBytes) / 1048576.0, s.compacted, s.buildGpuMs, s.compactGpuMs);
  return kExitOk;
}

// The dev numbers after the first frame: --gpu-bench (Metal) and --rt-bench.
int runBenches(rhi::Device& gpu, render::Executor& executor, const DrawOptions& options, const render::Settings& settings, const render::Scene& scene, const view::ViewFacts& facts, const render::CommandStream& stream,
               const render::SceneTargets& targets) {
#if KAMATA_RHI_METAL
  if (options.gpuBench > 0) {
    if (const int status = metalBench(gpu, executor, stream, targets, options.gpuBench); status != kExitOk) return status;
  }
#endif   // (a build without Metal refuses --gpu-bench in parseOptions)
  return options.rtBench > 0 ? runRtBench(gpu, executor, options, settings, scene, facts, stream, targets) : kExitOk;
}

}  // namespace

int runFrameDraw(std::span<const std::string_view> args) {
  DrawOptions options;
  if (!parseOptions(args, options)) {
    std::fprintf(stderr, "usage: kamatatool frame-draw <disc: CHD or folder> --out <file.png> [--map N (alias --course)] [--adapter name] [--size WxH] [--hud [--hud-lit] [--hud-kind K] [--hud-revs R] [--hud-gear G] [--hud-speed S] [--hud-manual 0|1] [--hud-out <hud.png>]] [--yaw radians] [--eye x,y,z] [--section N] [--octant N] [--no-debug] [--gpu-bench N (Metal only)] [--dev-car-split on|off]\n");
    std::fputs(kCarSplitUsage, stderr);
    return kExitError;
  }
  auto source = loadFrameSource(options.disc, options.course, kLiftThreads);
  if (!source.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", source.error.c_str());
    return kExitError;
  }
  auto scene = render::prepareScene(source.value.assets);
  if (!scene.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", scene.error.c_str());
    return kExitError;
  }
  render::Settings settings;
  settings.renderWidth = options.width;
  settings.renderHeight = options.height;
  settings.jitter = false;
  settings.rayShadows = !options.rtView.empty() || options.rtBench > 0;   // (the check picture and the numbers need the stream's ray-tracing instances)
  const view::ViewFacts facts = makeFrameFacts(source.value, options.facts);
  render::Layer2d layer;
  // The product's own decision (`chooseRayTracing`: the options, the course occluder and kind), so that the picture and the numbers are what the game's frames are; the device is made below, and a device with no ray
  // queries fails there (the check picture and the numbers need them). (The frame's instances use the nearest level: the stream's options say 1.)
  render::RtChoice choice = render::chooseRayTracing(settings, scene.value, true);
  auto frame = render::buildFrame({facts, facts, 1.0f, 0, layer, nullptr, nullptr, nullptr, nullptr, nullptr, choice.options, &choice.state}, {}, settings, scene.value);
  if (!frame.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", frame.error.c_str());
    return kExitError;
  }
  try {
    rhi::DeviceOptions device;
    device.adapter = options.adapter;
    device.debug = options.debug;
    device.passTimings = true;   // the command prints each pass's GPU time
    device.carSplit = options.carSplit;
    const auto gpu = rhi::Device::create(rhi::builtBackend(), device);
    if (options.gpuBench > 0) startGpuBench(*gpu);
    render::Executor executor(*gpu, scene.value, 1);
    if (settings.rayShadows) {
      render::RtOptions rt = choice.options;   // the decision's options (and its table, below), not re-derived from the settings
      rt.carLevels = options.rtCarLevels;   // (the frame's instances use the nearest level whatever the levels made: the stream's options say 1)
      const auto made = std::chrono::steady_clock::now();
      executor.enableRayTracing(scene.value, rt, choice.table);
      std::printf("ray-traced world made and built in %.1f ms of CPU (the load path, waiting for the GPU)\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - made).count());
      if (options.rtView == "materials") setMaterialsView(executor, scene.value, source.value.assets, options.course);
      else if (!options.rtView.empty()) executor.setRayTracingDebug(rtViewOf(options.rtView));
    }
    const render::SceneTargets targets = render::makeSceneTargets(*gpu, options.width, options.height);
    const auto fence = submitStream(*gpu, executor, frame.value.stream, targets);
    if (!fence.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", fence.error.c_str());
      return kExitError;
    }
    gpu->wait(fence.value);
    if (!options.rtView.empty()) {
      if (const int status = writeRtPicture(*gpu, executor, options); status != kExitOk) return status;
    }
    if (const int status = runBenches(*gpu, executor, options, settings, scene.value, facts, frame.value.stream, targets); status != kExitOk) return status;
    std::vector<std::uint8_t> image;
    if (options.hud) {
      auto composed = composeOwnersRaceHud(options.disc, static_cast<std::uint32_t>(options.course), options.hudLit, HudOverrides{options.hudKind, options.hudRevs, options.hudGear, options.hudSpeed, options.hudManual}, *gpu, targets);
      if (!composed.ok()) {
        std::fprintf(stderr, "kamatatool: the HUD: %s\n", composed.error.c_str());
        return kExitError;
      }
      image = std::move(composed.value.picture);
      if (!options.hudOut.empty()) {   // premultiplied, so the HUD over black is its colour with the alpha forced opaque
        std::vector<std::uint8_t> alone = composed.value.hud;
        for (std::size_t i = 3; i < alone.size(); i += 4) alone[i] = 255;
        if (auto written = core::writePng(options.hudOut, options.width, options.height, alone); !written.ok()) {
          std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
          return kExitError;
        }
      }
      const render::hud::HudCoverage coverage = render::hud::measureHudCoverage(composed.value.hud, options.width, options.height);
      if (const core::Status checked = render::hud::checkHudCoverage(coverage); !checked.ok()) {
        std::fprintf(stderr, "kamatatool: the HUD target is not a race HUD: %s\n", checked.error.c_str());
        return kExitError;
      }
      std::printf("HUD target: %llu of %llu pixels covered (%llu opaque), box (%u, %u) to (%u, %u)\n", static_cast<unsigned long long>(coverage.covered), static_cast<unsigned long long>(std::uint64_t{options.width} * options.height),
                  static_cast<unsigned long long>(coverage.opaque), coverage.left, coverage.top, coverage.right, coverage.bottom);
    } else {
      image = render::readColourRgba8(*gpu, *targets.colour);
    }
    if (auto written = core::writePng(options.out, options.width, options.height, image); !written.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
      return kExitError;
    }
    std::printf("%s on %s: %ux%u, %zu pipelines, stream hash %s, pixel hash %s\n", options.out.c_str(), gpu->adapterName().c_str(), options.width, options.height, executor.pipelineCount(),
                core::toHex16(render::hashCommandStream(frame.value.stream)).c_str(), core::toHex16(core::fnv1a64(image.data(), image.size())).c_str());
  } catch (const rhi::Error& e) {
    std::fprintf(stderr, "kamatatool: %s\n", e.what());
    return kExitError;
  }
  return kExitOk;
}

}  // namespace kamata::tool

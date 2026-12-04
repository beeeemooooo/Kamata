// The ray-traced world on the GPU (K9 RT1, src/render/raytrace, Executor::enableRayTracing), debug layer on, on every adapter that has ray queries: a tiny scene (a plane of 20,000 triangles at z = 0.5 as the course) whose
// structure is built and compacted, a frame recorded with ray tracing on (the top-level build, then the check picture: a ray hits the plane in the middle and misses in the corner), the refusals of the stream's record,
// and the retiring of the world when it is replaced (a second `enableRayTracing`, a `replaceScene` with and without options) under frames in flight. Exit code 77: no adapter with ray queries.
#include <array>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>

#include "check.h"
#include "frame_submit.h"
#include "render/execute/executor.h"
#include "render/execute/readback.h"
#include "render/execute/execute_layout.h"
#include "render/frontend/rt_frame.h"
#include "rhi/error.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

constexpr std::uint32_t kSize = 16;
constexpr std::uint32_t kGrid = 100;   // quads along a side of the plane: 20,000 triangles, a structure that compacts

Scene tinyScene() {
  Scene scene;
  SceneMesh mesh;
  for (std::uint32_t y = 0; y <= kGrid; ++y) {
    for (std::uint32_t x = 0; x <= kGrid; ++x) {
      SceneVertex v;
      v.position[0] = -0.5f + static_cast<float>(x) / static_cast<float>(kGrid);
      v.position[1] = -0.5f + static_cast<float>(y) / static_cast<float>(kGrid);
      v.position[2] = 0.5f;
      mesh.vertices.push_back(v);
    }
  }
  for (std::uint32_t y = 0; y < kGrid; ++y) {
    for (std::uint32_t x = 0; x < kGrid; ++x) {
      const std::uint32_t a = y * (kGrid + 1) + x, b = a + 1, c = a + kGrid + 1, d = c + 1;
      for (const std::uint32_t i : {a, b, c, c, b, d}) mesh.indices.push_back(i);
    }
  }
  const auto count = static_cast<std::uint32_t>(mesh.indices.size());
  scene.meshes.push_back(std::move(mesh));
  scene.materials.emplace_back();
  MeshDraws draws;
  draws.mesh = MeshId{0};
  MeshItem item;
  item.indexCount = count;
  draws.items.push_back(item);
  scene.courseBlocks.push_back({draws, MeshDraws{}});
  return scene;
}

CommandStream streamOf(std::vector<RtInstance> instances) {
  CommandStream s;
  s.frame.renderWidth = s.frame.renderHeight = kSize;
  s.frame.viewProjection = s.frame.unjitteredViewProjection = s.frame.previousUnjitteredViewProjection = core::identity();   // clip space is the world: a ray runs from z = 1 to z = 0
  s.transforms.push_back({core::identity(), core::identity()});
  s.rayTracing.on = true;
  s.rayTracing.instances = std::move(instances);
  return s;
}

RtInstance courseInstance() {
  RtInstance i;
  i.world = core::identity();
  return i;
}

bool submits(rhi::Device& device, Executor& executor, const CommandStream& stream, const SceneTargets& targets, unsigned slot = 0) {
  const auto fence = tool::submitStream(device, executor, stream, targets, slot);
  if (!fence.ok()) return false;
  device.wait(fence.value);
  return true;
}

// RT3: the reflection variant of the environment pass on the device (debug layer on). A reflecting quad faces the camera at 45 degrees and its mirror ray runs along +x to a wall of the course 10 units away: the pixel is
// the wall's red, not the sky texture's (the strip map's stand-in: a blue texel). The same quad facing the camera squarely sends its ray away to a miss, and the pixel is the sky's blue. The ray's owner is a car that is in
// no structure.
Scene reflectionScene(bool angled) {
  Scene scene;
  SceneMesh quad;
  for (const auto& corner : {std::array<float, 2>{-0.5f, -0.5f}, {0.5f, -0.5f}, {-0.5f, 0.5f}, {0.5f, 0.5f}}) {
    SceneVertex v;
    v.position[0] = corner[0];
    v.position[1] = corner[1];
    v.position[2] = 0.5f;
    v.normal[0] = angled ? 0.7071068f : 0.0f;
    v.normal[2] = angled ? 0.7071068f : 1.0f;
    quad.vertices.push_back(v);
  }
  quad.indices = {0, 1, 2, 2, 1, 3};
  SceneMesh wall;
  for (const auto& corner : {std::array<float, 2>{-20.0f, -20.0f}, {20.0f, -20.0f}, {-20.0f, 20.0f}, {20.0f, 20.0f}}) {
    SceneVertex v;
    v.position[0] = 10.0f;
    v.position[1] = corner[0];
    v.position[2] = corner[1];
    v.normal[0] = -1.0f;
    v.colour[0] = 1.0f;   // red (1.0 is the game's byte 0x80)
    v.colour[3] = 1.0f;
    wall.vertices.push_back(v);
  }
  wall.indices = {0, 1, 2, 2, 1, 3};
  scene.meshes.push_back(std::move(quad));
  scene.meshes.push_back(std::move(wall));
  scene.materials.emplace_back();
  SceneTexture sky;
  sky.levels.push_back({2, 2, {0xFFFF0000u, 0xFFFF0000u, 0xFFFF0000u, 0xFFFF0000u}});   // blue, opaque (red in the low byte)
  scene.textures.push_back(sky);
  MeshDraws draws;
  draws.mesh = MeshId{1};
  MeshItem item;
  item.indexCount = 6;
  draws.items.push_back(item);
  scene.courseBlocks.push_back({draws, MeshDraws{}});
  return scene;
}

CommandStream reflectionStream() {
  CommandStream s = streamOf({courseInstance()});
  s.rayTracing.reflections = true;
  s.frame.cameraPosition = {0.0f, 0.0f, 2.0f, 1.0f};
  LitConstants lit;
  lit.mode = ENV_MODE_SKY_ONLY;
  lit.decal = 1;
  lit.skyTexture = 0;
  lit.map = {0.0f, 1.0f, 0.0f, 0.0f};
  lit.rtOwner = rtOwnerOf(RtKind::Car, 0, 0);
  s.constants.push_back(lit);
  Draw d;
  d.mesh = MeshId{0};
  d.indexCount = 6;
  d.material = MaterialId{0};
  d.transform = 0;
  d.constants = 0;
  s.draws[static_cast<std::size_t>(PassKind::CarEnvironment)].push_back(d);
  return s;
}

void testReflection(rhi::Device& device) {
  const SceneTargets targets = makeSceneTargets(device, kSize, kSize);
  for (const bool angled : {true, false}) {
    const Scene scene = reflectionScene(angled);
    Executor executor(device, scene, 2);
    executor.enableRayTracing(scene, RtOptions{true, 1, false, true});
    CHECK(submits(device, executor, reflectionStream(), targets));
    const std::vector<std::uint8_t> image = readColourRgba8(device, *targets.colour);
    const std::uint8_t* centre = &image[(std::size_t{kSize / 2} * kSize + kSize / 2) * 4];
    std::printf("    reflection %s: centre pixel %u %u %u\n", angled ? "angled (a hit)" : "square on (a miss)", centre[0], centre[1], centre[2]);
    if (angled) CHECK(centre[0] > 100 && centre[2] < 60);   // the wall's red
    else CHECK(centre[0] < 30 && centre[2] > 200);          // the sky's blue
  }
}

void testRefusals(Executor& executor, const CommandStream& good) {
  CHECK(executor.check(good).ok());
  CommandStream empty = good;
  empty.rayTracing.instances.clear();
  CHECK(!executor.check(empty).ok());   // asks for ray tracing and holds nothing
  CommandStream missing = good;
  RtInstance prop;
  prop.kind = RtKind::Prop;
  prop.object = 9;
  missing.rayTracing.instances = {prop};
  const core::Status refused = executor.check(missing);
  CHECK(!refused.ok() && refused.error.find("no geometry") != std::string::npos);   // an instance with nothing to trace is the stream's mistake, said with its key
  CommandStream many = good;
  many.rayTracing.instances.push_back(courseInstance());
  many.rayTracing.instances.push_back(courseInstance());
  CHECK(!executor.check(many).ok());   // over the structure's capacity
}

int runOn(std::size_t adapter) {
  rhi::DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::Backend::D3D12, options);
  } catch (const rhi::Error& e) {
    const bool unsupported = e.code == rhi::kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? 77 : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  if (!device->caps().rayQuery) {
    std::printf("  SKIP: no inline ray queries\n");
    return 77;
  }
  const int failuresBefore = g_failures;
  try {
    const Scene scene = tinyScene();
    Executor executor(*device, scene, 2);
    const SceneTargets targets = makeSceneTargets(*device, kSize, kSize);
    const CommandStream stream = streamOf({courseInstance()});

    CHECK(!executor.check(stream).ok() && executor.rayTracingStats() == nullptr);   // no ray-traced world yet: refused, not ignored
    executor.enableRayTracing(scene, RtOptions{true, 1});
    const RtBuildStats* stats = executor.rayTracingStats();
    CHECK(stats != nullptr);
    if (stats == nullptr) return 1;
    CHECK(stats->structures == 1 && stats->geometries == 1 && stats->triangles == 2u * kGrid * kGrid);
    CHECK(stats->compacted == 1 && stats->finalBytes < stats->prebuildBytes);   // the build and the compaction ran: the result is smaller
    std::printf("    structure %llu -> %llu bytes, build %.3f ms, compaction %.3f ms\n", static_cast<unsigned long long>(stats->prebuildBytes), static_cast<unsigned long long>(stats->finalBytes), stats->buildGpuMs, stats->compactGpuMs);
    testRefusals(executor, stream);
    {   // RT3 review B2: the room for the lit constants holds the draws' and the ray tracing's copies (cars, the props', every scenery part), and no more
      constexpr std::size_t room = 2 * (view::kMaxCars + 1 + 64 * 5);
      CommandStream full = stream;
      full.constants.resize(room);
      CHECK(executor.check(full).ok());
      full.constants.resize(room + 1);
      CHECK(!executor.check(full).ok());
    }

    executor.setRayTracingDebug(RtDebugView::Instance);   // the structure is the plane: the middle ray hits it, the corner ray misses
    CHECK(submits(*device, executor, stream, targets));
    const std::shared_ptr<rhi::Texture> picture = executor.rayTracingDebugPicture();
    CHECK(picture != nullptr);
    if (picture != nullptr) {
      const std::vector<std::uint8_t> image = readTexture(*device, *picture);
      const auto pixel = [&](std::uint32_t x, std::uint32_t y) { return &image[(std::size_t{y} * kSize + x) * 4]; };
      CHECK(pixel(0, 0)[0] == 5 && pixel(0, 0)[1] == 5 && pixel(0, 0)[2] == 15);                          // a miss
      CHECK(pixel(8, 8)[0] != 5 || pixel(8, 8)[1] != 5 || pixel(8, 8)[2] != 15);                          // a hit of the course (kind 0)
    }
    CHECK(submits(*device, executor, stream, targets, 1));   // the other unit has its own structure and picture

    {   // RT M4: the Classes view. Without a palette a hit is olive (no data); with one it is the material's colour (red here), dimmed by at most the distance cue (35 %); a miss is as before.
      const auto hitAndMiss = [&](std::uint8_t (&hit)[3], std::uint8_t (&miss)[3]) {
        CHECK(submits(*device, executor, stream, targets));
        const std::shared_ptr<rhi::Texture> classes = executor.rayTracingDebugPicture();
        CHECK(classes != nullptr);
        if (classes == nullptr) return;
        const std::vector<std::uint8_t> image = readTexture(*device, *classes);
        for (int c = 0; c < 3; ++c) {
          hit[c] = image[(std::size_t{8} * kSize + 8) * 4 + static_cast<std::size_t>(c)];
          miss[c] = image[static_cast<std::size_t>(c)];
        }
      };
      std::uint8_t hit[3] = {}, miss[3] = {};
      executor.setRayTracingDebug(RtDebugView::Classes);
      hitAndMiss(hit, miss);
      CHECK(hit[0] == 128 && hit[1] == 128 && hit[2] == 0 && miss[0] == 5 && miss[1] == 5 && miss[2] == 15);   // olive, undimmed
      executor.setRayTracingDebug(RtDebugView::Classes, std::vector<std::uint32_t>(scene.materials.size(), 0xFF0000FFu));   // RGBA8: red
      hitAndMiss(hit, miss);
      CHECK(hit[0] >= 160 && hit[1] == 0 && hit[2] == 0 && miss[0] == 5 && miss[2] == 15);
      executor.setRayTracingDebug(RtDebugView::Instance);
    }

    // Replacing the world under frames in flight: the old one is retired, the new one is whole.
    executor.enableRayTracing(scene, RtOptions{true, 1});
    CHECK(submits(*device, executor, stream, targets));
    {
      StagedScene staged(*device, scene, kTextureRingBytes, false, nullptr, RtOptions{true, 1});
      const auto start = std::chrono::steady_clock::now();
      executor.replaceScene(staged);
      std::printf("    replaceScene with its ray-traced world: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    CHECK(executor.rayTracingStats() != nullptr);
    CHECK(submits(*device, executor, stream, targets));
    // The staged hand-over (RT2): the structures made on another thread (the loader's), the builds in slices with no wait once the copies are in, the swap when they are done; and a staged scene dropped part way
    // (its structures made, its builds begun) retires what it submitted after its own fences, with the debug layer on.
    {
      std::unique_ptr<StagedScene> staged;
      std::thread loader([&] { staged = std::make_unique<StagedScene>(*device, scene, kTextureRingBytes, false, nullptr, RtOptions{true, 1}); });
      loader.join();
      executor.uploadRest(*staged);
      executor.stepRayTracing(*staged, 0.0001);   // (a slice of at least one structure, no wait)
      int steps = 1;
      while (!executor.stepRayTracing(*staged, 0.0001) && steps < 1000) {
        ++steps;
        device->flush();   // (the GPU passes the builds)
      }
      std::printf("    stepped %d\n", steps);
      CHECK(steps < 1000);
      executor.replaceScene(*staged);
      CHECK(executor.rayTracingStats() != nullptr && executor.rayTracingStats()->structures == 1);
      CHECK(submits(*device, executor, stream, targets));
    }
    {
      StagedScene dropped(*device, scene, kTextureRingBytes, false, nullptr, RtOptions{true, 1});
      executor.uploadRest(dropped);
      executor.stepRayTracing(dropped, 0.0001);   // (the builds are submitted: the scene is dropped under them)
    }
    {
      StagedScene unbegun(*device, scene, kTextureRingBytes, false, nullptr, RtOptions{true, 1});   // (structures made and never built)
    }
    device->flush();
    CHECK(submits(*device, executor, stream, targets));
    {
      StagedScene staged(*device, scene);   // no options: the scene in place has no ray-traced world, and the old one is retired
      const auto start = std::chrono::steady_clock::now();
      executor.replaceScene(staged);
      std::printf("    replaceScene without: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    }
    CHECK(executor.rayTracingStats() == nullptr);
    CHECK(!executor.check(stream).ok());
    executor.enableRayTracing(scene, RtOptions{true, 1});
    executor.enableRayTracing(scene, RtOptions{false, 1});   // off: dropped
    CHECK(executor.rayTracingStats() == nullptr);
    device->flush();
    testReflection(*device);
  } catch (const rhi::Error& e) {
    std::printf("    ERROR: %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0);   // (a crash under the debug layer still shows how far the test got)
  const std::vector<std::string> adapters = rhi::Device::adapters();
  int worst = 77;
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter %zu:\n", i);
    const int code = runOn(i);
    if (code == 1) worst = 1;
    if (code == 0 && worst == 77) worst = 0;
  }
  std::printf(worst == 0 ? "rt_gpu: ok\n" : "rt_gpu: not ok or skipped\n");
  return worst;
}

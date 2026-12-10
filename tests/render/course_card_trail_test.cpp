// The course card's trail pass (src/render/menu_trail, docs/status/k8/u6-course-card-trail.md) on the GPU, on every hardware adapter, with the D3D12 debug layer on: the buffers are shown through the HUD pass's bound
// pictures and read back. Checked: black before the first tick; the tint is the GS's whole-byte blend `Cd + ((Cs - Cd) * As >> 7)` tick after tick (a negative step rounds down); a draw that is not a new tick leaves
// the buffers as they were; B's triangles test the GS z GEQUAL against the tint's z of 1 (a nearer one stays, a farther one and one at z 0 do not draw); a layer naming a picture nobody bound is refused.
// Exit codes: 0 passed, 1 a check failed or the device was lost, 77 nothing could run.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/hud/hud_art.h"
#include "render/execute/readback.h"
#include "render/frontend/course_card_trail.h"
#include "render/hud_pass/hud_pass.h"
#include "render/hud_pass/scale/hud_scale.h"
#include "render/menu_trail/course_card_trail_pass.h"
#include "render/post/hud_target.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;
namespace assets = kamata::assets;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (0)

constexpr std::uint32_t kWidth = 640, kHeight = 448;   // the HUD layer at scale 1: the screen shown 597 wide, centred

struct Pixel {
  int r, g, b, a;
};

// The HUD target's pixel showing the layer's point (x, y) of the 640 x 448 screen.
Pixel shown(const std::vector<std::uint8_t>& image, float x, float y) {
  const float shownWidth = static_cast<float>(kHeight) * 4.0f / 3.0f;
  const auto px = static_cast<std::uint32_t>((static_cast<float>(kWidth) - shownWidth) / 2.0f + x * shownWidth / 640.0f);
  const auto py = static_cast<std::uint32_t>(y);
  const std::size_t i = (std::size_t{py} * kWidth + px) * 4;
  return {image[i], image[i + 1], image[i + 2], image[i + 3]};
}

// A layer that shows one bound picture over the whole screen, as it is (opaque).
Layer2d showing(TextureId picture) {
  Layer2d layer;
  Quad2d q;
  q.width = kLayer2dWidth;
  q.height = kLayer2dHeight;
  q.texture = picture;
  q.blend = Blend2d::Opaque;
  q.filter = Filter2d::Point;
  layer.quads.push_back(q);
  return layer;
}

std::uint32_t word(int r, int g, int b, int a) { return static_cast<std::uint32_t>(r) | static_cast<std::uint32_t>(g) << 8 | static_cast<std::uint32_t>(b) << 16 | static_cast<std::uint32_t>(a) << 24; }

CourseCardTrailTriangle square(float x0, float y0, float x1, float y1, std::uint32_t z, std::uint32_t colour, bool second) {   // half of a square: the triangle below its diagonal, or the one above
  CourseCardTrailTriangle t;
  if (!second) t.corners = {{{x0, y0, z, colour}, {x1, y0, z, colour}, {x0, y1, z, colour}}};
  else t.corners = {{{x1, y0, z, colour}, {x1, y1, z, colour}, {x0, y1, z, colour}}};
  return t;
}

void run(rhi::Device& device) {
  CourseCardTrailPass trail(device, 1);
  HudPass hud(device, std::vector<assets::HudSheet>{}, 1);
  const auto target = makeHudTarget(device, kWidth, kHeight);
  const std::uint32_t scale = hudLayerScale(kHeight);
  // One draw: the tick's record (advanced when `advance`), then buffer `picture` shown and read back.
  const auto frame = [&](const CourseCardTrail* record, TextureId picture) {
    rhi::CommandList* cl = device.begin();
    if (record != nullptr) CHECK(trail.advance(*cl, *record, scale, 0).ok());
    const auto bound = trail.bind(*cl, scale, kLayer2dWidth);
    CHECK(hud.record(*cl, *target, showing(picture), 0, bound).ok());
    device.wait(device.submit(cl));
    return readTexture(device, *target);
  };

  std::printf("    black before the first tick\n");
  const auto first = frame(nullptr, kBoundPicture0);
  const Pixel black = shown(first, 320, 224);
  CHECK(black.r == 0 && black.g == 0 && black.b == 0 && black.a == 255);

  std::printf("    the tint, in whole bytes\n");
  CourseCardTrail tick;
  tick.drawn = true;
  tick.a.tint = word(100, 40, 0, 65);
  tick.b.tint = word(0, 0, 0, 65);
  const Pixel one = shown(frame(&tick, kBoundPicture0), 320, 224);   // 0 + (100 * 65 >> 7) = 50, 0 + (40 * 65 >> 7) = 20
  CHECK(one.r == 50 && one.g == 20 && one.b == 0);
  const Pixel two = shown(frame(&tick, kBoundPicture0), 320, 224);   // 50 + (50 * 65 >> 7) = 75, 20 + (20 * 65 >> 7) = 30
  CHECK(two.r == 75 && two.g == 30 && two.b == 0);
  std::printf("    a draw between ticks leaves the buffers\n");
  for (int i = 0; i < 4; ++i) {
    const Pixel again = shown(frame(nullptr, kBoundPicture0), 320, 224);
    CHECK(again.r == 75 && again.g == 30);
  }
  CourseCardTrail down;
  down.drawn = true;
  down.a.tint = word(0, 0, 0, 65);   // 75 + (-75 * 65 >> 7) = 75 - 39 = 36: the shift rounds down
  const Pixel lower = shown(frame(&down, kBoundPicture0), 320, 224);
  CHECK(lower.r == 36 && lower.g == 30 - 16);   // 30 + (-30 * 65 >> 7) = 30 - 16

  std::printf("    B's triangles test the GS z, GEQUAL\n");
  CourseCardTrail tested;
  tested.drawn = true;
  tested.b.tint = word(0, 0, 0, 0);   // no tint: B stays black, z 1
  const std::uint32_t red = word(255, 0, 0, 0x80), green = word(0, 255, 0, 0x80), blue = word(0, 0, 255, 0x80);
  for (const bool second : {false, true}) tested.b.triangles.push_back(square(100, 100, 300, 300, 10, red, second));     // z 10
  for (const bool second : {false, true}) tested.b.triangles.push_back(square(100, 100, 300, 300, 5, green, second));    // farther: fails
  for (const bool second : {false, true}) tested.b.triangles.push_back(square(400, 100, 500, 300, 0, blue, second));     // z 0 against the tint's 1: fails
  for (const bool second : {false, true}) tested.b.triangles.push_back(square(400, 320, 500, 400, 1, blue, second));     // z 1: ties, drawn
  const auto b = frame(&tested, kBoundPicture1);
  const Pixel kept = shown(b, 200, 200), zero = shown(b, 450, 200), tie = shown(b, 450, 360);
  CHECK(kept.r == 255 && kept.g == 0);
  CHECK(zero.r == 0 && zero.g == 0 && zero.b == 0);
  CHECK(tie.b == 255);

  std::printf("    a picture nobody bound is refused\n");
  rhi::CommandList* cl = device.begin();
  CHECK(!hud.record(*cl, *target, showing(kBoundPicture1), 0).ok());
  device.wait(device.submit(cl));
}

int runOn(std::size_t adapter) {
  rhi::DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), options);
  } catch (const rhi::Error& e) {
    const bool unsupported = e.code == rhi::kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? 77 : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  const int before = g_failures;
  try {
    run(*device);
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("    ERROR: %s%s\n", e.what(), e.deviceLost ? " (the device was lost)" : "");
    return 1;
  }
  return g_failures == before ? 0 : 1;
}

}  // namespace

int main() {
  const std::vector<std::string> adapters = rhi::Device::adapters();
  if (adapters.empty()) {
    std::printf("no hardware adapter\n");
    return 77;
  }
  int worst = 77;
  bool anyRan = false;
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter %zu:\n", i);
    const int code = runOn(i);
    if (code == 1) worst = 1;
    if (code == 0) {
      anyRan = true;
      if (worst == 77) worst = 0;
    }
  }
  std::printf(anyRan && worst == 0 ? "course_card_trail_gpu: ok\n" : "course_card_trail_gpu: not ok or skipped\n");
  return worst;
}

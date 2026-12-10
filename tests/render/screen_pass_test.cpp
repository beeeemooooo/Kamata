// The pass that draws a screen outside the race (src/render/screen_pass) on the GPU, on every hardware adapter, with the D3D12 debug layer on: a draw list made here drawn into the screen's picture
// and shown on an offscreen output, read back and checked at hand-chosen pixels. A picture starts from black; a rectangle is laid over by its alpha, added by it, or multiplies what is under it by it
// (above one too); a corner's colour is shaded across the primitive; a picture multiplies the colour and is read at the nearest texel or blended, held at its edge or repeated, and in perspective by
// the corners' q; the picture is shown 4:3 and centred on a wider output; a draw the pass cannot take is refused; the recorder draws on outputs of two sizes. Exit codes: 0 passed, 1 a check failed
// or the device was lost, 77 nothing could run (as the executor's test).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "render/execute/readback.h"
#include "render/frontend/screen_draw.h"
#include "render/screen_pass/screen_pass.h"
#include "render/screen_pass/screen_recorder.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;

namespace {

int g_failures = 0;
#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      std::printf("    FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                   \
    }                                                                 \
  } while (0)

// The output is 640 x 480: the picture (640 x 448, shown 4:3 at the output's height) is 640 wide there, so a screen pixel is one column; a screen row is 480 / 448 output rows, so a row is checked at
// the middle of the screen row's.
constexpr std::uint32_t kWidth = 640, kHeight = 480;
std::uint32_t rowOf(float row) { return static_cast<std::uint32_t>((row + 0.5f) * static_cast<float>(kHeight) / kScreenHeight); }

struct Pixel {
  int r, g, b, a;
};
Pixel at(const std::vector<std::uint8_t>& image, std::uint32_t x, std::uint32_t y, std::uint32_t width = kWidth) {
  const std::size_t i = (std::size_t{y} * width + x) * 4;
  return {image[i], image[i + 1], image[i + 2], image[i + 3]};
}
bool is(const Pixel& p, int r, int g, int b, int tolerance = 2) { return std::abs(p.r - r) <= tolerance && std::abs(p.g - g) <= tolerance && std::abs(p.b - b) <= tolerance && p.a == 255; }

// Image 0: 4 x 4 texels, the left half red and the right half green, opaque. Image 1: 2 x 2 white texels of alpha 0, 255 across the top and 255, 0 below.
std::vector<std::uint8_t> halves() {
  std::vector<std::uint8_t> rgba;
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      const bool left = x < 2;
      rgba.insert(rgba.end(), {static_cast<std::uint8_t>(left ? 255 : 0), static_cast<std::uint8_t>(left ? 0 : 255), 0, 255});
    }
  }
  return rgba;
}
std::vector<std::uint8_t> checks() { return {255, 255, 255, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0}; }

ScreenQuad textured(float x0, float y0, float x1, float y1, std::uint32_t image, float s0, float s1) {
  ScreenQuad quad = screenFill(x0, y0, x1, y1, 1.0f, 1.0f, 1.0f, 1.0f);
  quad.image = image;
  const float ss[2] = {s0, s1}, ts[2] = {0.0f, 1.0f};
  for (std::size_t i = 0; i < 4; ++i) quad.corners[i].s = ss[i & 1], quad.corners[i].t = ts[i >> 1];
  return quad;
}

struct Rig {
  rhi::Device& device;
  std::vector<std::vector<std::uint8_t>> texels;
  std::unique_ptr<ScreenPass> pass;
  std::shared_ptr<rhi::Texture> output;

  Rig(rhi::Device& d, std::uint32_t width, std::uint32_t height) : device(d) {
    texels.push_back(halves());
    texels.push_back(checks());
    const PictureView views[] = {{4, 4, texels[0]}, {2, 2, texels[1]}};
    pass = std::make_unique<ScreenPass>(device, views, 1);
    output = makeOutput(device, width, height);
  }

  static std::shared_ptr<rhi::Texture> makeOutput(rhi::Device& device, std::uint32_t width, std::uint32_t height) {
    rhi::TextureDesc desc;
    desc.fmt = rhi::Format::RGBA8Unorm;
    desc.w = width;
    desc.h = height;
    desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
    desc.name = "screen test output";
    return device.createTexture(desc);
  }

  // One picture drawn and read back (`ok` false when the pass refused it).
  std::vector<std::uint8_t> draw(const ScreenDraw& list, bool* ok = nullptr) {
    rhi::CommandList* cl = device.begin();
    const kamata::core::Status status = pass->record(*cl, list, *output, 0);
    device.wait(device.submit(cl));
    if (ok) *ok = status.ok();
    else CHECK(status.ok());
    return readTexture(device, *output);
  }
};

void run(rhi::Device& device) {
  Rig rig(device, kWidth, kHeight);

  // An output narrower than 4:3 (D202, K10 B6): the whole 640 x 448 picture is kept and letterboxed, not cropped: white across the output's whole width in the shown rows (360 high at 480 wide, from row 220 to 580 of
  // 800), black above and below.
  {
    Rig narrow(device, 480, 800);
    ScreenDraw white;
    white.quads.push_back(screenFill(0.0f, 0.0f, 640.0f, 448.0f, 1.0f, 1.0f, 1.0f, 1.0f));
    const auto picture = narrow.draw(white);
    CHECK(is(at(picture, 0, 400, 480), 255, 255, 255) && is(at(picture, 479, 400, 480), 255, 255, 255) && is(at(picture, 240, 224, 480), 255, 255, 255) && is(at(picture, 240, 576, 480), 255, 255, 255));
    CHECK(is(at(picture, 240, 100, 480), 0, 0, 0) && is(at(picture, 0, 215, 480), 0, 0, 0) && is(at(picture, 240, 585, 480), 0, 0, 0) && is(at(picture, 479, 700, 480), 0, 0, 0));
  }

  // Nothing drawn is black and opaque. A rectangle over it; a second laid over the first by half; one added; one that multiplies.
  auto image = rig.draw(ScreenDraw{});
  CHECK(is(at(image, 320, 240), 0, 0, 0));
  ScreenDraw blends;
  blends.quads.push_back(screenFill(100.0f, 100.0f, 300.0f, 300.0f, 200.0f / 255.0f, 100.0f / 255.0f, 0.0f, 1.0f));
  blends.quads.push_back(screenFill(100.0f, 100.0f, 150.0f, 300.0f, 0.0f, 0.0f, 1.0f, 0.5f));                       // over, by half: (100, 50, 128)
  blends.quads.push_back(screenFill(150.0f, 100.0f, 200.0f, 300.0f, 0.0f, 100.0f / 255.0f, 1.0f, 0.5f, ScreenBlend::Add));   // added by half: (200, 150, 128)
  blends.quads.push_back(screenFill(200.0f, 100.0f, 250.0f, 300.0f, 1.0f, 1.0f, 1.0f, 0.5f, ScreenBlend::Multiply));          // half of what is under: (100, 50, 0)
  blends.quads.push_back(screenFill(250.0f, 100.0f, 300.0f, 300.0f, 1.0f, 1.0f, 1.0f, 1.25f, ScreenBlend::Multiply));         // a quarter more: (250, 125, 0)
  blends.quads.push_back(screenFill(250.0f, 200.0f, 300.0f, 300.0f, 1.0f, 1.0f, 1.0f, 2.0f, ScreenBlend::Multiply));          // and twice that, held at white: (255, 250, 0)
  image = rig.draw(blends);
  CHECK(is(at(image, 125, rowOf(150)), 100, 50, 128) && is(at(image, 175, rowOf(150)), 200, 150, 128) && is(at(image, 225, rowOf(150)), 100, 50, 0));
  CHECK(is(at(image, 275, rowOf(150)), 250, 125, 0) && is(at(image, 275, rowOf(250)), 255, 250, 0));
  CHECK(is(at(image, 99, rowOf(150)), 0, 0, 0) && is(at(image, 300, rowOf(150)), 0, 0, 0) && is(at(image, 200, rowOf(98)), 0, 0, 0) && is(at(image, 200, rowOf(301)), 0, 0, 0));

  // The subtracting blend takes the colour times the alpha from what is under, held at black; primitives that read the picture so far in a row all read it as it was before them (a grey of 100 read at twice its colour and laid over
  // by half: 100 + 0.5 * (200 - 100) = 150, and again 150 + 0.5 * (200 - 150) = 175); the clip leaves the rows outside it black.
  ScreenDraw feedback;
  feedback.clipTop = 100.0f;
  feedback.clipBottom = 300.0f;
  feedback.quads.push_back(screenFill(0.0f, 0.0f, 640.0f, 448.0f, 100.0f / 255.0f, 100.0f / 255.0f, 100.0f / 255.0f, 1.0f));
  feedback.quads.push_back(screenFill(0.0f, 0.0f, 100.0f, 448.0f, 1.0f, 1.0f, 1.0f, 0.25f, ScreenBlend::Subtract));   // 100 - 255 * 0.25 = 36
  for (int i = 0; i < 2; ++i) {
    ScreenQuad again = screenFill(200.0f, 0.0f, 640.0f, 448.0f, 2.0f, 2.0f, 2.0f, 0.5f);
    for (std::size_t c = 0; c < 4; ++c) again.corners[c].s = again.corners[c].x / 640.0f, again.corners[c].t = again.corners[c].y / 448.0f;
    again.image = kDrawnScreenImage;
    feedback.quads.push_back(again);
  }
  image = rig.draw(feedback);
  CHECK(is(at(image, 50, rowOf(200)), 36, 36, 36, 2) && is(at(image, 150, rowOf(200)), 100, 100, 100, 2) && is(at(image, 400, rowOf(200)), 175, 175, 175, 3));
  CHECK(is(at(image, 400, rowOf(50)), 0, 0, 0) && is(at(image, 400, rowOf(350)), 0, 0, 0));

  // A corner's colour and alpha are shaded across the primitive: a ramp of alpha from one at the top to nothing at the bottom, over white.
  ScreenDraw ramp;
  ramp.quads.push_back(screenFill(0.0f, 0.0f, 640.0f, 448.0f, 1.0f, 1.0f, 1.0f, 1.0f));
  ScreenQuad shade = screenFill(0.0f, 100.0f, 640.0f, 300.0f, 0.0f, 0.0f, 0.0f, 1.0f);
  shade.corners[2].alpha = shade.corners[3].alpha = 0.0f;
  ramp.quads.push_back(shade);
  image = rig.draw(ramp);
  // (An output row is 448 / 480 of a screen row, so a pixel is checked a little inside the ramp and with the slope's allowance.)
  CHECK(is(at(image, 320, rowOf(102)), 3, 3, 3, 4) && is(at(image, 320, rowOf(200)), 128, 128, 128, 4) && is(at(image, 320, rowOf(297)), 251, 251, 251, 4) && is(at(image, 320, rowOf(303)), 255, 255, 255));

  // A picture multiplies the colour. Read at the nearest texel its halves meet at the middle; blended, the middle is their mean; repeated, a coordinate past one starts again (red), held it stays (green).
  ScreenDraw pictures;
  ScreenQuad point = textured(100.0f, 50.0f, 300.0f, 100.0f, 0, 0.0f, 1.0f);
  point.filter = ScreenFilter::Point;
  pictures.quads.push_back(point);
  pictures.quads.push_back(textured(100.0f, 150.0f, 300.0f, 200.0f, 0, 0.0f, 1.0f));
  ScreenQuad repeated = textured(100.0f, 250.0f, 300.0f, 300.0f, 0, 1.0f, 2.0f);
  repeated.wrap = ScreenWrap::Repeat;
  pictures.quads.push_back(repeated);
  pictures.quads.push_back(textured(100.0f, 350.0f, 300.0f, 400.0f, 0, 1.0f, 2.0f));
  ScreenQuad tinted = textured(400.0f, 50.0f, 500.0f, 100.0f, 0, 0.0f, 0.25f);   // the red half, its colour halved, laid over by half
  tinted.corners[0].red = tinted.corners[1].red = tinted.corners[2].red = tinted.corners[3].red = 0.5f;
  for (ScreenCorner& corner : tinted.corners) corner.alpha = 0.5f;
  pictures.quads.push_back(tinted);
  ScreenQuad holes = textured(400.0f, 150.0f, 500.0f, 250.0f, 1, 0.0f, 1.0f);    // the picture's own alpha: its clear texels leave what is under
  holes.filter = ScreenFilter::Point;
  pictures.quads.push_back(holes);
  image = rig.draw(pictures);
  CHECK(is(at(image, 150, rowOf(75)), 255, 0, 0) && is(at(image, 250, rowOf(75)), 0, 255, 0) && is(at(image, 199, rowOf(75)), 255, 0, 0) && is(at(image, 200, rowOf(75)), 0, 255, 0));
  CHECK(is(at(image, 120, rowOf(175)), 255, 0, 0) && is(at(image, 280, rowOf(175)), 0, 255, 0) && is(at(image, 200, rowOf(175)), 127, 127, 0, 4));
  CHECK(is(at(image, 150, rowOf(275)), 255, 0, 0) && is(at(image, 250, rowOf(275)), 0, 255, 0));
  CHECK(is(at(image, 150, rowOf(375)), 0, 255, 0) && is(at(image, 250, rowOf(375)), 0, 255, 0));
  CHECK(is(at(image, 450, rowOf(75)), 64, 0, 0, 3));
  CHECK(is(at(image, 425, rowOf(175)), 0, 0, 0) && is(at(image, 475, rowOf(175)), 255, 255, 255) && is(at(image, 425, rowOf(225)), 255, 255, 255) && is(at(image, 475, rowOf(225)), 0, 0, 0));

  // In perspective: s runs 0 to 1 across with q 1 at the left and 3 at the right (s is given times q), so the picture's middle (s / q = 0.5) is a quarter of the way across, not halfway.
  ScreenDraw perspective;
  ScreenQuad tilted = textured(0.0f, 100.0f, 400.0f, 200.0f, 0, 0.0f, 1.0f);
  tilted.filter = ScreenFilter::Point;
  for (std::size_t i = 0; i < 4; ++i) {
    const float q = (i & 1) != 0 ? 3.0f : 1.0f;
    tilted.corners[i].s *= q, tilted.corners[i].t *= q, tilted.corners[i].q = q;
  }
  perspective.quads.push_back(tilted);
  image = rig.draw(perspective);
  CHECK(is(at(image, 90, rowOf(150)), 255, 0, 0) && is(at(image, 110, rowOf(150)), 0, 255, 0) && is(at(image, 300, rowOf(150)), 0, 255, 0));

  // A draw that names an image the pass does not hold is refused, and the next draw is as if it had not been.
  ScreenDraw stray;
  stray.quads.push_back(textured(0.0f, 0.0f, 10.0f, 10.0f, 2, 0.0f, 1.0f));
  bool ok = true;
  rig.draw(stray, &ok);
  CHECK(!ok);
  image = rig.draw(blends);
  CHECK(is(at(image, 125, rowOf(150)), 100, 50, 128));

  // On an output wider than 4:3 the picture is shown at the output's height and centred, black at the sides.
  Rig wide(device, 960, kHeight);
  ScreenDraw whole;
  whole.quads.push_back(screenFill(0.0f, 0.0f, 640.0f, 448.0f, 1.0f, 0.0f, 0.0f, 1.0f));
  image = wide.draw(whole);
  CHECK(is(at(image, 480, 240, 960), 255, 0, 0) && is(at(image, 165, 240, 960), 255, 0, 0) && is(at(image, 795, 240, 960), 255, 0, 0) && is(at(image, 155, 240, 960), 0, 0, 0) && is(at(image, 805, 240, 960), 0, 0, 0));
}

// The recorder: a picture on an output, then on one twice the size (the pass makes its picture again), then a refused draw that leaves nothing open.
void recorder(rhi::Device& device) {
  const std::vector<std::uint8_t> texels = halves();
  const PictureView views[] = {{4, 4, texels}};
  ScreenRecorder recorder(device, views);
  const auto small = Rig::makeOutput(device, kWidth, kHeight), large = Rig::makeOutput(device, 2 * kWidth, 2 * kHeight);
  ScreenDraw draw;
  draw.quads.push_back(screenFill(100.0f, 100.0f, 200.0f, 200.0f, 0.0f, 0.0f, 1.0f, 1.0f));
  const auto first = recorder.draw(draw, *small, rhi::UseCopySrc);
  CHECK(first.ok());
  device.wait(first.value);
  auto image = readTexture(device, *small);
  CHECK(is(at(image, 150, rowOf(150)), 0, 0, 255) && is(at(image, 250, rowOf(150)), 0, 0, 0));
  for (int i = 0; i < 3; ++i) {   // more pictures than slots
    const auto again = recorder.draw(draw, *large, rhi::UseCopySrc);
    CHECK(again.ok());
    device.wait(again.value);
  }
  image = readTexture(device, *large);
  CHECK(is(at(image, 300, 2 * rowOf(150) + 1, 2 * kWidth), 0, 0, 255) && is(at(image, 500, 2 * rowOf(150) + 1, 2 * kWidth), 0, 0, 0));
  ScreenDraw stray;
  stray.quads.push_back(textured(0.0f, 0.0f, 10.0f, 10.0f, 5, 0.0f, 1.0f));
  CHECK(!recorder.draw(stray, *small, rhi::UseCopySrc).ok());
  const auto after = recorder.draw(draw, *small, rhi::UseCopySrc);
  CHECK(after.ok());
  device.wait(after.value);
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
    recorder(*device);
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
  std::printf(anyRan && worst == 0 ? "screen_pass_gpu: ok\n" : "screen_pass_gpu: not ok or skipped\n");
  return worst;
}

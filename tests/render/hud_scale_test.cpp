// How the 2D layer is scaled to an output (src/render/hud_pass/scale/hud_scale.h): the whole multiple the layer is drawn at for every output size the owner named, the picture's width,
// the edge snap that puts an axis-aligned quad on the layer's pixel grid, and the box taps of the resample (the shader repeats them: render_hud_pass_gpu checks the shader's result).
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <utility>

#include "check.h"
#include "render/hud_pass/scale/hud_scale.h"

using namespace kamata;
using namespace kamata::render;

int g_failures = 0;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

float sum(const BoxTaps& taps) {
  float total = 0.0f;
  for (std::uint32_t i = 0; i < taps.count; ++i) total += taps.weight[i];
  return total;
}

void theScaleIsTheWholeMultipleThatOnlyReduces() {
  // The sizes of the owner's list: height -> k.
  CHECK(hudLayerScale(448) == 1);    // 597 x 448 and 640 x 448: the game's own resolution
  CHECK(hudLayerScale(960) == 3);    // 1280 x 960: 2.14 rows to a layer row
  CHECK(hudLayerScale(1080) == 3);   // 1920 x 1080 and 2560 x 1080
  CHECK(hudLayerScale(1440) == 4);   // 3440 x 1440
  CHECK(hudLayerScale(2160) == 5);   // 3840 x 2160
  CHECK(hudLayerScale(449) == 2 && hudLayerScale(896) == 2 && hudLayerScale(897) == 3);   // the border of every step
  CHECK(hudLayerScale(1) == 1 && hudLayerScale(224) == 1 && hudLayerScale(0) == 1);       // a short output still draws at k = 1 and reduces
  for (std::uint32_t h = 449; h <= 4400; h += 7) {
    const std::uint32_t k = hudLayerScale(h);
    CHECK(448 * k >= h && 448 * (k - 1) < h);   // never an enlargement, and the smallest multiple that is none
  }
}

void thePictureIsAsWideAsTheLayerTimesK() {
  CHECK(hudLayerPictureWidth(640.0f, 1) == 640 && hudLayerPictureWidth(640.0f, 3) == 1920);
  const std::uint32_t wide = hudLayerPictureWidth(480.0f * 16.0f / 9.0f, 3);
  CHECK(wide == 2560 || wide == 2561);                                                             // 16:9: 853.33 units, 2,560 pixels at k = 3 (a float's last bit may round it up)
  CHECK(hudLayerPictureWidth(480.0f * 21.0f / 9.0f, 2) == 2240);                                   // 21:9: 1,120 units
  CHECK(hudLayerPictureWidth(853.4f, 1) == 854);                                                    // rounded up: a part of a pixel is a pixel
}

void anEdgeSnapsToTheNearestLayerPixelAndAHalfGoesDown() {
  CHECK(hudSnapEdge(10.0f) == 10.0f && hudSnapEdge(10.4f) == 10.0f && hudSnapEdge(10.6f) == 11.0f);
  CHECK(hudSnapEdge(10.5f) == 10.0f && hudSnapEdge(-10.5f) == -11.0f && hudSnapEdge(-10.6f) == -11.0f);   // the pixel-centre rule at k = 1: a centre on the edge is inside
  CHECK(hudSnapEdge(0.0f) == 0.0f && hudSnapEdge(106.667f) == 107.0f);
}

void aRectangleSnapsEdgeByEdgeAndKeepsItsSize() {
  const HudRect moved = hudSnapRect({106.667f, 20.25f, 40.0f, 12.0f});   // an anchored quad: the offset (853.33 - 640) / 2 is not whole
  CHECK(moved.x == 107.0f && moved.y == 20.0f && moved.width == 40.0f && moved.height == 12.0f);
  const HudRect stretched = hudSnapRect({0.0f, 5.0f, 853.3f, 1.0f});   // a stretched rule: its far edge snaps, its near one stays
  CHECK(stretched.x == 0.0f && stretched.width == 853.0f);
  const HudRect mirrored = hudSnapRect({50.2f, 30.0f, -10.0f, -4.0f});   // a negative size extends left and up
  CHECK(mirrored.x == 50.0f && mirrored.width == -10.0f && mirrored.y == 30.0f && mirrored.height == -4.0f);
  const HudRect thin = hudSnapRect({10.2f, 10.2f, 0.3f, 0.3f});   // a thin rule never vanishes
  CHECK(thin.width == 1.0f && thin.height == 1.0f);
  const HudRect none = hudSnapRect({3.0f, 3.0f, 0.0f, 0.0f});     // no size stays none
  CHECK(none.width == 0.0f && none.height == 0.0f);
}

void theBoxTapsCoverTheFootprintExactly() {
  // k = 1, the layer's 640 over 597 output pixels: 1.072 source pixels to an output pixel.
  const float step = 640.0f / 597.0f;
  for (std::int32_t i = 0; i < 597; i += 13) {
    const BoxTaps t = hudBoxTaps(static_cast<float>(i) * step, step, 640.0f);
    CHECK(t.count >= 1 && t.count <= 3 && near(sum(t), 1.0f));
  }
  // A whole-number ratio: the output pixel is exactly k source pixels, all weighted alike.
  const BoxTaps three = hudBoxTaps(6.0f, 3.0f, 100.0f);
  CHECK(three.first == 6 && three.count == 3 && near(three.weight[0], 1.0f / 3.0f) && near(three.weight[2], 1.0f / 3.0f));
  // A ratio of 1.5 (k = 3 down to 2 output pixels per layer pixel): a footprint on a block border takes a third from one side and two thirds from the other.
  const BoxTaps half = hudBoxTaps(4.5f, 1.5f, 100.0f);   // source pixel 4 by a half, 5 whole: 4.5 to 6.0
  CHECK(half.first == 4 && half.count == 2 && near(half.weight[0], 0.5f / 1.5f) && near(half.weight[1], 1.0f / 1.5f));
  // A footprint inside one pixel takes it whole.
  const BoxTaps inside = hudBoxTaps(2.2f, 0.5f, 10.0f);
  CHECK(inside.first == 2 && inside.count == 1 && near(inside.weight[0], 1.0f));
}

void aBlockBorderCostsOneOutputPixelAndNoPixelIsSkipped() {
  // A step from colour 0 (source pixels below 30) to colour 1 (30 and above), seen through footprints of 1.4 source pixels: the output along the step takes only the values 0 and 1
  // and the one blend of the pixel that straddles it, never a value outside [0, 1] and never a second blend.
  const float step = 1.4f;
  int blended = 0;
  for (int i = 0; i < 60; ++i) {
    const BoxTaps t = hudBoxTaps(static_cast<float>(i) * step, step, 100.0f);
    float value = 0.0f;
    for (std::uint32_t j = 0; j < t.count; ++j) value += t.weight[j] * ((t.first + static_cast<std::int32_t>(j)) >= 30 ? 1.0f : 0.0f);
    CHECK(value >= 0.0f && value <= 1.0f + 1e-4f);
    if (value > 1e-4f && value < 1.0f - 1e-4f) ++blended;   // (a float at 80 has an ulp of 8e-6: the sums are good to 1e-4)
  }
  CHECK(blended == 1);
}

void theOutsideOfThePictureIsTransparent() {
  const BoxTaps edge = hudBoxTaps(-0.25f, 1.0f, 640.0f);   // a quarter outside on the left
  CHECK(edge.first == 0 && edge.count == 1 && near(edge.weight[0], 0.75f));
  const BoxTaps right = hudBoxTaps(639.5f, 1.0f, 640.0f);
  CHECK(right.first == 639 && right.count == 1 && near(right.weight[0], 0.5f));
  CHECK(hudBoxTaps(-3.0f, 1.0f, 640.0f).count == 0 && hudBoxTaps(700.0f, 1.0f, 640.0f).count == 0);   // wholly outside
  CHECK(hudBoxTaps(0.0f, 0.0f, 640.0f).count == 0 && hudBoxTaps(0.0f, 1.0f, 0.0f).count == 0);      // nothing to take
  const BoxTaps wide = hudBoxTaps(10.0f, 30.0f, 640.0f);   // an output of 15 lines: the footprint is shortened to the taps it may take
  CHECK(wide.count <= kMaxBoxTaps && near(sum(wide), 1.0f));
}

// D202 (K10 B6): an output narrower than 4:3 shows the 640 layer whole, letterboxed, instead of cropping it at the sides.
void aNarrowOutputKeepsTheWholeLayerAndLetterboxesIt() {
  CHECK(near(hudShownHeight(720.0f, 1280.0f, 640.0f), 540.0f));    // a portrait window: 4:3 across the whole width, 370 lines of bar above and below
  CHECK(near(hudShownHeight(1000.0f, 1000.0f, 640.0f), 750.0f));  // square
  CHECK(hudShownHeight(1280.0f, 960.0f, 640.0f) == 960.0f && hudShownHeight(597.0f, 448.0f, 640.0f) == 448.0f);   // exactly 4:3, and the game's own 597 x 448 frame: the whole height
  CHECK(hudShownHeight(1920.0f, 1080.0f, 640.0f) == 1080.0f);      // 16:9 with the 640 layer (4:3 in the middle): the whole height
  for (float aspect = 0.25f; aspect <= 8.0f; aspect += 0.013f) {   // whatever the output, the layer fits inside it, and is cropped by nothing
    const float width = 1000.0f * aspect, height = 1000.0f;
    const float layer = std::fmin(std::fmax(480.0f * aspect, 640.0f), 3200.0f);   // as the producers build it (`kLayer2dWidth` to `kLayer2dMaxWidth`)
    const float shown = hudShownHeight(width, height, layer);
    CHECK(shown <= height && shown > 0.0f);
    CHECK(shown * layer / 480.0f <= width * (1.0f + 1.0f / 256.0f));   // the whole layer is across the output (within the quarter percent that hangs over)
    if (aspect >= 4.0f / 3.0f) CHECK(shown == height);            // within a quarter percent of 4:3 or wider (layer built for it or a 640 one): unchanged
  }
}

// The layer's picture scale follows the limiting dimension (K10 B6): a tall narrow window is not drawn for its height, a wide one is as before.
void theLayerScaleFollowsTheShownHeight() {
  CHECK(hudLayerScaleFor(1080, 1920, 640.0f) == 2);    // portrait 1080 x 1920: shown 810 rows, not 1920 (k = 5)
  CHECK(hudLayerScaleFor(2160, 3840, 640.0f) == 4);    // shown 1620 rows (k = 8 by height)
  CHECK(hudLayerScaleFor(720, 1280, 640.0f) == 2 && hudLayerScaleFor(448, 1000, 640.0f) == 1);
  for (const auto& size : {std::pair<std::uint32_t, std::uint32_t>{597, 448}, {640, 448}, {1280, 960}, {1920, 1080}, {2560, 1080}, {3440, 1440}, {3840, 2160}}) {
    const float layer = std::fmin(std::fmax(480.0f * static_cast<float>(size.first) / static_cast<float>(size.second), 640.0f), 3200.0f);
    CHECK(hudLayerScaleFor(size.first, size.second, layer) == hudLayerScale(size.second));   // the owner's list is unchanged
  }
  for (std::uint32_t w = 200; w <= 3000; w += 113) {   // never above the height's own scale, and the layer picture is never an enlargement of what is shown
    const std::uint32_t k = hudLayerScaleFor(w, 2000, 640.0f);
    CHECK(k <= hudLayerScale(2000) && k >= 1 && 448 * k >= static_cast<std::uint32_t>(hudShownHeight(static_cast<float>(w), 2000.0f, 640.0f)));
  }
}

}  // namespace

int main() {
  theLayerScaleFollowsTheShownHeight();
  aNarrowOutputKeepsTheWholeLayerAndLetterboxesIt();
  theScaleIsTheWholeMultipleThatOnlyReduces();
  thePictureIsAsWideAsTheLayerTimesK();
  anEdgeSnapsToTheNearestLayerPixelAndAHalfGoesDown();
  aRectangleSnapsEdgeByEdgeAndKeepsItsSize();
  theBoxTapsCoverTheFootprintExactly();
  aBlockBorderCostsOneOutputPixelAndNoPixelIsSkipped();
  theOutsideOfThePictureIsTransparent();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

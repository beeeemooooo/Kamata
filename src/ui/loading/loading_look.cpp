#include "ui/loading/loading_look.h"

#include <cmath>
#include <limits>

#include "ui/chip_screen.h"

namespace kamata::ui {

namespace {

constexpr std::int32_t kBiasX = 0x8000, kBiasY = 0x8010;   // the game's bias on a piece's centre and on its corners (`0x2443C0`)
constexpr std::int32_t kAlphaOne = 0x80;

// `0x2D2C40`: a float to an integer toward zero, held to the integer's range.
std::int32_t truncate(float value) {
  constexpr float kLimit = 2147483520.0f;   // the largest float below 2^31
  if (!(value > -kLimit)) return std::numeric_limits<std::int32_t>::min();
  if (!(value < kLimit)) return std::numeric_limits<std::int32_t>::max();
  return static_cast<std::int32_t>(value);
}

struct Size {
  float across, down;
};

// `0x244288` without its last step: the size a piece has at progress `p` above its threshold (p > 0). From the last row's key on, that row's pair; before it, the pair between the row's neighbour and the row, by
// `t = (key - p) / span`. Each step is rounded on its own, in the game's order.
Size sizeAt(const LoadingConstants& constants, float p) {
  const auto& rows = constants.curve;
  const auto& last = rows[kLoadingCurveRows - 1];
  if (last[3] <= p) return {last[0], last[1]};
  std::uint32_t row = 1;
  if (rows[1][3] <= p) {
    row = 2;
    if (rows[2][3] <= p) row = 3;
  }
  const auto& near = rows[row];
  const auto& far = rows[row - 1];
  const float t = (near[3] - p) / near[2];
  const float rest = 1.0f - t;
  return {far[0] * t + near[0] * rest, far[1] * t + near[1] * rest};
}

}  // namespace

view::LoadingLayer loadingLayer(const LoadingConstants& constants, float progress, float scale, std::uint8_t alpha) {
  view::LoadingLayer layer;
  layer.alpha = alpha;
  for (const LoadingPieceWords& piece : constants.pieces) {
    const float p = progress - static_cast<float>(piece.threshold);
    if (!(0.0f < p)) continue;
    const Size base = sizeAt(constants, p);
    const float across = base.across * scale, down = base.down * scale;
    const std::int32_t cx = truncate(scale * static_cast<float>(static_cast<std::int32_t>(piece.centreX) - kBiasX));
    const std::int32_t cy = truncate(scale * static_cast<float>(static_cast<std::int32_t>(piece.centreY) - kBiasY));
    const std::int32_t x0 = (cx + kBiasX) - truncate(across * static_cast<float>(piece.anchorX));
    const std::int32_t y0 = (cy + kBiasY) - truncate(down * static_cast<float>(piece.anchorY));
    const std::int32_t x1 = cx + kBiasX + truncate(across * static_cast<float>(piece.width - piece.anchorX));
    const std::int32_t y1 = cy + kBiasY + truncate(down * static_cast<float>(piece.height - piece.anchorY));
    view::LoadingPiece out;
    out.u0 = static_cast<float>(piece.u) / 16.0f;
    out.v0 = static_cast<float>(piece.v) / 16.0f;
    out.u1 = static_cast<float>(piece.u + piece.width) / 16.0f;
    out.v1 = static_cast<float>(piece.v + piece.height) / 16.0f;
    out.x0 = chipScreenX(static_cast<float>(x0));
    out.y0 = chipScreenY(static_cast<float>(y0));
    out.x1 = chipScreenX(static_cast<float>(x1));
    out.y1 = chipScreenY(static_cast<float>(y1));
    layer.pieces.push_back(out);
  }
  return layer;
}

void fillLoadingPicture(view::LoadingFrame& frame, const LoadingConstants& constants, std::uint32_t counter) {
  const std::int32_t c = static_cast<std::int32_t>(counter);
  frame.counter = counter;
  frame.drawn = true;
  const std::int32_t t = c % kLoadingPeriod;
  frame.layers.push_back(loadingLayer(constants, kLoadingFullProgress, static_cast<float>(t) * constants.scaleStep + constants.scaleBase, static_cast<std::uint8_t>((t << 7) / kLoadingPeriod)));
  // The second layer: C's remainder takes the dividend's sign, so the counters before 59 give 0 or less, and the unsigned comparison of `r - 1` turns them away.
  const std::int32_t r = (c - kLoadingGrowOffset) % kLoadingPeriod;
  if (static_cast<std::uint32_t>(r) - 1u < static_cast<std::uint32_t>(kLoadingGrowTicks)) {
    frame.layers.push_back(loadingLayer(constants, static_cast<float>(kLoadingGrowTicks - r), static_cast<float>(r) * constants.growStep + 1.0f,
                                        static_cast<std::uint8_t>(kAlphaOne - (r << 7) / kLoadingGrowTicks)));
  }
}

}  // namespace kamata::ui

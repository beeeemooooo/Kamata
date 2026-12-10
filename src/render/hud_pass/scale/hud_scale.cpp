#include "render/hud_pass/scale/hud_scale.h"

#include <algorithm>
#include <cmath>

namespace kamata::render {

std::uint32_t hudLayerPictureWidth(float layerWidth, std::uint32_t scale) {
  return static_cast<std::uint32_t>(std::ceil(layerWidth * static_cast<float>(scale)));
}

float hudShownHeight(float outputWidth, float outputHeight, float layerWidth) {
  const float whole = outputWidth * static_cast<float>(kGameScreenShownRows) / layerWidth;
  return whole < outputHeight * (1.0f - 1.0f / 256.0f) ? whole : outputHeight;
}

float hudShownWidth(float outputWidth, float shownHeight, float layerWidth) {
  const float unit = shownHeight / static_cast<float>(kGameScreenShownRows);
  const float wide = layerWidth * unit;
  return (wide < outputWidth && outputWidth - wide < unit) ? outputWidth : wide;
}

std::uint32_t hudLayerScaleFor(std::uint32_t outputWidth, std::uint32_t outputHeight, float layerWidth) {
  const float shown = hudShownHeight(static_cast<float>(outputWidth), static_cast<float>(outputHeight), layerWidth);
  return hudLayerScale(static_cast<std::uint32_t>(std::ceil(shown)));
}

HudRows hudShownRows(float layerTop, float layerBottom, float outputWidth, float outputHeight, float layerWidth) {
  const float shown = hudShownHeight(outputWidth, outputHeight, layerWidth);
  const float perRow = shown / static_cast<float>(kHudLayerRows), offset = (outputHeight - shown) * 0.5f;
  const float top = std::floor(offset + (layerTop - 2.0f) * perRow) - 2.0f, bottom = std::ceil(offset + (layerBottom + 2.0f) * perRow) + 2.0f;
  const float first = std::min(std::max(top, 0.0f), outputHeight), end = std::min(std::max(bottom, 0.0f), outputHeight);
  return end > first ? HudRows{static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(end)} : HudRows{};
}

float hudSnapEdge(float e) {
  return std::ceil(e - 0.5f);
}

HudRect hudSnapRect(const HudRect& rect) {
  const auto axis = [](float origin, float size, float& outOrigin, float& outSize) {
    const float a = hudSnapEdge(origin);
    float b = hudSnapEdge(origin + size);
    if (b == a && size != 0.0f) b = a + (size > 0.0f ? 1.0f : -1.0f);
    outOrigin = a;
    outSize = b - a;
  };
  HudRect out{};
  axis(rect.x, rect.width, out.x, out.width);
  axis(rect.y, rect.height, out.y, out.height);
  return out;
}

BoxTaps hudBoxTaps(float start, float length, float sourceSize) {
  BoxTaps taps;
  if (length <= 0.0f || sourceSize <= 0.0f) return taps;
  const float longest = static_cast<float>(kMaxBoxTaps - 1);
  if (length > longest) {   // shortened around its centre
    start += (length - longest) * 0.5f;
    length = longest;
  }
  const float low = start, high = start + length;
  const float from = std::max(low, 0.0f), to = std::min(high, sourceSize);
  if (to <= from) return taps;
  taps.first = static_cast<std::int32_t>(std::floor(from));
  const std::int32_t last = static_cast<std::int32_t>(std::ceil(to)) - 1;
  taps.count = static_cast<std::uint32_t>(last - taps.first + 1);
  for (std::uint32_t i = 0; i < taps.count; ++i) {
    const float pixel = static_cast<float>(taps.first + static_cast<std::int32_t>(i));
    taps.weight[i] = (std::min(high, pixel + 1.0f) - std::max(low, pixel)) / length;
  }
  return taps;
}

}  // namespace kamata::render

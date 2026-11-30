#pragma once
// The views of one picture (K6 H1a, docs/behaviour/view.md 10 and render-frame.md 7): a frame is one command stream for each view of the facts' list, and each stream is drawn as a picture of its own size
// (the view's viewport of the output, in whole pixels) with its own history. One view fills the output, as it always did; the two-player race has two, the top half and the bottom half.
// Plain data: the streams are the builder's and stay valid until its next call.
#include <array>
#include <cstdint>

#include "render/frontend/command_stream.h"
#include "view/view_facts.h"

namespace kamata::render {

// A rectangle of the output in pixels (y down).
struct PictureRect {
  std::uint32_t x = 0, y = 0, width = 0, height = 0;
  friend bool operator==(const PictureRect&, const PictureRect&) = default;
};

// The pixel rectangle of a viewport (fractions of the picture) in a picture of `width` x `height`: the edges are rounded to the nearest pixel, so that two views that meet at a fraction share their edge
// and no row is left over or drawn twice. An empty result is the caller's refusal.
inline PictureRect pixelRectOf(const view::ViewportFacts& viewport, std::uint32_t width, std::uint32_t height) {
  const auto edge = [](float fraction, std::uint32_t size) {
    const float at = fraction * static_cast<float>(size) + 0.5f;
    return at <= 0.0f ? 0u : (at >= static_cast<float>(size) ? size : static_cast<std::uint32_t>(at));
  };
  const std::uint32_t left = edge(viewport.x, width), top = edge(viewport.y, height);
  const std::uint32_t right = edge(viewport.x + viewport.width, width), bottom = edge(viewport.y + viewport.height, height);
  return {left, top, right > left ? right - left : 0u, bottom > top ? bottom - top : 0u};
}

struct FrameViews {
  std::uint32_t count = 0;   // 0: no picture of the scene (a tick with no camera)
  std::array<const CommandStream*, view::kMaxViews> stream{};
  std::array<PictureRect, view::kMaxViews> rect{};
};

}  // namespace kamata::render

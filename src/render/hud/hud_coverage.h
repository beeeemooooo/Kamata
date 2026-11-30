#pragma once
// What the HUD target holds, measured (docs/behaviour/hud-state.md 2): the check a gate calls on the first frame, after the HUD pass has drawn and the target has been read back (RGBA8 rows, as
// `render::readTexture` returns them). A first frame with the temporal resolve on is the one with no history, so a picture whose HUD is missing (a pass that did not run, a target that was
// never bound, a layer of no quads) would look right to every number the resolve reports; this says whether the HUD is there. Pure: integers over bytes, no graphics API.
#include <cstdint>
#include <span>

#include "core/status.h"

namespace kamata::render::hud {

struct HudCoverage {
  std::uint32_t width = 0, height = 0;
  std::uint64_t covered = 0;           // pixels with any alpha
  std::uint64_t opaque = 0;            // pixels with alpha 255
  std::uint32_t left = 0, top = 0, right = 0, bottom = 0;   // the bounding box of the covered pixels (right and bottom inclusive); all 0 when nothing is covered
  std::uint64_t leftCovered = 0, rightCovered = 0;          // covered pixels in the left and the right half of the picture (the race HUD has panels on both sides)
};

// The coverage of `rgba` (`width` x `height` texels, four bytes each, tightly packed). A size that does not match the bytes gives an empty coverage with the size 0.
HudCoverage measureHudCoverage(std::span<const std::uint8_t> rgba, std::uint32_t width, std::uint32_t height);

// Whether the coverage is a race HUD's: some pixels in both halves, at least `kMinCoveredPerMille` of the picture and at most `kMaxCoveredPerMille` of it (a HUD that covers most of the picture
// is a blend that went wrong), and some of it fully opaque (the digits). Fails, naming the first thing that is not so.
constexpr std::uint64_t kMinCoveredPerMille = 2, kMaxCoveredPerMille = 400;
core::Status checkHudCoverage(const HudCoverage& coverage);

}  // namespace kamata::render::hud

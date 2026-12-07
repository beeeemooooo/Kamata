#pragma once
// The HUD of Fukami's frame `t-4806.png` drawn on the GPU and composed over a scene, for `kamatatool frame-draw --hud` (K3 R5): the art from the disc, the layout, the quads, `HudPass`
// and `ComposePass`, as the host will draw them, with fixed facts (read off that picture). A tool, not the host: the host builds the facts from the race.
#include <cstdint>
#include <string>
#include <vector>

#include "core/outcome.h"
#include "render/targets/scene_targets.h"
#include "rhi/gpu.h"

namespace kamata::tool {

struct ComposedFrame {
  std::vector<std::uint8_t> picture;   // the scene with the HUD over it, RGBA8, `width` x `height`, tightly packed rows
  std::vector<std::uint8_t> hud;       // the HUD target as drawn (RGBA8, premultiplied), for the coverage check
};

// Draws the HUD for the disc `disc` (a CHD or a folder) into a HUD target of the scene targets' size and composes the scene colour (`targets.colour`, drawn and finished: the tool has no
// temporal resolve) with it through `ComposePass` into an RGBA8 texture, then reads both back. Fails, saying why.
// `overrides.kind` and `.revs` replace the owner's frame's HUD kind (0) and revs (6,250) when they are not negative: a gauge of any of the game's 27 kinds at any revs, for looking (`--hud-kind`, `--hud-revs`).
// The facts to change in the owner's frame's HUD (a negative value keeps the frame's): the kind, the revs, and the gear, the speed word and the manual flag (0 or 1) for matching a picture of the original at a known tick.
struct HudOverrides {
  std::int32_t kind = -1, revs = -1, gear = -1, shownSpeed = -1, manual = -1;
};
core::Outcome<ComposedFrame> composeOwnersRaceHud(const std::string& disc, std::uint32_t course, bool lit, const HudOverrides& overrides, rhi::Device& device, const render::SceneTargets& targets);

}  // namespace kamata::tool

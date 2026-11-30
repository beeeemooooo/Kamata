#pragma once
// The fog of the race's view (docs/behaviour/draw-select.md 5): the port of 0x21EAE0 for the one-player view (the detail word 0 of a race; the other views read other columns and are the
// split screen's and the replay's). The game keeps what it sets as words: the two distances (0x334D7C, 0x334D9C) and the colour (0x1DE0880, four integers). It also derives, from them and
// the camera, the graphics chip's fog coefficients (0x222620: 0x334E38, 0x334E40) and a depth (0x334D90): chip registers, not ported; the course's per-vertex coefficient has the ramp start of `fogRampStart` below (corrects the
// finding of docs/behaviour/draw-select.md 5).
#include <algorithm>
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "core/vec4.h"
#include "sim/draw_data.h"
#include "sim/sim_fault.h"

namespace kamata::sim {

struct Fog {
  std::int32_t nearWord = 0;                    // 0x334D7C
  std::int32_t farWord = 0;                     // 0x334D9C
  std::array<std::int32_t, 4> colour{};         // 0x1DE0880 (and its copy at 0x1DE0890)
};

// The depth from which the course's fog byte leaves 255 (no fog), for the camera's focal length (`[0x1DE0CB0]`) (docs/behaviour/course-draw-passes.md 5; ours, derived: the game never forms it).
// What is ported is `e` of `0x21B098`: `trunc(near + (focal - 530.0))` (the sum in the game's order; 530.0 is the word at gp - 0x7920, a different word from the `0x332EF8` that `0x222620`
// reads), held to `0 .. far - 10` as integers. The game then makes the per-vertex coefficient `F = K + A w`, clamped to 0..255, with `A = -255 e / (far - e)`, `K = 255 far e / ((far - e) focal)`
// and the clip w the view depth over the focal length: F is linear in the depth z, 0 at `far`, and 255 up to the depth returned here, `far - (far - e) focal / e`. An `e` of 0 or less gives
// A = K = 0 in the game, which fogs everything; no stored course or camera has it, and this returns `far` (ours: the ramp has no width, nothing before `far` is fogged). Unfilled fog words
// (0 and 0) give 0.
inline float fogRampStart(const Fog& fog, float focal) {
  constexpr float kFocalOffset = 530.0f;
  const float sum = static_cast<float>(fog.nearWord) + (focal - kFocalOffset);
  const std::int32_t e = std::min(std::max(core::softFloatToInt32(sum), 0), fog.farWord - 10);
  const float farDepth = static_cast<float>(fog.farWord);
  if (e <= 0) return farDepth > 0.0f ? farDepth : 0.0f;
  const float held = static_cast<float>(e);
  return farDepth - (farDepth - held) * focal / held;
}

// 0x21EAE0 for a view at `node` of a course of `nodeCount` nodes: the node is held to 0 to `nodeCount - 1`; the colour is found from the first keyframe whose key is not above the node,
// `t = (node - key) / (previous key - key)`, and the colour is the previous keyframe's times `t` plus this one's times `1 - t` (the vector unit's multiply into the accumulator and
// the broadcast multiply-add: two roundings, no fused one), each lane cut to an integer (0x2CA410, 0x2CA510). The keys of `fog` fall and end at or below 0 (`load::loadFogData` checks).
// `split`: the two-player race's views (the layouts 2 and 3: their own near and far words and colour column, K6 M2).
inline Fog fogAt(const FogData& fog, std::int32_t node, std::int32_t nodeCount, bool split = false) {
  if (nodeCount <= 0) throw SimFault("fog 0x21EAE0: a course with no nodes");
  if (fog.keys.size() < 2) throw SimFault("fog 0x21EAE0: no keyframes");
  node = std::min(std::max(node, 0), nodeCount - 1);
  std::size_t at = 1;
  while (node < fog.keys[at].key) {
    if (++at == fog.keys.size()) throw SimFault("fog 0x21EAE0: the keyframes end above the node");
  }
  const FogKey& previous = fog.keys[at - 1];
  const FogKey& current = fog.keys[at];
  if (previous.key == current.key) throw SimFault("fog 0x21EAE0: two keyframes with one key (load::loadFogData makes the only valid FogData)");
  const float t = static_cast<float>(node - current.key) / static_cast<float>(previous.key - current.key);
  const float rest = 1.0f - t;
  Fog out;
  out.nearWord = split ? fog.splitNearWord : fog.nearWord;
  out.farWord = split ? fog.splitFarWord : fog.farWord;
  const core::Vec4& before = split ? previous.splitColour : previous.colour;
  const core::Vec4& after = split ? current.splitColour : current.colour;
  out.colour = core::toIntegers(core::add(core::scale(before, t), core::scale(after, rest)));
  return out;
}

}  // namespace kamata::sim

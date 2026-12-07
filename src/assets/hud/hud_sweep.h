#pragma once
// The palette-sweep gauges (docs/formats/HUD.md 7): the twelve HUD kinds with a tachometer file (6 to 11, 19, 22 to 26) have no pointer. `0x251E78` draws one sprite of the sweep picture, added to what lies
// under it, with an alpha test whose reference grows with the revs: the pixels whose palette alpha is at most the reference are the lit arc. This is the function's arithmetic (`0x25204C` to `0x2523A8`).
#include <cstdint>

#include "core/outcome.h"

namespace kamata::assets {

// The first sweep sprite of the sprite table (`0xE1`; the kind's own is this plus `HudSweep::sprite`).
constexpr std::int32_t kFirstSweepSprite = 0xE1;
constexpr std::int32_t kSweepSpriteCount = 12;   // `0xE1` to `0xEC`: `s1` is 0 to 11

struct HudSweep {
  std::int32_t sprite = 0;      // the sprite's index in the HUD sprite table (`0xE1 + s1`)
  std::int32_t reference = 0;   // the alpha test's reference (`s0`): the chip's alpha steps the palette's alpha may have at most
  bool operator==(const HudSweep&) const = default;
};

// Whether the kind draws a sweep (kinds 6 to 11, 19 and 22 to 26).
bool hasSweepGauge(std::int32_t kind);

// The sprite and the reference of the kind at `revs`, the original's signed integer divisions. Fails for a kind with no sweep gauge.
core::Outcome<HudSweep> hudSweepOf(std::int32_t kind, std::int32_t revs);

}  // namespace kamata::assets

#pragma once
// A burst of sparks as the picture has it at an age (docs/behaviour/render-sparks.md 3, D455): the 72 sparks the burst launched, aged frame by frame as the original's draw ages them (0x2A2EF0), as a pure
// function of the burst and its age. The launch is the original's (the library generator's state before the burst is the event's, so every value matches the oracle's slot when the simulation's does); what the
// draw itself draws from that generator (a spark's death, a secondary spark's birth) comes from a private stream seeded by the state the launch left, so a replay draws the same picture and the numbers differ
// from the original's interleaved ones (a V5 difference, listed in the behaviour page). Core only, no camera: the draw's tests against the screen are the renderer's.
#include <array>
#include <cstddef>
#include <cstdint>

#include "view/effects/effect_constants.h"
#include "view/view_facts.h"

namespace kamata::view {

inline constexpr std::size_t kSparkPlaces = 96;   // the places of a slot of the original's table: the 72 sparks of a burst and room for the secondaries
// Whether a place holds a spark: `New` is one launched this frame by another's draw, which the original's draw leaves alone until the next frame (its flag is 2, then 1).
enum class PlaceState : std::uint8_t { Free, Live, New };

struct SparkPlaces {
  std::array<Spark, kSparkPlaces> spark;   // `life` is the spark's brightness byte: the draw's green and alpha
  std::array<PlaceState, kSparkPlaces> state;
};

// The places as the original's draw number `burst.age + 1` of the slot draws them: before that frame's ageing, so age 0 is the launch. From age 59 on the slot is spent (the original frees it on its
// sixtieth draw, which draws nothing): every place is free.
SparkPlaces ageBurst(const SparkBurstFact& burst, const EffectConstants& constants);

}  // namespace kamata::view

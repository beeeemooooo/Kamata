#pragma once
// 0x206A18: an excursion of a computer driver's pulse, a triangular envelope over a duration that rises to an amount and falls back,
// stepped by the time step until the duration is used up or the car has passed its target node; while it runs, a fast car throws
// particles from the rear wheels that are at their limit, and when it ends the envelope's value is added to a total. Ported from the
// instruction order; the roles are assumed. Pure function of values; where the values live is in tests/v1/thunks/thunk_206a18.cpp and
// docs/behaviour/fields-car.md.
#include <array>
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

struct ExcursionInputs {
  float progress, duration, amount;
  float total;
  float timeStep;
  std::int32_t nodeGap;     // ring distance from the car's node to the target node (course.h)
  bool ascending;           // the car drives up the node numbers: the reverse word (hub +0x10, 0x01DBFCF0) is nonzero, as for ringOffset
  float speed, speedFloor;  // under the floor the car throws nothing
  std::array<bool, 2> rearWheelAtLimit;  // the rear wheels' atLimit words
};

struct ExcursionResult {
  float value;     // the envelope at the start of the step (zero when the excursion ends)
  float progress;
  float total;
  bool finished;
  std::array<bool, 2> throwFromRearWheel;
};

inline ExcursionResult stepExcursion(const ExcursionInputs& in) {
  constexpr float kHalf = 0.5f;
  ExcursionResult out{};
  const float half = in.duration * kHalf;
  float value;
  if (in.progress < half) {
    value = in.amount * (in.progress / half);
  } else {
    value = in.amount - in.amount * ((in.progress - half) / half);
  }
  out.progress = in.progress + in.timeStep;
  const bool beforeTarget = in.ascending ? in.nodeGap < 0 : 0 < in.nodeGap;
  if (in.speedFloor < in.speed)
    for (std::size_t i = 0; i < out.throwFromRearWheel.size(); ++i) out.throwFromRearWheel[i] = in.rearWheelAtLimit[i];
  out.finished = !beforeTarget || in.duration <= out.progress;
  out.value = out.finished ? 0.0f : value;
  out.total = out.finished ? in.total + value : in.total;
  return out;
}

struct ExcursionMark {
  std::uint8_t kind;        // 0 none, 2 an excursion
  std::uint16_t amount;     // the size of the excursion as a fraction of its limit, scaled
  std::uint16_t extent;     // written with the amount: the constant 0x4000
};

struct MarkConstants {
  float limit, floor, scale;
};

// What 0x217420 reads of the data section: the snapshot's level threshold and the excursion mark's constants.
struct ExcursionMarkSetup {
  float levelThreshold;
  MarkConstants mark;
};

// The amount of an excursion value as a mark carries it (0x217420, 0x216CC8): its absolute value, at most `limit`, over `limit`, at least
// `floor`, times `scale`, as an unsigned integer (the low 16 bits).
inline std::uint16_t excursionAmount(float value, const MarkConstants& k) {
  float magnitude = value < 0.0f ? -value : value;
  if (k.limit < magnitude) magnitude = k.limit;
  float fraction = magnitude / k.limit;
  if (fraction < k.floor) fraction = k.floor;
  return static_cast<std::uint16_t>(core::truncateToUint32(fraction * k.scale));
}

// 0x217420: a car's excursion value (0 for none, zero too when the car's flag halfword is zero) as a mark in a player's record.
inline ExcursionMark markExcursion(float value, bool allowed, const MarkConstants& k) {
  ExcursionMark out{};
  if (value == 0.0f || !allowed) return out;
  out.kind = 2;
  out.amount = excursionAmount(value, k);
  out.extent = 0x4000;
  return out;
}

}  // namespace kamata::sim

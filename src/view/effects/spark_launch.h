#pragma once
// The burst of sparks as the picture needs it (0x2A2CD8 starts one, 0x2A3920 launches each spark): a burst launches 72 sparks from a point; each spark is a position, a
// velocity and the two next points along its path (position plus the velocity once and twice), with a lifetime byte. The roles are assumed from the arithmetic (sparks thrown
// from a point along a direction, a lifetime of 32 to 159 frames). The draws come from the C library's generator (core/library_random.h), not the game's. Pure functions of
// values: the simulation emits one event for each burst (sim/events.h) and the picture replays the launch from the generator's state before it (D34, D450 to D455).
#include <cstdint>

#include "core/library_random.h"
#include "core/vec4.h"

namespace kamata::view {

inline constexpr std::int32_t kSparksPerBurst = 72;  // a burst launches these (the original's slot has room for 96 places)

// The game's constants a spark reads (floats of its data section).
struct SparkConstants {
  float sidewaysDivisor;   // a draw over this is the sideways and depth scatter (65535)
  float verticalDivisor;   // and the vertical one (131070)
  float verticalOffset;    // subtracted from the vertical draw (0.3)
};

struct Spark {
  core::Vec4 position;
  core::Vec4 velocity;
  core::Vec4 pathNear;  // position plus the velocity
  core::Vec4 pathFar;   // pathNear plus the velocity
  std::uint8_t life;
};

namespace spark_detail {
inline constexpr float kScatterCentre = 0.25f;       // the sideways and depth draws are centred by this
inline constexpr float kDrawScale = 1.0f / 4096.0f;  // 0x39800000: a 15-bit draw times this is 0 to 8
inline constexpr float kJitterReach = 4.0f;          // how far the origin of a spark is moved, either way, in x and z
inline constexpr std::uint8_t kLifeBase = 0x20;
inline constexpr std::uint32_t kLifeMask = 0x7F;

// The low 15 bits of the next draw, which is all the burst keeps.
inline std::uint32_t drawLow15Bits(core::LibraryRandomStream& random) { return random.value() & 0x7FFFu; }
inline float drawAsFloat(std::uint32_t draw) { return static_cast<float>(static_cast<std::int32_t>(draw)); }
}  // namespace spark_detail

struct SparkLaunch {
  Spark spark;
  core::LibraryRandomStream random;  // after the five draws
};

// 0x2A3920 (with 0x2A3910, 0x2A38F8 and 0x2A3BC0 inlined): one spark from `origin` along `direction`. Five draws: the velocity's x, y and z are each moved by a draw (y is
// negated when it is above zero), the whole velocity is scaled by a fourth, the fifth is the lifetime.
inline SparkLaunch launchSpark(const core::Vec4& origin, const core::Vec4& direction, const SparkConstants& constants, core::LibraryRandomStream random) {
  using namespace spark_detail;
  Spark spark;
  spark.position = origin;
  spark.velocity = direction;
  spark.position.w = 1.0f;
  spark.velocity.x = spark.velocity.x + (core::randomFraction(drawLow15Bits(random), constants.sidewaysDivisor) - kScatterCentre);
  spark.velocity.y = spark.velocity.y + (core::randomFraction(drawLow15Bits(random), constants.verticalDivisor) - constants.verticalOffset);
  if (0.0f < spark.velocity.y) spark.velocity.y = -spark.velocity.y;
  spark.velocity.z = spark.velocity.z + (core::randomFraction(drawLow15Bits(random), constants.sidewaysDivisor) - kScatterCentre);
  spark.velocity = core::scale(spark.velocity, drawAsFloat(drawLow15Bits(random)) * kDrawScale);
  spark.velocity.w = 0.0f;
  spark.pathNear = core::offsetPoint(spark.position, spark.velocity);
  spark.pathFar = core::offsetPoint(spark.pathNear, spark.velocity);
  spark.life = static_cast<std::uint8_t>(kLifeBase + (drawLow15Bits(random) & kLifeMask));
  return {spark, random};
}

// 0x2A2CD8: where the spark of a burst starts: the origin moved by two draws, x and then z, up to 4 either way.
inline core::Vec4 sparkStart(const core::Vec4& origin, core::LibraryRandomStream& random) {
  using namespace spark_detail;
  core::Vec4 start = origin;
  start.x = (origin.x + drawAsFloat(drawLow15Bits(random)) * kDrawScale) - kJitterReach;
  start.z = (origin.z + drawAsFloat(drawLow15Bits(random)) * kDrawScale) - kJitterReach;
  return start;
}

}  // namespace kamata::view

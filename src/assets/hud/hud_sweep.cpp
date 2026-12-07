#include "assets/hud/hud_sweep.h"

#include <array>
#include <limits>
#include <string>

#include "assets/hud/hud_files.h"

namespace kamata::assets {
namespace {

// One stage of a kind's reference: below `limit` revs the reference is `(revs - from) / divisor + add` (the original's integer division). The last stage of a kind has no limit.
struct Stage {
  std::int32_t limit, from, divisor, add;
};
constexpr std::int32_t kNoLimit = std::numeric_limits<std::int32_t>::max();

struct Gauge {
  std::int32_t kind;
  std::int32_t sprite;   // `s1`
  std::array<Stage, 3> stages;
  std::int32_t stageCount;
};

// `0x25204C` to `0x2523A8`, the jump table at `0x32B660` by `kind - 6`.
constexpr std::array<Gauge, 12> kGauges = {{
    {6, 0, {{{1000, 0, 0x98, 0x1F}, {0x1B58, 1000, 0x53, 0x25}, {kNoLimit, 0x1B58, 0x69, 0x6D}}}, 3},
    {7, 1, {{{1000, 0, 0x98, 0x1F}, {0x1B58, 1000, 0x53, 0x25}, {kNoLimit, 0x1B58, 0x69, 0x6D}}}, 3},
    {8, 2, {{{0xBB8, 0, 0xA2, 0x1F}, {0x1F40, 0xBB8, 0x54, 0x32}, {kNoLimit, 0x1F40, 0x68, 0x6D}}}, 3},
    {9, 3, {{{0x1B58, 0, 0x7D, 0x1B}, {kNoLimit, 0x1B58, 0x56, 0x54}, {}}}, 2},
    {10, 4, {{{0x1B58, 0, 0x7D, 0x1B}, {kNoLimit, 0x1B58, 0x56, 0x54}, {}}}, 2},
    {11, 5, {{{0x1F40, 0, 0x7D, 0x13}, {kNoLimit, 0x1F40, 0x56, 0x54}, {}}}, 2},
    {kRevDigitsHudKind, 6, {{{0x2710, 0, 0x5E, 0}, {kNoLimit, 0x2710, 0x58, 0x6A}, {}}}, 2},
    {22, 7, {{{0x1A5E, 0, 0x3E, 0}, {kNoLimit, 0x1A5E, 0x31, 0x6F}, {}}}, 2},
    {23, 8, {{{0x1F40, 0, 0x74, 0}, {kNoLimit, 0x1F40, 0x81, 0x44}, {}}}, 2},
    {24, 9, {{{0x1B58, 0, 0x67, 0}, {kNoLimit, 0x1B58, 0x81, 0x44}, {}}}, 2},
    {25, 10, {{{0x2134, 0, 0x7D, 0}, {kNoLimit, 0x2134, 0xA4, 0x44}, {}}}, 2},
    {26, 11, {{{0x1B58, 0, 0x67, 0}, {kNoLimit, 0x1B58, 0x81, 0x44}, {}}}, 2},
}};

const Gauge* gaugeOf(std::int32_t kind) {
  for (const Gauge& gauge : kGauges) {
    if (gauge.kind == kind) return &gauge;
  }
  return nullptr;
}

}  // namespace

bool hasSweepGauge(std::int32_t kind) { return gaugeOf(kind) != nullptr; }

core::Outcome<HudSweep> hudSweepOf(std::int32_t kind, std::int32_t revs) {
  using Result = core::Outcome<HudSweep>;
  const Gauge* gauge = gaugeOf(kind);
  if (gauge == nullptr) return Result::failure("the HUD kind " + std::to_string(kind) + " has no palette-sweep gauge");
  for (std::int32_t i = 0; i < gauge->stageCount; ++i) {
    const Stage& stage = gauge->stages[static_cast<std::size_t>(i)];
    if (revs < stage.limit || i + 1 == gauge->stageCount) return Result::success(HudSweep{kFirstSweepSprite + gauge->sprite, (revs - stage.from) / stage.divisor + stage.add});   // the last stage has no limit
  }
  return Result::failure("the sweep gauge of the HUD kind " + std::to_string(kind) + " has no stage");   // (unreachable: every gauge has a stage)
}

}  // namespace kamata::assets

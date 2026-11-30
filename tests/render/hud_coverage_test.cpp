// The HUD target's coverage check (src/render/hud/hud_coverage.h, docs/behaviour/hud-state.md 2): measured over made-up bytes, no device.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "render/hud/hud_coverage.h"

using namespace kamata::render::hud;

namespace {

constexpr std::uint32_t kW = 64, kH = 48;

std::vector<std::uint8_t> blank() { return std::vector<std::uint8_t>(std::size_t{kW} * kH * 4, 0); }

void fill(std::vector<std::uint8_t>& rgba, std::uint32_t x0, std::uint32_t y0, std::uint32_t x1, std::uint32_t y1, std::uint8_t alpha) {
  for (std::uint32_t y = y0; y < y1; ++y) {
    for (std::uint32_t x = x0; x < x1; ++x) rgba[(std::size_t{y} * kW + x) * 4 + 3] = alpha;
  }
}

void anEmptyTargetIsRefused() {
  const HudCoverage c = measureHudCoverage(blank(), kW, kH);
  CHECK(c.covered == 0 && c.width == kW && c.height == kH);
  const auto status = checkHudCoverage(c);
  CHECK(!status.ok());
  CHECK(status.error.find("empty") != std::string::npos);
}

void aRaceLikeHudPasses() {
  std::vector<std::uint8_t> rgba = blank();
  fill(rgba, 2, 4, 20, 12, 255);     // a panel on the left
  fill(rgba, 44, 34, 62, 46, 128);   // the gauge on the right, half transparent
  fill(rgba, 50, 36, 54, 40, 255);   // its digits
  const HudCoverage c = measureHudCoverage(rgba, kW, kH);
  CHECK(c.covered == 18u * 8u + 18u * 12u);
  CHECK(c.opaque == 18u * 8u + 4u * 4u);
  CHECK(c.leftCovered == 18u * 8u && c.rightCovered == 18u * 12u);
  CHECK(c.left == 2 && c.top == 4 && c.right == 61 && c.bottom == 45);
  CHECK(checkHudCoverage(c).ok());
}

void theLimitsAreEnforced() {
  std::vector<std::uint8_t> rgba = blank();
  fill(rgba, 0, 0, 1, 1, 255);
  fill(rgba, 63, 0, 64, 1, 255);
  CHECK(!checkHudCoverage(measureHudCoverage(rgba, kW, kH)).ok());   // two pixels: under the minimum
  rgba = blank();
  fill(rgba, 0, 0, kW, kH, 255);
  CHECK(!checkHudCoverage(measureHudCoverage(rgba, kW, kH)).ok());   // everything: over the maximum
  rgba = blank();
  fill(rgba, 2, 4, 20, 12, 255);
  CHECK(!checkHudCoverage(measureHudCoverage(rgba, kW, kH)).ok());   // one side only
  rgba = blank();
  fill(rgba, 2, 4, 20, 12, 100);
  fill(rgba, 44, 34, 62, 46, 100);
  CHECK(!checkHudCoverage(measureHudCoverage(rgba, kW, kH)).ok());   // nothing opaque
}

void aWrongSizeIsRefused() {
  const std::vector<std::uint8_t> rgba(10, 0);
  const HudCoverage c = measureHudCoverage(rgba, kW, kH);
  CHECK(c.width == 0 && !checkHudCoverage(c).ok());
  CHECK(measureHudCoverage(blank(), 0, kH).width == 0);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runHudCoverageUnit() {
  anEmptyTargetIsRefused();
  aRaceLikeHudPasses();
  theLimitsAreEnforced();
  aWrongSizeIsRefused();
  if (g_failures != 0) {
    std::printf("hud_coverage_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("hud_coverage_unit: ok\n");
  return 0;
}

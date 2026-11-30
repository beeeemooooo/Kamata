// The leaves of the cars' sound in space (src/sim/sound_space.h; docs/behaviour/car-sound.md 2): hand-worked values of each. The generated originals are V0's
// (tests/v1/v0_cases/v0_case_car_sound.cpp).
#include <array>
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "core/atan_polynomial.h"
#include "sim/engine_curve.h"
#include "sim/sound_heard.h"
#include "sim/sound_hearing.h"
#include "sim/sound_space.h"

using namespace kamata::sim;
using kamata::core::Vec4;

int g_failures = 0;

namespace {

constexpr float kPi = 3.14159274f, kTwoPi = 6.28318548f;
constexpr HeadingConstants kHeading{kPi, kTwoPi, kTwoPi};
constexpr PanConstants kPan{kTwoPi, kTwoPi, kTwoPi};
constexpr ConeConstants kCone{kPi, kTwoPi, -kPi, kTwoPi, 0.4f, 2.0f, 1.0f, 0.25f};

void levelCurveCases() {
  CHECK(levelCurve(0.0f, 1000) == 0);  // no amount: the bend is five fifths of the limit
  CHECK(levelCurve(1000.0f, 1000) == 1000);
  CHECK(levelCurve(250.0f, 1000) == 666);
  CHECK(levelCurve(1.0e6f, 1000) == 1000);  // cut at the limit
  CHECK(levelCurve(-100.0f, 1000) == 0);    // and at zero
}

void speedVolumeCases() {
  CHECK(speedVolume(0.0f, 1.0f, 1000, 400.0f, false) == 1000);  // no pressure: unchanged
  CHECK(speedVolume(20.0f, 1.0f, 1000, 600.0f, false) == 495);   // 1000 * 198 / 400
  CHECK(speedVolume(20.0f, 1.0f, 1000, 400.0f, false) == 400);   // held at the cap
  CHECK(speedVolume(0.0f, 1.0f, 0, 400.0f, true) == 0);  // curved: the soft curve over 0xFFFF
}

void shiftedPitchCases() {
  CHECK(shiftedPitch(0x3000, 0x8040, 1.0f) == 0x3040);  // a step of 64 in the fraction
  CHECK(shiftedPitch(0x3000, 0x8100, 1.0f) == 0x3100);  // a whole note
  CHECK(shiftedPitch(0x3070, 0x8020, 1.0f) == 0x3110);  // the fraction carries
  CHECK(shiftedPitch(0x7F7F, 0x8100, 1.0f) == 0x7F7F);  // kept at the top
  CHECK(shiftedPitch(0x0000, 0x7F00, 1.0f) == 0);       // and at the bottom
}

void warpedPanCases() {
  CHECK(warpedPan(0x40, 100.0f) == 0x40);  // at its centre
  CHECK(warpedPan(0x50, 100.0f) == 0x4C);  // 16 away, a quarter of it taken
  CHECK(warpedPan(0xB8, 100.0f) == 0xBA);  // the other centre, the other side
  CHECK(warpedPan(0x50, 800.0f) == 0x40);  // a factor of 400 or more puts it at its centre, never across
  CHECK(warpedPan(0x50, -100.0f) == 0x54);  // a negative one moves it away
  CHECK(warpedPan(0x30, 100.0f) == 0x34);   // below the centre: 16 away, a quarter of it taken
}

void closestCases() {
  const auto closest = closestOnSegment(Vec4{0, 0, 0, 1}, Vec4{10, 4, 0, 1}, Vec4{5, 9, 3, 1});
  CHECK(closest.has_value());
  CHECK(closest->fraction == 0.5f && closest->x == 5.0f && closest->y == 2.0f && closest->z == 0.0f && closest->distance == 3.0f);
  CHECK(!closestOnSegment(Vec4{1, 0, 2, 1}, Vec4{1, 9, 2, 1}, Vec4{0, 0, 0, 1}).has_value());  // no length in the ground plane
  const auto beyond = closestOnSegment(Vec4{0, 0, 0, 1}, Vec4{10, 0, 0, 1}, Vec4{20, 0, 0, 1});
  CHECK(beyond.has_value() && beyond->fraction == 2.0f && beyond->distance == 0.0f);  // the line goes on past the end
}

void headingCases() {
  CHECK(headingOf(0.0f, 1.0f, kHeading) == kPi);  // straight along the z axis
  CHECK(panOfSource(kPi, Vec4{0, 0, 1, 1}, Vec4{0, 0, 0, 1}, kHeading, kPan) == 0x40);  // dead ahead
  CHECK(panOfSource(0.0f, Vec4{3, 0, 4, 1}, Vec4{3, 5, 4, 1}, kHeading, kPan) == 0x40);  // at one place in the ground plane: the view itself
  CHECK(panOfSource(0.0f, Vec4{0, 0, 1, 1}, Vec4{0, 0, 0, 1}, kHeading, kPan) == 0xBF);  // half a turn off
}

void coneCases() {
  CHECK(headingMatch(0.0f, 0.0f, 0.0f, kCone) == 1.0f);  // inside
  CHECK(headingMatch(0.0f, 0.0f, 3.0f, kCone) == 0.25f);  // past the cutoff
  CHECK(headingMatch(0.0f, 0.0f, 0.7f, kCone) == 1.0f - (0.7f - 0.4f) * 2.0f);  // between
  CHECK(kPassingLoudness == 1.0f);
}

void engineCurveCases() {
  EngineCurves record;
  record.pitchNote = 48;
  record.pitchSpan = 3072;
  for (std::size_t i = 0; i < kamata::sim::kEngineCurvePoints; ++i) {  // revs 0, 1000, ..., 11000 and values 0, 10, ..., 110 (the volume curve twice as steep)
    record.pitch.revs[i] = record.volume.revs[i] = static_cast<std::int16_t>(1000 * i);
    record.pitch.values[i] = static_cast<std::int16_t>(10 * i);
    record.volume.values[i] = static_cast<std::int16_t>(20 * i);
  }
  CHECK(engineVolume(record, 0) == 0);
  CHECK(engineVolume(record, 1500) == 30);    // half way along the second segment
  CHECK(engineVolume(record, 1999) == 39);    // cut towards zero
  CHECK(engineVolume(record, 11000) == 220);  // at the last point
  CHECK(engineVolume(record, 12000) == 240);  // past it the last segment goes on
  CHECK(engineVolume(record, -1000) == -20);  // and the first goes on below
  record.volume.revs[1] = 0;  // a segment with no width gives the value of its start
  record.volume.values[0] = 7;
  CHECK(engineVolume(record, -5) == 7);
  // The pitch word: value 50 at 5000 revs; 3072 * 50 = 153600, over 128 is 1200 (the note's 128ths), 9 whole notes and 48 over; plus the record's note 48.
  CHECK(enginePitchWord(record, 5000) == ((9 + 48) << 8 | 48));
  CHECK(enginePitchWord(record, 0) == (48 << 8));
}

void integerCases() {
  CHECK(ringDistance(10, 20, 100) == 10);
  CHECK(ringDistance(10, 90, 100) == 20 && ringDistance(90, 10, 100) == 20);  // the short way round
  CHECK(addPitchSteps(0x3000, 0x80) == 0x3100);
  CHECK(addPitchSteps(0x3000, -0x80) == 0x2F00);
  CHECK(addPitchSteps(0x3000, 0x40) == 0x3040);
  CHECK(addPitchSteps(0x3000, 0x20000) == 0x7F00);  // clamped: the note to 0x7F, the fraction stays
}

// The polynomial arctangent (0x2A3C90), the inner product (0x2CA2B8) and the root of a magnitude (0x2A3E78): hand-worked values; the sign-lane quirk is V0's (D626).
void polynomialCases() {
  using kamata::core::polynomialArctangent2;
  CHECK(polynomialArctangent2(0.0f, 5.0f) == 0.0f);
  CHECK(polynomialArctangent2(3.0f, 0.0f) == 1.57079637f);  // half a pi
  CHECK(polynomialArctangent2(-3.0f, 0.0f) == -1.57079637f);
  CHECK(polynomialArctangent2(0.0f, -2.0f) == kamata::core::atan_polynomial_detail::kBitsPi);
  const float quarter = polynomialArctangent2(2.0f, 2.0f);  // the series at one: 1 - 1/3 + 1/5 - 1/7 + 1/9, the polynomial's rough end
  CHECK(quarter > 0.83492f && quarter < 0.83493f);
  const float third = polynomialArctangent2(1.0f, 2.0f);  // atan(0.5) = 0.4636476
  CHECK(third > 0.4636f && third < 0.4637f);
  const float left = polynomialArctangent2(1.0f, -1.0f);  // atan2(1, -1) = 3 pi / 4
  CHECK(left > 2.3561f && left < 2.3562f);
  CHECK(kamata::core::squareRootOfMagnitude(-9.0f) == 3.0f);
  CHECK(kamata::core::innerProduct({1.0f, 2.0f, 3.0f, 9.0f}, {4.0f, 5.0f, 6.0f, 9.0f}) == 32.0f);
}

// The hearing (0x2A1748), its two callers (0x2A1C08, 0x2A1AC0): a source straight ahead and one at the same place.
void hearingCases() {
  HearingConstants k{kHeading, kTwoPi, kTwoPi, kTwoPi, kPi, kPi, kTwoPi, -kPi, kTwoPi, 339.0f, 339.0f, 28.0f, 28.0f};
  std::array<std::int32_t, kPitchStepCount> steps{};
  for (std::size_t i = 0; i < steps.size(); ++i) steps[i] = static_cast<std::int32_t>(1000 + i);
  const HearingEnd still{{0.0f, 0.0f, 0.0f, 1.0f}, {0.0f, 0.0f, 0.0f, 0.0f}};
  HearingEnd far = still;
  far.position = {3.0f, 4.0f, 12.0f, 1.0f};
  const Hearing h = hearSource(still, far, 0.0f, 0.0f, k, steps);
  CHECK(!h.coincident);
  CHECK(h.distance == 13.0f);
  CHECK(h.pitchStep == 1256);  // no motion: the ratio is one, the table's middle
  CHECK(h.relativeSpeed == 0.0f);
  const Hearing same = hearSource(still, still, 1.5f, 0.0f, k, steps);
  CHECK(same.coincident);
  CHECK(same.pan == 0x40);  // the heading is the view itself: no delta
  CHECK(same.distance == 0.0f);
  // the pan of a voice started on the right side is mirrored unless kept
  const HeardStart mirrored = heardStart(0x4000, 0x12345, true, still, far, 0.0f, 1.0f, 1.0f, 1000.0f, k, steps);
  const HeardStart kept = heardStart(0x4000, 0x12345, false, still, far, 0.0f, 1.0f, 1.0f, 1000.0f, k, steps);
  CHECK(kept.volume == mirrored.volume);
  CHECK(mirrored.pan == (kept.pan >= 0x80 ? 0xFF - kept.pan : kept.pan));
  CHECK(kept.pitch == shiftedPitch(0x4000, h.pitchStep, 1.0f));
}

}  // namespace

int main() {
  levelCurveCases();
  speedVolumeCases();
  shiftedPitchCases();
  warpedPanCases();
  closestCases();
  headingCases();
  coneCases();
  integerCases();
  engineCurveCases();
  polynomialCases();
  hearingCases();
  if (g_failures == 0) std::printf("sound space: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

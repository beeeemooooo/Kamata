// The reverb of src/audio (docs/behaviour/audio-mixer.md 8): the tick's formula over made-up modes (exact numbers: the first taps of an impulse, a feedback that wraps the work area,
// silence from volumes of zero, saturation), the two resamplers (gain, impulse responses, latency), the engine over both, and the mixer's use of it (a send and a depth make a tail, a mode
// set empties the reverb, a depth alone keeps it, unknown modes are counted, each half and each side separate). Made-up samples and modes only.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "assets/sound/reverb_modes.h"
#include "assets/sound/sound_sample.h"
#include "audio/command.h"
#include "audio/mixer.h"
#include "audio/output_hash.h"
#include "audio/reverb.h"
#include "audio/reverb_core.h"
#include "audio/reverb_resampler.h"
#include "check.h"
#include "core/hash.h"
#include "driver_reverb_modes.h"
#include "reverb_fixture.h"

using namespace kamata;
using namespace kamata::audio;
using kamata::test::echoMode;
using kamata::test::echoModes;

int g_failures = 0;

namespace {

constexpr std::int16_t kFullDepth = 0x7FFF;

// ---- The tick ----------------------------------------------------------------------------------------------------------------------------------------------------------

// An impulse of 20,000 on the left of an echo of 2 units (8 ticks): it is stored at tick 0 (20,000 through the input volume, then the reflection: each product is shifted down by 15
// bits, so 0x7FFF is a little under one) and comes out 8 ticks later through the comb, the two pass-through all-passes and the depth, each stage losing the same way. Nothing comes out
// before, and nothing on the right.
void anImpulseComesBackAfterTheEchoWithTheExactNumbers() {
  ReverbCore core;
  CHECK(core.setMode(echoMode(2)));
  core.setDepth(kFullDepth, kFullDepth);
  std::int16_t left = 0, right = 0;
  core.tick(20000, 0, left, right);
  CHECK(left == 0 && right == 0);
  CHECK(core.peek(8 - 1) == 19998);   // the reflection's value, 8 samples ahead of the address of tick 0 (the address has moved one on)
  for (int tick = 1; tick < 8; ++tick) {
    core.tick(0, 0, left, right);
    CHECK(left == 0 && right == 0);
  }
  core.tick(0, 0, left, right);
  CHECK(left == 19996 && right == 0);   // 19998 through the comb (19997) and the depth (19996)
}

// A feedback: the echo goes into its own reflection at half, so the echoes come every 8 ticks at half the one before, across a work area (56 samples) that is passed through twice.
void aFeedbackWrapsAroundTheWorkArea() {
  ReverbCore core;
  assets::ReverbMode mode = echoMode(2, 0x4000);
  CHECK(core.setMode(mode));
  core.setDepth(kFullDepth, kFullDepth);
  std::vector<int> out;
  for (int tick = 0; tick < 130; ++tick) {
    std::int16_t left = 0, right = 0;
    core.tick(tick == 0 ? 20000 : 0, 0, left, right);
    out.push_back(left);
    CHECK(right == 0);
  }
  CHECK(out[8] > 19900 && out[8] <= 20000);
  for (int echo = 2; echo <= 16; ++echo) {
    const int expected = out[8] >> (echo - 1);
    CHECK(std::abs(out[8 * echo] - expected) <= 3 * echo);   // each pass loses a rounding or two
  }
  CHECK(std::abs(out[8 * 16]) <= 4);   // past the work area's two turns (7 echoes of 8 ticks fit in one), it has all gone on dying
  for (int tick = 1; tick < 130; ++tick)
    if (tick % 8 != 0) CHECK(std::abs(out[tick]) <= 2);   // between the echoes only the rounding's last step is left
}

void volumesOfZeroGiveSilence() {
  ReverbCore core;
  assets::ReverbMode mode;
  mode.workUnits = 16;
  CHECK(core.setMode(mode));
  core.setDepth(kFullDepth, kFullDepth);
  for (int tick = 0; tick < 100; ++tick) {
    std::int16_t left = 1, right = 1;
    core.tick(static_cast<std::int16_t>(tick * 300 - 15000), 32767, left, right);
    CHECK(left == 0 && right == 0);
  }
}

void aDepthOfZeroIsSilentAndANegativeOneInverts() {
  ReverbCore quiet, inverted;
  CHECK(quiet.setMode(echoMode(2)) && inverted.setMode(echoMode(2)));
  inverted.setDepth(-0x4000, 0);
  std::int16_t a = 0, b = 0, unused = 0;
  quiet.tick(20000, 0, a, unused);
  inverted.tick(20000, 0, b, unused);
  for (int tick = 1; tick <= 8; ++tick) {
    quiet.tick(0, 0, a, unused);
    inverted.tick(0, 0, b, unused);
  }
  CHECK(a == 0);
  CHECK(b == -9999);   // 19997 times -0x4000 over 0x8000 is -9998.5, and the shift rounds down
}

// The products of two full negative volumes: -0x8000 * -0x8000 over 0x8000 is 0x8000, which does not fit 16 bits and is held at 0x7FFF (the input volume), and a sum of four combs
// is held at the ends.
void whatDoesNotFitIsHeld() {
  ReverbCore core;
  assets::ReverbMode mode = echoMode(2);
  mode.fields[assets::reverb_field::vLIn] = -0x8000;
  CHECK(core.setMode(mode));
  std::int16_t left = 0, right = 0;
  core.tick(-0x8000, 0, left, right);
  CHECK(core.peek(8 - 1) == 32766);   // 0x7FFF through the reflection (0x7FFF * 0x7FFF over 0x8000), not a wrapped negative

  ReverbCore sum;
  mode = echoMode(2);
  namespace f = assets::reverb_field;
  mode.fields[f::vComb2] = mode.fields[f::vComb3] = mode.fields[f::vComb4] = 0x7FFF;   // four combs on the one tap
  mode.fields[f::mLComb2] = mode.fields[f::mLComb3] = mode.fields[f::mLComb4] = 0;
  CHECK(sum.setMode(mode));
  sum.setDepth(kFullDepth, kFullDepth);
  sum.tick(32767, 0, left, right);
  for (int tick = 1; tick <= 8; ++tick) sum.tick(0, 0, left, right);
  CHECK(left == 32766);   // four times 32,764 is held at 32,767, then the depth
  ReverbCore negative;
  mode.fields[f::vLIn] = -0x7FFF;
  CHECK(negative.setMode(mode));
  negative.setDepth(kFullDepth, kFullDepth);
  negative.tick(32767, 0, left, right);
  for (int tick = 1; tick <= 8; ++tick) negative.tick(0, 0, left, right);
  CHECK(left == -32767);   // held at -0x8000, then the depth: -0x8000 * 0x7FFF over 0x8000 is -0x7FFF
}

void aModeSetEmptiesTheWorkAreaAndTheDepth() {
  ReverbCore core;
  CHECK(core.setMode(echoMode(2)));
  core.setDepth(kFullDepth, kFullDepth);
  std::int16_t left = 0, right = 0;
  core.tick(20000, 0, left, right);
  CHECK(core.peek(7) != 0);
  CHECK(core.setMode(echoMode(2)));
  CHECK(core.peek(7) == 0);
  for (int tick = 0; tick < 9; ++tick) {
    core.tick(tick == 0 ? 20000 : 0, 0, left, right);
    CHECK(left == 0);   // the depth is 0 again
  }
  assets::ReverbMode none;
  CHECK(!core.setMode(none));   // no work area
  assets::ReverbMode huge;
  huge.workUnits = ReverbCore::kMaxUnits + 1;
  CHECK(!core.setMode(huge));
  CHECK(core.setMode([] {
    assets::ReverbMode largest;
    largest.workUnits = ReverbCore::kMaxUnits;
    return largest;
  }()));
}

// ---- The tick, pinned by hand ------------------------------------------------------------------------------------------------------------------------------------------

namespace f = assets::reverb_field;

// The reflections' sums reach past 16 bits: the reflected value, the wall's product (of two negatives: +0x8000) and the previous sample (negative, so it is subtracted) are 32,766 + 32,768 + 32,768 =
// 98,302, and its product with vIIR needs more than 32 bits. The value stored is held at the end of 16 bits, so it is 32,767: 98,302 * 0x7FFF over 0x8000 is 98,299, less the previous sample's 32,768 is 65,531.
void theReflectionOfExtremeValuesDoesNotOverflow() {
  assets::ReverbMode mode;
  mode.workUnits = 20;
  mode.fields[f::vIir] = 0x7FFF;
  mode.fields[f::vWall] = -0x8000;
  mode.fields[f::vLIn] = 0x7FFF;
  mode.fields[f::mLSame] = 5;   // written at sample 20 (the buffer address is 0 in the first tick), its previous sample is 19
  mode.fields[f::dLSame] = 3;   // read at sample 12
  ReverbCore core;
  CHECK(core.setMode(mode));
  core.poke(12, -0x8000);
  core.poke(19, -0x8000);
  std::int16_t left = 0, right = 0;
  core.tick(32767, 0, left, right);   // the input: 32,767 * 0x7FFF over 0x8000 is 32,766
  CHECK(core.peek(20 - 1) == 32767);   // (the buffer address has moved on one)
  // The same at the other end: -0x8000 in, 32,767 in the wall's tap and in the previous sample: -32,767 - 32,767 - 32,767 = -98,301, times vIIR -98,299, plus 32,767 is -65,532, held at -0x8000.
  ReverbCore mirror;
  CHECK(mirror.setMode(mode));
  mirror.poke(12, 32767);
  mirror.poke(19, 32767);
  mirror.tick(-0x8000, 0, left, right);
  CHECK(mirror.peek(20 - 1) == -0x8000);
}

// Eight values the formula has: the IIR with vIIR one half and no wall, its [m-1] term (the previous tick's value at the same place), the comb of a half, and two all-pass stages one unit (4 ticks) long, with
// the gains +1/2 and -1/2 and a depth of one half. An impulse of 8,000 (4,000 after the input volume) on one side; the stored values are 2,000, 1,000, 500, 250, 125 and 62 (-125 over two rounds down to -63), the
// combs half of them, the first all-pass's outputs 500, 250, 125, 62, 781 (the value -438 and the first tick's 1,000 back) and 390, the second's -250, -125, -63, -31, -16 (value 1,031, and 500) and -8,
// and the depth gives the numbers below: the left-over stage of the 4th tick on is the all-passes' feedback, in its sign and its size.
assets::ReverbMode handMode() {
  assets::ReverbMode mode;
  mode.workUnits = 48;
  mode.fields[f::vIir] = 0x4000;
  mode.fields[f::vComb1] = 0x4000;
  mode.fields[f::vApf1] = 0x4000;
  mode.fields[f::vApf2] = -0x4000;
  mode.fields[f::dApf1] = 1;
  mode.fields[f::dApf2] = 1;
  mode.fields[f::vLIn] = 0x4000;
  mode.fields[f::vRIn] = 0x4000;
  // Each side's taps in places of their own (16 samples apart), the rest at 0 with a volume of 0.
  mode.fields[f::mLSame] = 4;
  mode.fields[f::mLComb1] = 4;
  mode.fields[f::mLDiff] = 12;
  mode.fields[f::mLApf1] = 26;
  mode.fields[f::mLApf2] = 34;
  mode.fields[f::mRSame] = 8;
  mode.fields[f::mRComb1] = 8;
  mode.fields[f::mRDiff] = 20;
  mode.fields[f::mRApf1] = 30;
  mode.fields[f::mRApf2] = 38;
  return mode;
}

void theIirTheCombAndTheAllPassesFollowTheFormula() {
  const std::array<int, 6> expected = {-125, -63, -32, -16, -8, -4};
  for (int side = 0; side < 2; ++side) {   // the left side, then the right (its combs and all-passes)
    ReverbCore core;
    CHECK(core.setMode(handMode()));
    core.setDepth(0x4000, 0x4000);
    for (int tick = 0; tick < 6; ++tick) {
      std::int16_t left = 0, right = 0;
      core.tick(side == 0 && tick == 0 ? 8000 : 0, side == 1 && tick == 0 ? 8000 : 0, left, right);
      CHECK((side == 0 ? left : right) == expected[static_cast<std::size_t>(tick)]);
      CHECK((side == 0 ? right : left) == 0);
    }
  }
}

// A value that is stored by one side's diff line is read by the other's through its wall: [mLDiff] takes [dRDiff] and [mRDiff] takes [dLDiff]. With a half wall and the left's diff line reading the right's
// (one unit, 4 ticks, behind its write): a right impulse (stored in the right diff line as 2,000, 1,000, 500, ...) reaches the left output only 4 ticks later, the wall's half of it added to the half of the
// line's own previous value (500, 500, 375: through the comb and the depth 125, 125, 93). And the left's diff line is read by the right's in the same tick it is written, so a left impulse is heard on the right at
// once (the same numbers). The wall of zero shuts both.
assets::ReverbMode crossMode(bool rightIntoLeft, std::int16_t wall) {
  assets::ReverbMode mode;
  mode.workUnits = 60;
  mode.fields[f::vIir] = 0x4000;
  mode.fields[f::vWall] = wall;
  mode.fields[f::vComb1] = 0x4000;
  mode.fields[f::vLIn] = 0x4000;
  mode.fields[f::vRIn] = 0x4000;
  mode.fields[f::mLSame] = 4;
  mode.fields[f::mRSame] = 8;
  mode.fields[f::mLDiff] = 12;
  mode.fields[f::mRDiff] = 20;
  for (const std::size_t field : {f::dLSame, f::dRSame, f::mLComb1, f::mRComb1, f::mLComb2, f::mRComb2, f::mLComb3, f::mRComb3, f::mLComb4, f::mRComb4}) mode.fields[field] = 50;   // 50: nothing is ever written there
  mode.fields[f::mLApf1] = 30;
  mode.fields[f::mRApf1] = 34;
  mode.fields[f::mLApf2] = 38;
  mode.fields[f::mRApf2] = 42;
  mode.fields[f::dLDiff] = 50;
  mode.fields[f::dRDiff] = 50;
  if (rightIntoLeft) {
    mode.fields[f::dRDiff] = 19;   // one unit before the right's diff line
    mode.fields[f::mLComb1] = 12;
  } else {
    mode.fields[f::dLDiff] = 12;   // the left's diff line
    mode.fields[f::mRComb1] = 20;
  }
  return mode;
}

void theDiffLinesFeedTheOtherSide() {
  for (const bool rightIntoLeft : {true, false}) {
    for (const std::int16_t wall : {std::int16_t{0x4000}, std::int16_t{0}}) {
      ReverbCore core;
      CHECK(core.setMode(crossMode(rightIntoLeft, wall)));
      core.setDepth(0x4000, 0x4000);
      std::vector<int> heard, other;
      for (int tick = 0; tick < 8; ++tick) {
        std::int16_t left = 0, right = 0;
        const std::int16_t impulse = tick == 0 ? 8000 : 0;
        core.tick(rightIntoLeft ? 0 : impulse, rightIntoLeft ? impulse : 0, left, right);
        heard.push_back(rightIntoLeft ? left : right);
        other.push_back(rightIntoLeft ? right : left);
      }
      CHECK(other == std::vector<int>(8, 0));   // the side the impulse is in is not heard (its comb reads a place nothing is written to)
      if (wall == 0) {
        CHECK(heard == std::vector<int>(8, 0));
      } else if (rightIntoLeft) {
        CHECK((heard == std::vector<int>{0, 0, 0, 0, 125, 125, 93, heard[7]}));
        CHECK(heard[7] > 0);
      } else {
        CHECK((heard == std::vector<int>{125, 125, 93, 62, heard[4], heard[5], heard[6], heard[7]}));
      }
    }
  }
}

// ---- The tick against a direct transcription ----------------------------------------------------------------------------------------------------------------------------

// The formula written out as it reads (docs/behaviour/audio-mixer.md 8.3), in 64 bits, with nothing shared with the engine: every one of the 32 values different, so every tap has to be read from its own place
// and every volume applied to its own.
class DirectReverb {
 public:
  explicit DirectReverb(const assets::ReverbMode& mode) : mode_(mode), memory_(std::size_t{mode.workUnits} * 4, 0) {}

  void tick(std::int64_t inLeft, std::int64_t inRight, std::int64_t depthLeft, std::int64_t depthRight, std::int64_t& outLeft, std::int64_t& outRight) {
    const std::int64_t left = held(times(vol(f::vLIn), inLeft));
    const std::int64_t right = held(times(vol(f::vRIn), inRight));
    reflect(f::mLSame, f::dLSame, left);
    reflect(f::mRSame, f::dRSame, right);
    reflect(f::mLDiff, f::dRDiff, left);
    reflect(f::mRDiff, f::dLDiff, right);
    std::int64_t l = 0, r = 0;
    const std::size_t lc[4] = {f::mLComb1, f::mLComb2, f::mLComb3, f::mLComb4};
    const std::size_t rc[4] = {f::mRComb1, f::mRComb2, f::mRComb3, f::mRComb4};
    const std::size_t cv[4] = {f::vComb1, f::vComb2, f::vComb3, f::vComb4};
    for (int c = 0; c < 4; ++c) {
      l += times(vol(cv[c]), memory_[slot(addr(lc[c]))]);
      r += times(vol(cv[c]), memory_[slot(addr(rc[c]))]);
    }
    l = held(l);
    r = held(r);
    l = allPass(l, f::mLApf1, f::dApf1, f::vApf1);
    l = allPass(l, f::mLApf2, f::dApf2, f::vApf2);
    r = allPass(r, f::mRApf1, f::dApf1, f::vApf1);
    r = allPass(r, f::mRApf2, f::dApf2, f::vApf2);
    outLeft = held(times(l, depthLeft));
    outRight = held(times(r, depthRight));
    position_ = (position_ + 1) % static_cast<std::int64_t>(memory_.size());
  }

 private:
  static std::int64_t times(std::int64_t a, std::int64_t b) {
    const std::int64_t product = a * b;
    return product >= 0 ? product / 32768 : -((-product + 32767) / 32768);   // the product over 0x8000, rounded down
  }
  static std::int64_t held(std::int64_t v) { return std::clamp<std::int64_t>(v, -32768, 32767); }
  std::int64_t vol(std::size_t field) const { return mode_.fields[field]; }
  std::int64_t addr(std::size_t field) const { return std::int64_t{static_cast<std::uint16_t>(mode_.fields[field])} * 4; }
  std::size_t slot(std::int64_t offset) const {
    const std::int64_t n = static_cast<std::int64_t>(memory_.size());
    return static_cast<std::size_t>(((position_ + offset) % n + n) % n);
  }
  void reflect(std::size_t into, std::size_t from, std::int64_t input) {
    const std::int64_t previous = memory_[slot(addr(into) - 1)];
    const std::int64_t wall = times(memory_[slot(addr(from))], vol(f::vWall));
    memory_[slot(addr(into))] = static_cast<std::int16_t>(held(times(input + wall - previous, vol(f::vIir)) + previous));
  }
  std::int64_t allPass(std::int64_t x, std::size_t tap, std::size_t delay, std::size_t gainField) {
    const std::int64_t gain = vol(gainField);
    const std::size_t behind = slot(addr(tap) - addr(delay));
    x = held(x - times(gain, memory_[behind]));
    memory_[slot(addr(tap))] = static_cast<std::int16_t>(x);
    return held(times(x, gain) + memory_[slot(addr(tap) - addr(delay))]);
  }

  assets::ReverbMode mode_;
  std::vector<std::int16_t> memory_;
  std::int64_t position_ = 0;
};

void theTickEqualsADirectTranscriptionOverModesOfDistinctValues() {
  std::uint64_t seed = 0x9E3779B97F4A7C15ull;
  const auto next = [&seed] {
    seed = seed * 6364136223846793005ull + 1442695040888963407ull;
    return static_cast<std::uint32_t>(seed >> 33);
  };
  for (const std::int32_t volumeRange : {0x5000, 0x8000}) {   // the second reaches the ends of 16 bits: every held value, and the wraps of the work area
    assets::ReverbMode mode;
    mode.workUnits = 64;
    for (std::size_t v = 0; v < assets::kReverbFieldCount; ++v) {
      const bool volume = v == f::vIir || v == f::vWall || v == f::vApf1 || v == f::vApf2 || v == f::vLIn || v == f::vRIn || (v >= f::vComb1 && v <= f::vComb4);
      if (volume) mode.fields[v] = static_cast<std::int16_t>(static_cast<std::int32_t>(next() % (2 * volumeRange)) - volumeRange);
      else mode.fields[v] = static_cast<std::int16_t>(next() % 63 + (v == f::dApf1 || v == f::dApf2 ? 1 : 0));   // units inside the work area; the all-passes' delays are not zero
    }
    ReverbCore core;
    CHECK(core.setMode(mode));
    DirectReverb direct(mode);
    const std::int16_t depthLeft = 0x6000, depthRight = -0x5000;
    core.setDepth(depthLeft, depthRight);
    int differences = 0;
    for (int tick = 0; tick < 3000; ++tick) {
      const std::int16_t inLeft = static_cast<std::int16_t>(next() % 65536 - 32768), inRight = tick % 7 == 0 ? std::int16_t{32767} : static_cast<std::int16_t>(next() % 4000);
      std::int16_t left = 0, right = 0;
      std::int64_t directLeft = 0, directRight = 0;
      core.tick(inLeft, inRight, left, right);
      direct.tick(inLeft, inRight, depthLeft, depthRight, directLeft, directRight);
      if (left != directLeft || right != directRight) ++differences;
    }
    CHECK(differences == 0);
  }
}

// ---- The resamplers ----------------------------------------------------------------------------------------------------------------------------------------------

void theDecimatorKeepsDcAndDelaysByNineteenSamples() {
  ReverbDecimator down;
  for (int i = 0; i < 80; ++i) down.push(10000);
  CHECK(down.take() == 9999);   // the filter sums to 0x7FFE over 0x8000
  ReverbDecimator impulse;
  impulse.push(20000);
  for (int i = 0; i < 19; ++i) impulse.push(0);
  CHECK(impulse.take() == 10000);   // the centre tap, 0x4000: a half
  impulse.push(0);
  CHECK(impulse.take() == 0x2806 * 20000 / 0x8000);   // an odd sample later, the first tap (20000 * 0x2806 is positive, so the shift and the division agree)
  impulse.push(0);
  CHECK(impulse.take() == 0);   // the even offsets have none
}

void theInterpolatorKeepsDcAndPassesTheOutputsOfTheTicks() {
  ReverbInterpolator up;
  for (int i = 0; i < 60; ++i) up.push(10000);
  CHECK(up.aligned(10) == 10000 && up.aligned(11) == 10000);   // a sample on a tick's position is the tick's output as it is
  CHECK(up.between(10) == 9998 && up.between(11) == 9998);
  ReverbInterpolator impulse;
  impulse.push(20000);
  for (int i = 0; i < 10; ++i) impulse.push(0);
  CHECK(impulse.aligned(10) == 20000);
  impulse.push(0);
  CHECK(impulse.aligned(10) == 0 && impulse.aligned(11) == 20000);
  CHECK(impulse.between(11) == 0x2806 * 20000 / 0x4000);   // the sample after it is the first tap at twice the gain, from the tick before and the tick after
  CHECK(impulse.between(10) == -0x0B90 * 20000 / 0x4000 - 1);   // and the one after that is 3 samples from it: the second tap (the shift rounds the negative product down, the division toward zero)
}

// ---- The engine --------------------------------------------------------------------------------------------------------------------------------------------------

// An impulse of 20,000 on the left, for 4,000 frames of the echo mode 2 of the fixture (4 * 100 ticks: 800 frames): the left's output is a short ringing pulse whose centre of weight is the
// echo's 800 frames, the decimator's 19 and the interpolator's 20 late, and the right is silent.
void theEngineEchoesAtTheModesDelayPlusItsFiltersLatency() {
  for (int side = 0; side < 2; ++side) {
    Reverb reverb;
    CHECK(reverb.setMode(echoModes().modes[2]));
    reverb.setDepth(kFullDepth, kFullDepth);
    double weight = 0, moment = 0;
    for (int frame = 0; frame < 4000; ++frame) {
      std::int32_t left = 0, right = 0;
      reverb.process(frame == 0 && side == 0 ? 20000 : 0, frame == 0 && side == 1 ? 20000 : 0, left, right);
      const std::int32_t heard = side == 0 ? left : right;
      CHECK((side == 0 ? right : left) == 0);
      if (std::abs(heard) < 20) continue;   // the pulse, not the one or two the rounding leaves behind
      weight += std::abs(heard);
      moment += std::abs(heard) * static_cast<double>(frame);
    }
    CHECK(weight > 10000);
    const double centre = moment / weight;
    CHECK(centre > 841 - 0.25 && centre < 841 + 0.25);   // both sides: the 800 frames of the echo, and 41 of the filters (19 + 20 and the two frames of the tick's phase)
  }
}

void theEngineIsDeterministicAndAModeSetStartsItOver() {
  const auto run = [](Reverb& reverb) {
    std::uint64_t hash = core::kFnvOffset;
    for (int frame = 0; frame < 3000; ++frame) {
      std::int32_t left = 0, right = 0;
      reverb.process(frame % 97 == 0 ? 9000 : 0, frame % 89 == 0 ? -7000 : 0, left, right);
      hash = core::fnv1a64(&left, sizeof(left), hash);
      hash = core::fnv1a64(&right, sizeof(right), hash);
    }
    return hash;
  };
  Reverb a, b;
  CHECK(a.setMode(echoModes().modes[3]) && b.setMode(echoModes().modes[3]));
  a.setDepth(kFullDepth, 0x3000);
  b.setDepth(kFullDepth, 0x3000);
  const std::uint64_t first = run(a);
  CHECK(first == run(b));
  CHECK(a.setMode(echoModes().modes[3]));   // a mode set starts it over: depth 0 and an empty tail
  a.setDepth(kFullDepth, 0x3000);
  CHECK(run(a) == first);
}

// The game's own modes 2 and 3 (their values are those of the disc: tests/driver_reverb_modes.h, checked against the file by host_sound_reverb_modes_disc), run with no disc: an impulse on each side rings and
// then dies away, to what the rounding leaves (a quiet loop that sticks at one step: the shift rounds down, docs 8.3), and the whole output is one hash.
struct RingResult {
  std::int32_t peak = 0;        // the largest output
  std::int32_t residual = 0;    // the largest output in the last second
  std::uint64_t hash = core::kFnvOffset;
};

RingResult ring(const assets::ReverbMode& mode, std::int32_t impulse) {
  Reverb reverb;
  CHECK(reverb.setMode(mode));
  reverb.setDepth(kFullDepth, kFullDepth);
  RingResult result;
  constexpr int kFrames = 44100 * 20;
  for (int frame = 0; frame < kFrames; ++frame) {
    std::int32_t left = 0, right = 0;
    reverb.process(frame == 0 ? impulse : 0, frame == 100 ? -impulse / 2 : 0, left, right);
    result.peak = std::max({result.peak, std::abs(left), std::abs(right)});
    if (frame >= kFrames - 44100) result.residual = std::max({result.residual, std::abs(left), std::abs(right)});
    result.hash = core::fnv1a64(&left, sizeof(left), result.hash);
    result.hash = core::fnv1a64(&right, sizeof(right), result.hash);
  }
  return result;
}

void theGamesOwnModesRingAndDieAway() {
  const assets::ReverbMode two = test::driverMode(test::kDriverModeTwoUnits, test::kDriverModeTwo);
  const assets::ReverbMode three = test::driverMode(test::kDriverModeThreeUnits, test::kDriverModeThree);
  std::uint64_t all = core::kFnvOffset;
  for (const assets::ReverbMode* mode : {&two, &three}) {
    for (const std::int32_t impulse : {20000, -20000}) {
      const RingResult result = ring(*mode, impulse);
      CHECK(result.peak > 1000);            // it rings (measured 2,699 and 1,932 at the largest, for 20,000 in)
      CHECK(result.residual <= 2);          // and has died away, to the step or two the rounding sticks at (measured 1 or 2 after 19 seconds; an impulse of either sign)
      all = core::fnv1a64(&result.hash, sizeof(result.hash), all);
    }
  }
  CHECK(all == 0x32c2e02c17239de9ull);   // the hash of the four runs' every output, measured here (no other reference: it holds the numbers still, for every compiler and the sanitiser)
}

// ---- The mixer ---------------------------------------------------------------------------------------------------------------------------------------------------

class OneSample final : public SampleSource {
 public:
  explicit OneSample(std::vector<std::int16_t> frames) { sample_.frames = std::move(frames); }
  const assets::SoundSample* find(core::SampleRef ref) const override { return ref.bank == 1 && ref.sample == 0 ? &sample_ : nullptr; }

 private:
  assets::SoundSample sample_;
};

StartVoice start(std::uint32_t voice, bool send) {
  StartVoice command;
  command.voice = voice;
  command.sample = core::SampleRef{1, 0};
  command.pitch = PitchRatio{0x1000};
  command.left = kFullLevel;
  command.right = kFullLevel;
  command.envelope.sustainLevel = 15;
  command.reverbSend = send;
  return command;
}

Mixer makeMixer(const SampleSource& source, const assets::ReverbModes& modes) {
  Mixer mixer(source, nullptr, MixerOutput::Flat, &modes);
  mixer.apply(std::vector<Command>{SetReverb{2, 0, 0, 0}, SetReverb{3, 0, 0, 1}});   // the game's modes (host/sound_start_reverb.h), as the host starts every mixer
  return mixer;
}

std::vector<std::int32_t> renderLeft(Mixer& mixer, const std::vector<Command>& commands, std::uint32_t frames) {
  const auto out = mixer.render(commands, frames);
  std::vector<std::int32_t> left;
  for (std::size_t i = 0; i < out.size(); i += 2) left.push_back(out[i]);
  return left;
}

bool allZeroAfter(const std::vector<std::int32_t>& v, std::size_t from) {
  for (std::size_t i = from; i < v.size(); ++i) {
    if (v[i] != 0) return false;
  }
  return true;
}

void aSendAndADepthMakeATailAtTheModesDelay() {
  const OneSample source({10000});
  const assets::ReverbModes modes = echoModes();
  Mixer wet = makeMixer(source, modes);
  const auto heard = renderLeft(wet, {start(0, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000);
  CHECK(heard[0] == 10000);
  bool echo = false;
  for (std::size_t f = 1; f < 4000; ++f) echo = echo || heard[f] != 0;
  CHECK(echo);
  CHECK(allZeroAfter(std::vector<std::int32_t>(heard.begin() + 1, heard.begin() + 800), 0));   // nothing before the echo's delay
  // The second half is mode 3 (1,000 frames): the same send there comes later.
  Mixer second = makeMixer(source, modes);
  const auto later = renderLeft(second, {start(30, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 1}}, 4000);
  std::size_t firstEcho = 0, firstLater = 0;
  for (std::size_t f = 1; f < 4000 && (firstEcho == 0 || firstLater == 0); ++f) {
    if (firstEcho == 0 && heard[f] != 0) firstEcho = f;
    if (firstLater == 0 && later[f] != 0) firstLater = f;
  }
  CHECK(firstEcho != 0 && firstLater > firstEcho + 150);
}

void zeroDepthOrNoSendIsDryOnly() {
  const OneSample source({10000});
  const assets::ReverbModes modes = echoModes();
  Mixer noDepth = makeMixer(source, modes);
  CHECK(allZeroAfter(renderLeft(noDepth, {start(0, true), SetReverb{std::nullopt, 0, 0, 0}}, 4000), 1));
  Mixer noSend = makeMixer(source, modes);
  CHECK(allZeroAfter(renderLeft(noSend, {start(0, false), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000), 1));
  // A send switched off by its own command is the same, and one switched on by it is heard.
  Mixer switched = makeMixer(source, modes);
  CHECK(allZeroAfter(renderLeft(switched, {SetVoiceReverb{0, true}, SetVoiceReverb{0, false}, start(0, false), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000), 1));
  Mixer on = makeMixer(source, modes);
  CHECK(!allZeroAfter(renderLeft(on, {start(0, false), SetVoiceReverb{0, true}, SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000), 1));
  // A mixer with no modes has no reverb, and nothing is heard; it is not silent about it: the depth is counted, and a depth of zero (nothing asked for) is not.
  Mixer none(source, nullptr, MixerOutput::Flat);
  CHECK(allZeroAfter(renderLeft(none, {start(0, true), SetReverb{std::nullopt, 0, 0, 0}}, 4000), 1));
  CHECK(none.ignored().unknownMode == 0);
  CHECK(allZeroAfter(renderLeft(none, {SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000), 0));
  CHECK(none.ignored().unknownMode == 1);
}

void eachHalfAndEachSideHasItsOwnReverb() {
  const OneSample source({10000});
  const assets::ReverbModes modes = echoModes();
  // Voice 30 is in the second half: a reverb on the first half alone does not touch it, and the second half's does.
  Mixer first = makeMixer(source, modes);
  CHECK(allZeroAfter(renderLeft(first, {start(30, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 4000), 1));
  Mixer second = makeMixer(source, modes);
  CHECK(!allZeroAfter(renderLeft(second, {start(30, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 1}}, 4000), 1));
  // The depth is per side: a right depth of 0 leaves the right silent.
  Mixer sided = makeMixer(source, modes);
  const auto out = sided.render(std::vector<Command>{start(0, true), SetReverb{std::nullopt, kFullDepth, 0, 0}}, 4000);
  bool rightTail = false, leftTail = false;
  for (std::size_t f = 1; f < 4000; ++f) {
    leftTail = leftTail || out[2 * f] != 0;
    rightTail = rightTail || out[2 * f + 1] != 0;
  }
  CHECK(leftTail && !rightTail);
}

void theDepthScalesTheWetAndANegativeOneInverts() {
  const OneSample source({10000, 9000, 8000, 7000});
  const assets::ReverbModes modes = echoModes();
  const auto peak = [&](std::int16_t depth) {
    Mixer mixer = makeMixer(source, modes);
    const auto heard = renderLeft(mixer, {start(0, true), SetReverb{std::nullopt, depth, depth, 0}}, 4000);
    std::int32_t best = 0;
    for (std::size_t f = 4; f < heard.size(); ++f)
      if (std::abs(heard[f]) > std::abs(best)) best = heard[f];
    return best;
  };
  const std::int32_t full = peak(kFullDepth), half = peak(0x4000), inverted = peak(-0x4000);
  CHECK(full != 0 && std::abs(full - 2 * half) <= 4);
  CHECK(std::abs(inverted + half) <= 1);   // the same size, the other sign (the shift rounds down, so up to one apart)
}

void modesAreCountedAndAModeSetEmptiesTheTailButADepthDoesNot() {
  const OneSample source({10000});
  const assets::ReverbModes modes = echoModes();
  Mixer mixer = makeMixer(source, modes);
  mixer.render(std::vector<Command>{SetReverb{99, 100, 100, 0}, SetReverb{1, 100, 100, 5}}, 1);
  CHECK(mixer.ignored().unknownMode == 1 && mixer.ignored().badHalf == 1);
  Mixer none(source, nullptr, MixerOutput::Flat);
  none.render(std::vector<Command>{SetReverb{2, 100, 100, 0}}, 1);
  CHECK(none.ignored().unknownMode == 1);
  // A depth alone goes on with the tail: rendering in two pieces with a depth between equals one render.
  Mixer a = makeMixer(source, modes);
  Mixer b = makeMixer(source, modes);
  const auto whole = renderLeft(a, {start(0, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 3000);
  renderLeft(b, {start(0, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 1500);
  const auto rest = renderLeft(b, {SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 1500);
  CHECK(std::vector<std::int32_t>(whole.begin() + 1500, whole.end()) == rest);
  // A mode set (the same mode too) empties it: nothing of the first second is heard in the second.
  Mixer c = makeMixer(source, modes);
  renderLeft(c, {start(0, true), SetReverb{std::nullopt, kFullDepth, kFullDepth, 0}}, 500);
  const auto emptied = renderLeft(c, {SetReverb{2, kFullDepth, kFullDepth, 0}}, 3000);
  CHECK(allZeroAfter(emptied, 0));
}

void theMixedOutputHashIsStable() {
  const OneSample source({10000, -5000, 7000, 0, 3000});
  const assets::ReverbModes modes = echoModes();
  const auto run = [&] {
    Mixer mixer = makeMixer(source, modes);
    std::uint64_t hash = core::kFnvOffset;
    for (int tick = 0; tick < 6; ++tick) {
      std::vector<Command> commands;
      if (tick == 0) commands = {SetReverb{4, 0x2000, 0x1800, 0}, start(1, true), start(30, true), SetReverb{std::nullopt, 0x1000, 0x1000, 1}};
      if (tick == 3) commands = {start(1, true)};
      hash = hashOutput(mixer.render(commands, 800), hash);
    }
    return hash;
  };
  CHECK(run() == run());
  // A literal, so every compiler and the sanitiser check the same number (this made-up script of commands has no other reference): FNV-1a 64 of the mixed samples.
  CHECK(run() == 0x0A40BE0F5A9E3386ull);
}

}  // namespace

int main() {
  anImpulseComesBackAfterTheEchoWithTheExactNumbers();
  aFeedbackWrapsAroundTheWorkArea();
  volumesOfZeroGiveSilence();
  aDepthOfZeroIsSilentAndANegativeOneInverts();
  whatDoesNotFitIsHeld();
  aModeSetEmptiesTheWorkAreaAndTheDepth();
  theReflectionOfExtremeValuesDoesNotOverflow();
  theIirTheCombAndTheAllPassesFollowTheFormula();
  theDiffLinesFeedTheOtherSide();
  theTickEqualsADirectTranscriptionOverModesOfDistinctValues();
  theDecimatorKeepsDcAndDelaysByNineteenSamples();
  theInterpolatorKeepsDcAndPassesTheOutputsOfTheTicks();
  theEngineEchoesAtTheModesDelayPlusItsFiltersLatency();
  theEngineIsDeterministicAndAModeSetStartsItOver();
  theGamesOwnModesRingAndDieAway();
  aSendAndADepthMakeATailAtTheModesDelay();
  zeroDepthOrNoSendIsDryOnly();
  eachHalfAndEachSideHasItsOwnReverb();
  theDepthScalesTheWetAndANegativeOneInverts();
  modesAreCountedAndAModeSetEmptiesTheTailButADepthDoesNot();
  theMixedOutputHashIsStable();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("audio reverb: all checks passed\n");
  return 0;
}

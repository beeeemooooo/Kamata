#pragma once
// 0x211500 (first entry): a countdown that starts when the engine speed rises above its ceiling minus 1000 (in game mode 2) and
// runs down by the time step; `progress` goes from 0 to 1 over it and is 1 when it ends or is cancelled. The role is assumed from
// the arithmetic; the names say what each value does in it. A pure function of values; the stage that fills it from the
// car is stepCarOverRev (engine_stage.h).

namespace kamata::sim {

struct OverRevState {
  float remaining;  // seconds left; 0 when idle
  float total;      // the length the countdown started with
  float progress;   // 1 - remaining / total, 1 when the countdown is over
};

struct OverRevInputs {
  int gameMode;     // the countdown can start only in mode 2
  float revs;       // the engine speed
  float ceiling;    // the engine data's shift-up revs of the first gear; the countdown starts 1000 below it
  float dt;
  float slipRate;   // above zero ends the countdown at once
};

namespace over_rev_detail {
constexpr int kStartingMode = 2;
constexpr float kStartBelowCeiling = 1000.0f;  // the countdown starts this far below the ceiling...
constexpr float kFullRange = 1000.0f;          // ...and reaches its full length this far above that
constexpr float kLongest = 3.0f;               // seconds
}  // namespace over_rev_detail

inline OverRevState updateOverRev(OverRevState s, const OverRevInputs& in) {
  using namespace over_rev_detail;
  if (in.gameMode == kStartingMode) {
    const float start = in.ceiling - kStartBelowCeiling;
    if (start < in.revs) {
      float over = in.revs - start;
      if (kFullRange < over) over = kFullRange;
      const float length = (over / kFullRange) * kLongest;
      s.remaining = length;
      s.total = length;
    }
  }
  if (0.0f < s.remaining) {
    const float ratio = s.remaining / s.total;
    s.remaining = s.remaining - in.dt;
    s.progress = 1.0f - ratio;
    if (s.remaining < 0.0f) {
      s.remaining = 0.0f;
      s.progress = 1.0f;
    }
    if (0.0f < in.slipRate) {
      s.progress = 1.0f;
      s.remaining = 0.0f;
    }
  }
  return s;
}

}  // namespace kamata::sim

#pragma once
// The gates of PLAN 4 read from a frame log (PLAN 6.4): the figures of a run and whether each gate holds. Pure and integer (percentages of means are whole-number
// arithmetic on values the reading of the log bounds, so nothing overflows), so the same log gives the same report everywhere; `kamatatool perf` prints it. Kept in
// `render/present/plan` rather than in the tool so that an in-game overlay can read the same gates; nothing in the renderer's runtime path includes it.
#include <cstdint>
#include <string>
#include <vector>

#include "render/present/plan/frame_log.h"

namespace kamata::render {

// The limits, defaults from PLAN 4. `refreshPeriodNs` is the display's (0: unknown, the pacing gate is skipped).
struct FrameLimits {
  std::int64_t refreshPeriodNs = 0;
  std::int64_t intervalToleranceNs = 500'000;   // "no display interval outside +-0.5 ms of a refresh multiple": a worst of exactly this passes
  std::int64_t motionErrorNs = 500'000;         // "motion error under 0.5 ms": a worst of exactly this fails
  std::int64_t cpuBudgetNs = 1'700'000;         // "CPU about 1.7 ms a frame over all threads": a mean of exactly this passes
  std::int64_t regressionPercent = 10;          // "a regression of more than 10 % in any pass needs a cause": exactly this passes (at most 1000)
};

enum class GateState : std::uint8_t { Passed, Failed, Skipped };

struct Figure {
  std::string name;
  std::int64_t value = 0;
};

struct GateResult {
  std::string name;
  GateState state = GateState::Skipped;
  std::string detail;   // why, in a sentence: what was measured against what, or what was missing
};

struct FrameReport {
  std::vector<Figure> figures;
  std::vector<GateResult> gates;
  bool passed() const;        // no gate failed (a skipped gate is not a pass of its item: see `skipped`)
  std::size_t skipped() const;
};

// The figures and gates of `log`; with a `baseline` log of the same kind, the "regression" gate compares the mean CPU time of the frame and of each pass (a pass
// whose baseline mean is 0 fails on any growth). An empty log has no figures and every gate skipped.
FrameReport analyzeFrameLog(const std::vector<FrameLogRecord>& log, const FrameLimits& limits, const std::vector<FrameLogRecord>* baseline = nullptr);

}  // namespace kamata::render

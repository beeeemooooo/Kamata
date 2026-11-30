#include "render/present/plan/frame_gates.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <string>
#include <utility>

namespace kamata::render {

namespace {

// What one pass over the log counts.
struct Scan {
  std::uint64_t dropped = 0;           // the pacer's count
  std::uint64_t ticksStepped = 0;       // the ticks stepped over the pictures: per second of the run, the simulation's speed
  std::uint64_t missedFlips = 0;       // per frame: the periods the display interval holds beyond the first where the row has an interval, else the pacer's drops
  std::int64_t worstInterval = 0;      // the largest distance of an interval from a multiple of the period
  std::int64_t worstMotion = 0;        // the largest predicted-to-actual display time
  std::size_t intervals = 0;           // frames that had an interval to read
  std::size_t measured = 0;            // frames that had an actual display time
  std::vector<std::int64_t> cpuFrame;  // for the percentile
};

struct Means {
  std::int64_t frame = 0;
  std::array<std::int64_t, kLoggedPassCount> pass{};
  std::array<std::int64_t, kGpuOnlyPassCount> gpuExtra{};   // the GPU time of the K9 passes, over the frames that have one (0: no frame had it)
};

std::int64_t mean(std::int64_t sum, std::size_t count) { return count == 0 ? 0 : sum / static_cast<std::int64_t>(count); }

// Sums stay inside an int64: the reading of a log bounds a duration under 2^36 ns and the frames under 2^24.
Means meanCpu(const std::vector<FrameLogRecord>& log) {
  std::int64_t frame = 0;
  std::array<std::int64_t, kLoggedPassCount> pass{};
  for (const FrameLogRecord& r : log) {
    frame += r.cpuFrameNs;
    for (std::size_t p = 0; p < kLoggedPassCount; ++p) pass[p] += r.cpuPassNs[p];
  }
  Means m;
  m.frame = mean(frame, log.size());
  for (std::size_t p = 0; p < kLoggedPassCount; ++p) m.pass[p] = mean(pass[p], log.size());
  for (std::size_t p = 0; p < kGpuOnlyPassCount; ++p) {
    std::int64_t sum = 0, count = 0;
    for (const FrameLogRecord& r : log) {
      if (r.gpuExtraNs[p] == 0) continue;
      sum += r.gpuExtraNs[p];
      ++count;
    }
    m.gpuExtra[p] = mean(sum, static_cast<std::size_t>(count));
  }
  return m;
}

std::string ns(std::int64_t value) { return std::to_string(value) + " ns"; }

GateResult gate(const char* name, GateState state, std::string detail) {
  GateResult g;
  g.name = name;
  g.state = state;
  g.detail = std::move(detail);
  return g;
}

GateResult skippedGate(const char* name, const char* why) { return gate(name, GateState::Skipped, why); }

// The 99th percentile of the values (the lowest value that 99 % of them do not exceed).
std::int64_t percentile99(std::vector<std::int64_t> values) {
  if (values.empty()) return 0;
  std::sort(values.begin(), values.end());
  return values[(values.size() * 99 + 99) / 100 - 1];
}

Scan scan(const std::vector<FrameLogRecord>& log, std::int64_t period) {
  Scan s;
  bool first = true;   // the first row of the log: the run's first picture, whatever its number
  for (const FrameLogRecord& r : log) {
    const bool firstPicture = first;
    first = false;
    s.dropped += r.dropped;
    s.ticksStepped += r.ticksStepped;
    s.cpuFrame.push_back(r.cpuFrameNs);
    std::uint64_t missed = r.dropped;
    if (period > 0 && r.displayIntervalNs > 0) {
      ++s.intervals;
      const std::int64_t multiple = std::max<std::int64_t>((r.displayIntervalNs + period / 2) / period, 1);
      s.worstInterval = std::max(s.worstInterval, std::llabs(r.displayIntervalNs - multiple * period));
      // The display's own interval is the arbiter where the log has one: a picture the pacer counted as skipped (its prediction said so) that the display showed on time is no missed
      // flip (observed: the pacer's first prediction of a run is two periods after the next, and the display shows the first two pictures one period apart).
      missed = static_cast<std::uint64_t>(multiple - 1);
    }
    s.missedFlips += missed;
    if (r.actualDisplayNs != 0) {
      ++s.measured;
      // The first picture of a run is predicted before its window has flipped once (observed: 4.2 ms later than the pictures after it): it is not a sample of the motion.
      if (!firstPicture) s.worstMotion = std::max(s.worstMotion, std::llabs(r.actualDisplayNs - r.predictedDisplayNs));
    }
  }
  return s;
}

// The mean of a GPU time over the frames that have one (0: none yet), as a figure; none when no frame has it.
template <class Read>
void addGpuMean(std::vector<Figure>& figures, const std::vector<FrameLogRecord>& log, std::string name, Read read) {
  std::int64_t sum = 0, count = 0;
  for (const FrameLogRecord& r : log) {
    if (read(r) == 0) continue;
    sum += read(r);
    ++count;
  }
  if (count != 0) figures.push_back({std::move(name), mean(sum, static_cast<std::size_t>(count))});
}

std::vector<Figure> figuresOf(const std::vector<FrameLogRecord>& log, const Scan& s, const Means& now) {
  std::vector<Figure> figures = {{"frames", static_cast<std::int64_t>(log.size())},
                                 {"ticks", static_cast<std::int64_t>(log.back().ticks)},
                                 {"ticks_stepped", static_cast<std::int64_t>(s.ticksStepped)},
                                 {"dropped", static_cast<std::int64_t>(s.dropped)},
                                 {"missed_flips", static_cast<std::int64_t>(s.missedFlips)},
                                 {"worst_interval_error_ns", s.worstInterval},
                                 {"worst_motion_error_ns", s.worstMotion},
                                 {"cpu_frame_mean_ns", now.frame},
                                 {"cpu_frame_p99_ns", percentile99(s.cpuFrame)}};
  for (std::size_t p = 0; p < kLoggedPassCount; ++p) figures.push_back({std::string("cpu_") + loggedPassName(static_cast<LoggedPass>(p)) + "_mean_ns", now.pass[p]});
  // The GPU time per pass, the mean over the frames that have one (a row with 0 had none yet: frame_log.h), and no figure for a pass no frame timed. A reading that
  // is really 0 (an empty scope on a coarse counter) is counted as missing, which biases the mean up a little: a pass worth a figure is not that short.
  for (std::size_t p = 0; p < kLoggedPassCount; ++p) addGpuMean(figures, log, std::string("gpu_") + loggedPassName(static_cast<LoggedPass>(p)) + "_mean_ns", [p](const FrameLogRecord& r) { return r.gpuPassNs[p]; });
  // The passes K9 adds (frame log version 2), read the same way; and the video memory in use, the largest sample (a log of version 1 has neither: no figure).
  for (std::size_t p = 0; p < kGpuOnlyPassCount; ++p) addGpuMean(figures, log, std::string("gpu_") + gpuOnlyPassName(static_cast<GpuOnlyPass>(p)) + "_mean_ns", [p](const FrameLogRecord& r) { return r.gpuExtraNs[p]; });
  addGpuMean(figures, log, "gpu_frame_span_mean_ns", [](const FrameLogRecord& r) { return r.gpuFrameSpanNs; });   // version 3
  addGpuMean(figures, log, "gpu_end_from_start_mean_ns", [](const FrameLogRecord& r) { return r.gpuEndFromStartNs; });   // version 4
  addGpuMean(figures, log, "gpu_post_mean_ns", [](const FrameLogRecord& r) { return r.gpuPostNs; });   // version 5
  std::int64_t vramMax = 0;
  for (const FrameLogRecord& r : log) vramMax = std::max<std::int64_t>(vramMax, r.vramMiB);
  if (vramMax != 0) figures.push_back({"vram_max_mib", vramMax});
  return figures;
}

// 0 missed flips: where a row has the display's interval it is the arbiter (the periods it holds beyond the first); where it has none the pacer's drops stand.
GateResult missedFlipsGate(const Scan& s, std::size_t frames, std::int64_t period) {
  if (period <= 0) {
    return gate("missed_flips", s.dropped == 0 ? GateState::Skipped : GateState::Failed,
                std::to_string(s.dropped) + " dropped by the pacer; without the display's period the display intervals are not read");
  }
  return gate("missed_flips", s.missedFlips == 0 ? GateState::Passed : GateState::Failed,
              std::to_string(s.missedFlips) + " flips missed (the display's intervals where the log has them, else the pacer's drops), of " + std::to_string(frames) + " frames");
}

GateResult pacingGate(const Scan& s, const FrameLimits& limits) {
  if (limits.refreshPeriodNs <= 0 || s.intervals == 0) return skippedGate("pacing", "no refresh period given, or no display interval in the log");
  return gate("pacing", s.worstInterval <= limits.intervalToleranceNs ? GateState::Passed : GateState::Failed,
              "worst display interval is " + ns(s.worstInterval) + " from a refresh multiple, the limit " + ns(limits.intervalToleranceNs));
}

GateResult motionGate(const Scan& s, const FrameLimits& limits) {
  if (s.measured == 0) return skippedGate("motion", "the log has no actual display times");
  return gate("motion", s.worstMotion < limits.motionErrorNs ? GateState::Passed : GateState::Failed,
              "worst predicted-to-actual display time is " + ns(s.worstMotion) + ", it must be under " + ns(limits.motionErrorNs));
}

GateResult cpuBudgetGate(const Means& now, const FrameLimits& limits) {
  return gate("cpu_budget", now.frame <= limits.cpuBudgetNs ? GateState::Passed : GateState::Failed,
              "mean CPU time of a frame is " + ns(now.frame) + ", the budget " + ns(limits.cpuBudgetNs));
}

// The first mean (the frame, then the passes in column order, then the GPU time of the K9 passes) that grew by more than the limit against the baseline's.
GateResult regressionGate(const Means& now, const Means& before, const FrameLimits& limits) {
  const auto grew = [&](std::int64_t was, std::int64_t is) { return is * 100 > was * (100 + limits.regressionPercent); };
  if (grew(before.frame, now.frame)) return gate("regression", GateState::Failed, "the frame went from " + ns(before.frame) + " to " + ns(now.frame));
  for (std::size_t p = 0; p < kLoggedPassCount; ++p) {
    if (grew(before.pass[p], now.pass[p])) {
      return gate("regression", GateState::Failed, std::string("the ") + loggedPassName(static_cast<LoggedPass>(p)) + " pass went from " + ns(before.pass[p]) + " to " + ns(now.pass[p]));
    }
  }
  // The GPU time of a K9 pass is gated when both logs have it (a baseline of the own TAA has no anti_aliasing column to compare a run of FSR with: that is not a regression).
  for (std::size_t p = 0; p < kGpuOnlyPassCount; ++p) {
    if (before.gpuExtra[p] != 0 && now.gpuExtra[p] != 0 && grew(before.gpuExtra[p], now.gpuExtra[p])) {
      return gate("regression", GateState::Failed, std::string("the ") + gpuOnlyPassName(static_cast<GpuOnlyPass>(p)) + " GPU time went from " + ns(before.gpuExtra[p]) + " to " + ns(now.gpuExtra[p]));
    }
  }
  return gate("regression", GateState::Passed, "no mean grew by more than " + std::to_string(limits.regressionPercent) + " %");
}

}  // namespace

bool FrameReport::passed() const {
  return std::none_of(gates.begin(), gates.end(), [](const GateResult& g) { return g.state == GateState::Failed; });
}

std::size_t FrameReport::skipped() const {
  return static_cast<std::size_t>(std::count_if(gates.begin(), gates.end(), [](const GateResult& g) { return g.state == GateState::Skipped; }));
}

FrameReport analyzeFrameLog(const std::vector<FrameLogRecord>& log, const FrameLimits& limits, const std::vector<FrameLogRecord>* baseline) {
  FrameReport report;
  if (log.empty()) {
    for (const char* name : {"missed_flips", "pacing", "motion", "cpu_budget", "regression"}) report.gates.push_back(skippedGate(name, "the log has no frames"));
    return report;
  }
  const Scan s = scan(log, limits.refreshPeriodNs);
  const Means now = meanCpu(log);
  report.figures = figuresOf(log, s, now);
  report.gates.push_back(missedFlipsGate(s, log.size(), limits.refreshPeriodNs));
  report.gates.push_back(pacingGate(s, limits));
  report.gates.push_back(motionGate(s, limits));
  report.gates.push_back(cpuBudgetGate(now, limits));
  if (baseline == nullptr || baseline->empty()) {
    report.gates.push_back(skippedGate("regression", baseline == nullptr ? "no baseline log given" : "the baseline log has no frames"));
  } else {
    report.gates.push_back(regressionGate(now, meanCpu(*baseline), limits));
  }
  return report;
}

}  // namespace kamata::render

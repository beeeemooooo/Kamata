#pragma once
// PresentMon's CSV merged into a frame log (PLAN 6.4, docs/behaviour/render-present.md 6): the loop cannot know when a picture reached the display (the RHI gives no flip times),
// PresentMon can, so the display times of a run come from its capture and `kamatatool perf` then judges the pacing, the motion error and the missed flips on the merged log. Pure:
// text in, whole numbers out.
//
// The capture is PresentMon 2.x with its 1.x metrics (`--v1_metrics --qpc_time`), whose columns are fixed: `Application`, `Dropped` (1 when the present never reached the display),
// `msBetweenDisplayChange` (the time since the previous frame the display showed), `msUntilDisplayed` (from the present call to the display) and `QPCTime` (the present call, in
// performance-counter ticks). The program's clock is `std::chrono::steady_clock`, which is the performance counter on Windows (assumed: checked on the first display run), so a counter
// reading is converted to nanoseconds with the counter's frequency and lands on the log's timeline.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"
#include "render/present/plan/frame_log.h"   // kamata_render_frame_log

namespace kamata::tool {

// One present of the capture, in the capture's order.
struct PresentRow {
  std::int64_t startNs = 0;            // the present call, on the program's clock
  std::int64_t untilDisplayedNs = 0;   // from the call to the display (0 for a present that was not shown)
  std::int64_t betweenDisplayNs = 0;   // the display's interval before this frame (0 when not shown)
  bool displayed = false;
};

// Which rows of a capture are the program's: its application name (empty: every row) and its process (0: any).
struct PresentFilter {
  std::string application;
  std::int64_t processId = 0;
};

// The rows of `text` (the CSV of one capture; quoted fields allowed) that `filter` keeps; `qpcHz` is the performance counter's frequency (10,000,000 on Windows 10 and later). A
// time PresentMon could not give ("NA") is no time: a present with none of its time to the display is counted as not shown, and the first shown frame has no interval (0). Fails,
// naming the column or the line, for a header without the columns above, a row that does not read, a counter reading beyond what a frame log holds, or a capture of more than one
// swap chain among the kept rows (a frame log is one swap chain's).
core::Outcome<std::vector<PresentRow>> parsePresentMon(std::string_view text, std::int64_t qpcHz, const PresentFilter& filter);

struct MergeReport {
  std::size_t matched = 0;          // log rows that took a present's times
  std::size_t notDisplayed = 0;     // of those, presents the display never showed (counted in the row's `dropped`)
  std::size_t surplusPresents = 0;  // presents after the log's last row (ignored)
  std::size_t missingTail = 0;      // the log's last rows the capture has no present for (they keep no display time)
};

// How many of the log's first rows are checked against their present, and how far a present may be from its row's prediction (both on the program's clock): the log predicts
// each picture's display a frame or so ahead of its present call, so a first present a tenth of a second away is another run, or another swap chain.
constexpr std::size_t kCheckedPairs = 16;
// How many of the log's last rows the capture may lack (it ends with the program).
constexpr std::size_t kLargestMissingTail = 2;
constexpr std::int64_t kLargestPairOffsetNs = 100'000'000;

// Gives row i of `log` the times of present i: `actualDisplayNs` is the call plus the time until display, `displayIntervalNs` the display's interval; a present the display never
// showed adds one to `dropped` (the missed-flips gate counts the pacer's drops and these alike) and has no times. The capture and the log must be of the same run, one present to a row: fails when the capture has more than `kLargestMissingTail` fewer presents than the log, or when the first rows' presents are not near their predictions (`kLargestPairOffsetNs`).
core::Outcome<MergeReport> mergePresents(std::vector<render::FrameLogRecord>& log, const std::vector<PresentRow>& presents);

}  // namespace kamata::tool

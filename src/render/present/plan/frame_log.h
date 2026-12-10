#pragma once
// The frame log's record and its CSV (PLAN 6.4, docs/behaviour/render-present.md 6): one row for every presented frame, all whole numbers (times in nanoseconds), so
// the text of a run is the same on every compiler and the gates of PLAN 4 can be read from it by `kamatatool perf` with no GUI and no human. The record, its text
// and the reading of the text are here and pure; the loop fills the record and the host's sink (`src/host/frame_log_sink.h`) writes the lines to a file.
// GPU time per pass is a column from K3 R1b: the passes name their scopes with render/pass_names.h (CommandList::beginScope), Device::takeScopeTimes gives each
// scope's GPU time with the fence of the list that held it, and the loop that knows which frame that list belonged to fills `gpuPassNs`.
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"

namespace kamata::render {

// The passes whose CPU time a frame logs, in column order.
enum class LoggedPass : std::uint8_t { Scene, Resolve, Hud, Compose, kCount };
constexpr std::size_t kLoggedPassCount = static_cast<std::size_t>(LoggedPass::kCount);
const char* loggedPassName(LoggedPass pass);
// The passes K9 adds, which have a GPU time column and no CPU one (the column is 0 in a frame that does not draw the pass), in column order.
enum class GpuOnlyPass : std::uint8_t { TlasBuild, RtShadows, RtReflections, AntiAliasing, kCount };
constexpr std::size_t kGpuOnlyPassCount = static_cast<std::size_t>(GpuOnlyPass::kCount);
const char* gpuOnlyPassName(GpuOnlyPass pass);

// The header's version: 1 is the four passes' columns (K3 and after), 2 (K9 C0) adds the GPU time of each GpuOnlyPass and the video memory in use, 3 (K9 AA1) the GPU span of the frame's
// command list (since K10 deck pacing, from the first list's first stamp to the last list's last: a picture's scene pass is recorded in parts, each its own list), 4 (K10 deck pacing) the time from the picture's CPU start to the GPU's end of it.
// **Version 4's `gpu_frame_span_ns` is not comparable with version 3's** when the picture was recorded in parts: it then runs from the first list's first stamp to the last list's last and holds the GPU's idle time between the lists
// (waiting for the CPU to submit the next part); in a version 3 log, and for a picture of one list, it is the one list's length. Compare `gpu_end_from_start_ns` and the passes' columns across versions, not the span.
// 5 (K10 cinematic parts) the GPU time of the post passes (the cinematic's and the flyover's effects over the scene: the pre-grade layer's laying over it, the grade, the depth of field, the fades), which no other column holds.
// 6 (K13 round 10, the Mac's rate ladder) the picture period of the pacing in force (`picture_period_ns`: the ladder's level, 8,333,333 at 120 a second, 16,666,666 at 60 (two of the display's periods)), so a visible run shows the level of every picture.
// The log a run writes is the newest; the reading takes all of them (a column a version lacks reads 0).
constexpr unsigned kFrameLogVersion = 6;

struct FrameLogRecord {
  std::uint64_t frame = 0;                     // the picture's number
  std::uint64_t ticks = 0;                     // simulation ticks run up to and including this frame
  std::int64_t predictedDisplayNs = 0;         // when the picture was predicted to appear
  std::int64_t actualDisplayNs = 0;            // when it did appear, 0 if the display gave no time
  // The time from the previous picture reaching the display to this one reaching it (the difference of two actual display times), 0 for the first picture and
  // when the display gave no time. It is the DISPLAY's interval, not the time between two present calls: PLAN 4's pacing gate is about what the display showed.
  std::int64_t displayIntervalNs = 0;
  std::uint32_t dropped = 0;                   // pictures the pacer counted as skipped before this one
  std::uint32_t ticksStepped = 0;              // the ticks the simulation stepped before this picture (0 or 1; more only for a pacing that catches up: their sum over time is the ticks a second)
  std::uint32_t pacingEvent = 0;               // a `PacingEventKind` the presenter told with this picture (0: none): the row where the pacing switched
  std::int64_t cpuFrameNs = 0;                 // the frame's CPU time over all threads
  std::array<std::int64_t, kLoggedPassCount> cpuPassNs{};  // the CPU time spent recording each pass
  // The GPU time each pass took, from the RHI's scope times; 0 for a pass that did not run or whose list the GPU had not finished when the row was written. The
  // GPU's timings of a frame arrive a few frames late: the loop writes the row for a frame when they have (or leaves it 0, which a log cannot tell from a
  // pass that took no time: the figure is read as a mean over the frames that have it).
  std::array<std::int64_t, kLoggedPassCount> gpuPassNs{};
  // Version 2: the GPU time of the passes K9 adds, read as gpuPassNs is (0: the pass did not run, or its time is not in yet); and the video memory the adapter's local segment has in use (MiB,
  // `Device::memoryInfo`, sampled every 60 frames and carried between samples; 0: not sampled or not known).
  std::array<std::int64_t, kGpuOnlyPassCount> gpuExtraNs{};
  std::uint32_t vramMiB = 0;
  // Version 3: the GPU time from the first command of the frame's list to its last (a scope around the whole list), read as gpuPassNs is; its excess over the sum of the passes' scopes is the
  // time the GPU spent between them (barriers, heap switches, idle waits). 0: not timed yet.
  std::int64_t gpuFrameSpanNs = 0;
  // Version 4: the time from the picture's CPU start (the loop's clock before the picture's ticks, `pictureStartNs`) to the GPU's end of the picture (its last list's last stamp, related to the host's steady clock by the
  // queue's clock calibration, `rhi::ScopeTime::endHostNs`), read as gpuPassNs is. It is what must stay under the display's period for the picture's flip to be made on a swap chain that holds one frame
  // (the picture's CPU work and its GPU work then run one after the other). 0: not timed yet, the device cannot calibrate, or the loop's clock is not the steady clock (a deterministic run's counter).
  std::int64_t gpuEndFromStartNs = 0;
  // Version 5: the GPU time of the post passes' scope (`kPostPassName`; the passes' own columns do not hold it), read as gpuPassNs is; 0: no such pass in the picture, or its time is not in yet.
  std::int64_t gpuPostNs = 0;
  // Version 6: the pacing's picture period for this picture (`FrameTiming::picturePeriod`); 0 in an older log.
  std::int64_t picturePeriodNs = 0;
  // Not columns: what the collector needs to time the row. The fence of the picture's first list (`firstFence`, 0: the picture is one list, its last), and the loop's clock at the picture's start (0: none).
  std::uint64_t firstFence = 0;
  std::int64_t pictureStartNs = 0;
};

// What the reading of a log accepts (so that the analysis' arithmetic cannot overflow): a timestamp is under 2^62 ns, a duration (an interval, a CPU time) under 2^36
// ns (68 s), every number is non-negative, and a log has at most 2^24 frames.
constexpr std::int64_t kLargestTimestampNs = std::int64_t{1} << 62;
constexpr std::int64_t kLargestDurationNs = std::int64_t{1} << 36;
constexpr std::size_t kMostFrames = std::size_t{1} << 24;

// The first line of the file: the column names, comma separated (the version's; the newest by default).
std::string frameLogHeader(unsigned version = kFrameLogVersion);
// The version a header line is of; 0 when it is none of them.
unsigned frameLogVersionOf(std::string_view header);
// One row, no newline (the columns of the version).
std::string formatFrameLogRow(const FrameLogRecord& record, unsigned version = kFrameLogVersion);

struct ParsedFrameLog {
  std::vector<FrameLogRecord> records;
  // The last line had no newline and was not a whole row (the run stopped while it was being written): it is left out, and this says so.
  bool truncatedTail = false;
  unsigned version = kFrameLogVersion;   // the header's version
};

// The whole text (a header line, a leading byte-order mark allowed, then the rows). A line that is not a row of this format, a number outside the limits above, or a
// header that is not this one fails with its line number and the column; only an unfinished last line is forgiven (`truncatedTail`).
core::Outcome<ParsedFrameLog> parseFrameLog(std::string_view text);

}  // namespace kamata::render

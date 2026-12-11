// The frame log (src/render/present/plan/frame_*, src/host/frame_log_sink): the record's text and its reading, the sink's file, and the gates of PLAN 4 read from a log.
// `--emit <dir>` writes the logs the kamatatool `perf` test reads (a good 240 Hz run, the same run with a late flip and a CPU regression, a run cut off in the middle of
// a row, and a log with no frames). What each check protects is stated at it.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

#include "check.h"
#include "host/frame_log_sink.h"
#include "render/present/plan/frame_gates.h"

using namespace kamata::render;

int g_failures = 0;

namespace {

constexpr std::int64_t kPeriod = 4'166'667;  // 240 Hz

// A steady 240 Hz run of `frames` frames: intervals of one period, the predicted time within 20 us of the actual one, 1.0 ms of CPU a frame.
std::vector<FrameLogRecord> steadyRun(std::size_t frames) {
  std::vector<FrameLogRecord> log;
  for (std::size_t k = 0; k < frames; ++k) {
    FrameLogRecord r;
    r.frame = k;
    r.ticks = k / 4 + 1;
    r.ticksStepped = k % 4 == 0 ? 1 : 0;   // a tick before every fourth picture; one picture (the 5th) steps two and carries the pacing event of a switch
    if (k == 4) {
      r.ticksStepped = 2;
      r.pacingEvent = 1;
    }
    r.predictedDisplayNs = 1'000'000 + static_cast<std::int64_t>(k) * kPeriod;
    r.actualDisplayNs = r.predictedDisplayNs + (k % 2 == 0 ? 20'000 : -20'000);
    r.displayIntervalNs = k == 0 ? 0 : kPeriod;
    r.cpuFrameNs = 1'000'000;
    r.cpuPassNs = {400'000, 200'000, 100'000, 50'000};
    r.gpuPassNs = {1'200'000, 300'000, 0, 80'000};  // the HUD had no GPU time in this made log: the figure is the mean over frames that have one
    log.push_back(r);
  }
  return log;
}

// A gate by name; a missing one fails the check instead of crashing the test.
GateState stateOf(const FrameReport& report, const char* name) {
  for (const GateResult& g : report.gates)
    if (g.name == name) return g.state;
  CHECK(!"the report has a gate of that name");
  return GateState::Skipped;
}

std::int64_t figureOf(const FrameReport& report, const char* name) {
  for (const Figure& f : report.figures)
    if (f.name == name) return f.value;
  return -1;
}

bool writeLog(const std::string& path, const std::vector<FrameLogRecord>& log) {
  auto sink = kamata::host::FrameLogSink::open(path);
  if (!sink.ok()) return false;
  for (const FrameLogRecord& r : log)
    if (!sink.value->append(r).ok()) return false;
  return sink.value->close().ok();
}

std::string textOf(const std::vector<FrameLogRecord>& log) {
  std::string text = frameLogHeader() + "\n";
  for (const FrameLogRecord& r : log) text += formatFrameLogRow(r) + "\n";
  return text;
}

// A flip missed at frame 500 and the scene pass 30 % slower (the frame 12 %): the late flip is seen by the pacer (`dropped`) and by the display interval.
std::vector<FrameLogRecord> troubledRun() {
  std::vector<FrameLogRecord> log = steadyRun(1000);
  log[500].displayIntervalNs = 2 * kPeriod;
  log[500].dropped = 1;
  for (FrameLogRecord& r : log) {
    r.cpuPassNs[0] = 520'000;
    r.cpuFrameNs += 120'000;
  }
  return log;
}

FrameLimits limitsAt240() {
  FrameLimits limits;
  limits.refreshPeriodNs = kPeriod;
  return limits;
}

void checkText() {
  const std::vector<FrameLogRecord> run = steadyRun(8);
  const std::string text = textOf(run);
  const auto parsed = parseFrameLog(text);
  CHECK(parsed.ok() && parsed.value.records.size() == 8 && !parsed.value.truncatedTail);
  bool same = parsed.ok();
  for (std::size_t k = 0; same && k < run.size(); ++k) same = formatFrameLogRow(parsed.value.records[k]) == formatFrameLogRow(run[k]) && parsed.value.records[k].cpuPassNs == run[k].cpuPassNs && parsed.value.records[k].gpuPassNs == run[k].gpuPassNs;
  CHECK(same);

  // What is not a row of this format is refused with its line (and the column): a wrong header, too few and too many columns, a letter, a sign, a space, a number
  // that overflows, a negative one, one past the bounds; a dropped count past 32 bits.
  const std::string good = formatFrameLogRow(run[1]);
  const auto refusedAt = [&](const std::string& row, const char* where) {
    const auto result = parseFrameLog(frameLogHeader() + "\n" + row + "\n" + good + "\n");
    return !result.ok() && result.error.find(where) != std::string::npos;
  };
  CHECK(parseFrameLog("frame,ticks\n1,2\n").error.find("line 1") != std::string::npos);
  CHECK(refusedAt("1,2,3", "line 2"));
  CHECK(refusedAt(good + ",5", "line 2"));
  CHECK(refusedAt("x" + good, "column frame"));
  CHECK(refusedAt("+" + good, "column frame"));
  CHECK(refusedAt("-1" + good.substr(good.find(',')), "column frame"));
  CHECK(refusedAt(" " + good, "column frame"));
  CHECK(refusedAt("99999999999999999999" + good.substr(good.find(',')), "column frame"));
  FrameLogRecord big = run[1];
  big.cpuFrameNs = kLargestDurationNs;
  CHECK(refusedAt(formatFrameLogRow(big), "column cpu_frame_ns"));
  big = run[1];
  big.cpuFrameNs = -1;
  CHECK(refusedAt(formatFrameLogRow(big), "column cpu_frame_ns"));
  big = run[1];
  big.predictedDisplayNs = kLargestTimestampNs;
  CHECK(refusedAt(formatFrameLogRow(big), "column predicted_display_ns"));
  big = run[1];
  big.gpuPassNs[1] = std::int64_t{1} << 40;
  CHECK(refusedAt(formatFrameLogRow(big), "column gpu_resolve_ns"));
  big.gpuPassNs[1] = 0;
  big.cpuPassNs[2] = -5;
  CHECK(refusedAt(formatFrameLogRow(big), "column cpu_hud_ns"));
  big = run[1];
  big.dropped = 7;
  std::string wide = formatFrameLogRow(big);  // the dropped column is the sixth: make it 2^32
  const std::size_t fifth = wide.find(',', wide.find(',', wide.find(',', wide.find(',', wide.find(',') + 1) + 1) + 1) + 1);
  wide.replace(fifth + 1, 1, "4294967296");
  CHECK(refusedAt(wide, "column dropped"));
  CHECK(!parseFrameLog("").ok());
  CHECK(parseFrameLog(frameLogHeader() + "\r\n" + formatFrameLogRow(run[1]) + "\r\n").ok());
  CHECK(parseFrameLog("\xEF\xBB\xBF" + text).ok());  // a byte-order mark before the header

  // A run that stopped in the middle of a row: the unfinished last line is left out and said, only that one; a bad line before the end is still an error.
  const std::string cut = text.substr(0, text.size() - 20);
  const auto truncated = parseFrameLog(cut);
  CHECK(truncated.ok() && truncated.value.truncatedTail && truncated.value.records.size() == 7);
  CHECK(!parseFrameLog(frameLogHeader() + "\nnot a row\n" + good + "\n").ok());
  CHECK(parseFrameLog(frameLogHeader() + "\n" + good).ok());  // a whole last row with no newline is a row, not a truncation
  CHECK(!parseFrameLog(frameLogHeader() + "\n" + good).value.truncatedTail);
}

// K9 C0: the header's version. The new header adds the GPU time of the passes K9 adds and the video memory; the old header (four passes) still reads, its missing columns 0, and `analyzeFrameLog` makes
// no figure of what a log lacks.
void checkVersions() {
  CHECK(kFrameLogVersion == 6 && frameLogHeader() == frameLogHeader(6) && frameLogHeader() != frameLogHeader(5) && frameLogHeader() != frameLogHeader(4) && frameLogHeader() != frameLogHeader(3) && frameLogHeader() != frameLogHeader(2) && frameLogHeader() != frameLogHeader(1));
  const std::string v1 = frameLogHeader(1), v2 = frameLogHeader(2), v3 = frameLogHeader(3), v4 = frameLogHeader(4), v5 = frameLogHeader(5), v6 = frameLogHeader(6);
  CHECK(v3 == v2 + ",gpu_frame_span_ns" && frameLogVersionOf(v3) == 3);   // version 3 is version 2 and the GPU span of the frame's list
  CHECK(v4 == v3 + ",gpu_end_from_start_ns" && frameLogVersionOf(v4) == 4);   // version 4 is version 3 and the time from the picture's start to the GPU's end of it
  CHECK(v5 == v4 + ",gpu_post_ns" && frameLogVersionOf(v5) == 5);   // version 5 is version 4 and the GPU time of the post passes
  CHECK(v6 == v5 + ",picture_period_ns" && frameLogVersionOf(v6) == 6);   // version 6 is version 5 and the pacing's picture period (the rate ladder's level)
  CHECK(v1.find("tlas") == std::string::npos && v1.back() == 's' && v2.find(v1) == 0);   // version 2 is version 1 and more columns at the end
  CHECK(v2.substr(v1.size()) == ",gpu_tlas_build_ns,gpu_rt_shadows_ns,gpu_rt_reflections_ns,gpu_anti_aliasing_ns,vram_mib");
  CHECK(frameLogVersionOf(v1) == 1 && frameLogVersionOf(v2) == 2 && frameLogVersionOf("frame,ticks") == 0 && frameLogVersionOf("") == 0);

  std::vector<FrameLogRecord> run = steadyRun(8);
  for (std::size_t k = 0; k < run.size(); ++k) {
    run[k].gpuExtraNs = {k % 2 == 0 ? 90'000 : 0, 400'000, 0, 30'000};
    run[k].vramMiB = 2048 + static_cast<std::uint32_t>(k);
    run[k].gpuFrameSpanNs = 1'500'000 + static_cast<std::int64_t>(k);
    run[k].gpuEndFromStartNs = 9'000'000 + static_cast<std::int64_t>(k);
    run[k].gpuPostNs = k % 2 == 0 ? 2'200'000 + static_cast<std::int64_t>(k) : 0;
    run[k].picturePeriodNs = k < 4 ? 8'333'333 : 16'666'667;
  }
  // The new header round-trips every column.
  const auto parsed2 = parseFrameLog(textOf(run));
  CHECK(parsed2.ok() && parsed2.value.version == 6 && parsed2.value.records.size() == run.size());
  bool same = parsed2.ok();
  for (std::size_t k = 0; same && k < run.size(); ++k)
    same = parsed2.value.records[k].gpuExtraNs == run[k].gpuExtraNs && parsed2.value.records[k].vramMiB == run[k].vramMiB && parsed2.value.records[k].gpuFrameSpanNs == run[k].gpuFrameSpanNs &&
           parsed2.value.records[k].gpuEndFromStartNs == run[k].gpuEndFromStartNs && parsed2.value.records[k].gpuPostNs == run[k].gpuPostNs &&
           parsed2.value.records[k].picturePeriodNs == run[k].picturePeriodNs && formatFrameLogRow(parsed2.value.records[k]) == formatFrameLogRow(run[k]);
  CHECK(same);
  // A version 5 log reads with the picture period 0 and writes back as version 5.
  std::string v5Text = v5 + "\n";
  for (const FrameLogRecord& r : run) v5Text += formatFrameLogRow(r, 5) + "\n";
  const auto parsedV5 = parseFrameLog(v5Text);
  CHECK(parsedV5.ok() && parsedV5.value.version == 5 && parsedV5.value.records.size() == run.size() && parsedV5.value.records[0].picturePeriodNs == 0 && parsedV5.value.records[0].gpuPostNs == run[0].gpuPostNs);
  CHECK(parsedV5.ok() && formatFrameLogRow(parsedV5.value.records[2], 5) == formatFrameLogRow(run[2], 5));
  // A version 4 log reads with the new column 0 and writes back as version 4.
  std::string v4Text = v4 + "\n";
  for (const FrameLogRecord& r : run) v4Text += formatFrameLogRow(r, 4) + "\n";
  const auto parsedV4 = parseFrameLog(v4Text);
  CHECK(parsedV4.ok() && parsedV4.value.version == 4 && parsedV4.value.records.size() == run.size() && parsedV4.value.records[0].gpuPostNs == 0 && parsedV4.value.records[0].gpuEndFromStartNs == run[0].gpuEndFromStartNs);
  // A version 3 log reads with the new column 0 and writes back as version 3.
  std::string v3Text = v3 + "\n";
  for (const FrameLogRecord& r : run) v3Text += formatFrameLogRow(r, 3) + "\n";
  const auto parsedV3 = parseFrameLog(v3Text);
  CHECK(parsedV3.ok() && parsedV3.value.version == 3 && parsedV3.value.records.size() == run.size() && parsedV3.value.records[3].gpuEndFromStartNs == 0 && parsedV3.value.records[3].gpuFrameSpanNs == run[3].gpuFrameSpanNs);
  // A version 2 log reads with the span 0 and writes back as version 2.
  std::string v2Text = v2 + "\n";
  for (const FrameLogRecord& r : run) v2Text += formatFrameLogRow(r, 2) + "\n";
  const auto parsedV2 = parseFrameLog(v2Text);
  CHECK(parsedV2.ok() && parsedV2.value.version == 2 && parsedV2.value.records.size() == run.size() && parsedV2.value.records[3].gpuFrameSpanNs == 0 && parsedV2.value.records[3].vramMiB == run[3].vramMiB);
  // An old log (the old header, the old rows) reads, with the new columns 0, and writes back as the old text.
  std::string oldText = v1 + "\n";
  for (const FrameLogRecord& r : run) oldText += formatFrameLogRow(r, 1) + "\n";
  const auto parsed1 = parseFrameLog(oldText);
  CHECK(parsed1.ok() && parsed1.value.version == 1 && parsed1.value.records.size() == run.size() && !parsed1.value.truncatedTail);
  same = parsed1.ok();
  for (std::size_t k = 0; same && k < run.size(); ++k) {
    const FrameLogRecord& got = parsed1.value.records[k];
    same = got.gpuExtraNs == std::array<std::int64_t, kGpuOnlyPassCount>{} && got.vramMiB == 0 && got.gpuPassNs == run[k].gpuPassNs && got.cpuPassNs == run[k].cpuPassNs && formatFrameLogRow(got, 1) == formatFrameLogRow(run[k], 1);
  }
  CHECK(same);
  CHECK(formatFrameLogRow(run[0], 1).size() < formatFrameLogRow(run[0], 2).size() && formatFrameLogRow(run[0], 2).size() < formatFrameLogRow(run[0], 3).size() && formatFrameLogRow(run[0], 3).size() < formatFrameLogRow(run[0], 4).size() &&
        formatFrameLogRow(run[0], 4).size() < formatFrameLogRow(run[0], 5).size());
  // A row of one version under the other's header is refused with its line; a vram past 32 bits and a negative time are out of range.
  CHECK(!parseFrameLog(v1 + "\n" + formatFrameLogRow(run[0], 2) + "\n" + formatFrameLogRow(run[0], 1) + "\n").ok());
  CHECK(!parseFrameLog(v3 + "\n" + formatFrameLogRow(run[0], 2) + "\n" + formatFrameLogRow(run[0], 3) + "\n").ok());
  CHECK(!parseFrameLog(v4 + "\n" + formatFrameLogRow(run[0], 3) + "\n" + formatFrameLogRow(run[0], 4) + "\n").ok());
  CHECK(!parseFrameLog(v5 + "\n" + formatFrameLogRow(run[0], 4) + "\n" + formatFrameLogRow(run[0], 5) + "\n").ok());
  CHECK(!parseFrameLog(v2 + "\n" + formatFrameLogRow(run[0], 1) + "\n" + formatFrameLogRow(run[0], 2) + "\n").ok());
  FrameLogRecord big = run[0];
  big.vramMiB = 0xFFFFFFFFu;
  CHECK(parseFrameLog(v2 + "\n" + formatFrameLogRow(big, 2) + "\n").ok());
  CHECK(!parseFrameLog(v2 + "\n" + formatFrameLogRow(big, 2) + "0\n" + formatFrameLogRow(run[0], 2) + "\n").ok());   // 2^32 x 10: past 32 bits
  big.gpuExtraNs[1] = std::int64_t{1} << 40;
  CHECK(!parseFrameLog(v2 + "\n" + formatFrameLogRow(big, 2) + "\n" + formatFrameLogRow(run[0], 2) + "\n").ok());
  // The figures: the new passes' GPU means over the frames that timed them, the largest video memory; a log of the old version has none of them.
  const FrameReport report2 = analyzeFrameLog(run, limitsAt240());
  CHECK(figureOf(report2, "gpu_tlas_build_mean_ns") == 90'000 && figureOf(report2, "gpu_rt_shadows_mean_ns") == 400'000 && figureOf(report2, "gpu_anti_aliasing_mean_ns") == 30'000 && figureOf(report2, "vram_max_mib") == 2055);
  CHECK(figureOf(report2, "gpu_frame_span_mean_ns") == 1'500'003 + 0 && figureOf(report2, "gpu_rt_reflections_mean_ns") == -1);   // no frame timed it
  CHECK(figureOf(report2, "gpu_end_from_start_mean_ns") == 9'000'003 + 0 && figureOf(analyzeFrameLog(parsedV3.value.records, limitsAt240()), "gpu_end_from_start_mean_ns") == -1);   // a version 3 log has none
  CHECK(figureOf(report2, "gpu_post_mean_ns") == 2'200'000 + 3 && figureOf(analyzeFrameLog(parsedV4.value.records, limitsAt240()), "gpu_post_mean_ns") == -1);   // the frames that timed it (k = 0, 2, 4, 6); a version 4 log has none
  const FrameReport report1 = analyzeFrameLog(parsed1.value.records, limitsAt240());
  CHECK(figureOf(report1, "gpu_tlas_build_mean_ns") == -1 && figureOf(report1, "vram_max_mib") == -1 && figureOf(report1, "gpu_scene_mean_ns") == 1'200'000);
}

void checkSink() {
  const std::string path = "frame_log_test_output.csv";
  const std::vector<FrameLogRecord> run = steadyRun(8);
  CHECK(writeLog(path, run));
  std::string written;
  {
    std::ifstream file(path, std::ios::binary);
    CHECK(file.is_open());
    written.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }
  std::remove(path.c_str());
  CHECK(written == textOf(run));
  CHECK(!kamata::host::FrameLogSink::open("no_such_directory/x.csv").ok());
  auto closed = kamata::host::FrameLogSink::open(path);
  CHECK(closed.ok() && closed.value->close().ok() && !closed.value->append(run[0]).ok());
  // The rows are on disk before close: a sink that is flushed every kFlushEvery rows leaves a readable file if the run stops (here: read it while it is open).
  auto open = kamata::host::FrameLogSink::open(path);
  CHECK(open.ok());
  for (std::size_t k = 0; open.ok() && k < kamata::host::kFlushEvery; ++k) CHECK(open.value->append(run[k % run.size()]).ok());
  {
    std::ifstream file(path, std::ios::binary);
    std::string midRun((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto parsed = parseFrameLog(midRun);
    CHECK(parsed.ok() && parsed.value.records.size() == kamata::host::kFlushEvery);
  }
  if (open.ok()) CHECK(open.value->close().ok());
  std::remove(path.c_str());
}

void checkGates() {
  const std::vector<FrameLogRecord> steady = steadyRun(1000);
  FrameLimits limits = limitsAt240();
  const FrameReport good = analyzeFrameLog(steady, limits, &steady);
  CHECK(good.passed() && good.skipped() == 0);
  for (const char* name : {"missed_flips", "pacing", "motion", "cpu_budget", "regression"}) CHECK(stateOf(good, name) == GateState::Passed);
  CHECK(figureOf(good, "frames") == 1000 && figureOf(good, "dropped") == 0 && figureOf(good, "missed_flips") == 0 && figureOf(good, "ticks") == 250 && figureOf(good, "ticks_stepped") == 251);   // 250 + the extra tick
  CHECK(figureOf(good, "worst_motion_error_ns") == 20'000 && figureOf(good, "cpu_frame_mean_ns") == 1'000'000 && figureOf(good, "cpu_scene_mean_ns") == 400'000);
  CHECK(figureOf(good, "gpu_scene_mean_ns") == 1'200'000 && figureOf(good, "gpu_compose_mean_ns") == 80'000);
  CHECK(figureOf(good, "gpu_hud_mean_ns") == -1);  // no frame of the made log timed the HUD: no figure

  // The late flip seen two ways is one event: the pacer's drop and the display interval of two periods at the same frame count once; the gate fails on either alone.
  const std::vector<FrameLogRecord> troubled = troubledRun();
  const FrameReport bad = analyzeFrameLog(troubled, limits, &steady);
  CHECK(!bad.passed() && stateOf(bad, "missed_flips") == GateState::Failed && figureOf(bad, "dropped") == 1 && figureOf(bad, "missed_flips") == 1);
  CHECK(stateOf(bad, "motion") == GateState::Passed && stateOf(bad, "cpu_budget") == GateState::Passed);
  std::vector<FrameLogRecord> intervalOnly = steady;
  intervalOnly[500].displayIntervalNs = 2 * kPeriod;  // the display showed it late, the pacer saw nothing
  CHECK(stateOf(analyzeFrameLog(intervalOnly, limits), "missed_flips") == GateState::Failed && figureOf(analyzeFrameLog(intervalOnly, limits), "missed_flips") == 1);
  std::vector<FrameLogRecord> dropOnly = steady;
  dropOnly[500].dropped = 3;
  dropOnly[500].displayIntervalNs = 0;   // the display gave no interval for the picture (or the log has none): the pacer's count stands
  CHECK(stateOf(analyzeFrameLog(dropOnly, limits), "missed_flips") == GateState::Failed && figureOf(analyzeFrameLog(dropOnly, limits), "missed_flips") == 3);
  // Where the display gave its interval it is the arbiter: a drop the pacer counted that the display showed one period after the last is no missed flip.
  std::vector<FrameLogRecord> shownOnTime = steady;
  shownOnTime[500].dropped = 1;
  CHECK(stateOf(analyzeFrameLog(shownOnTime, limits), "missed_flips") == GateState::Passed && figureOf(analyzeFrameLog(shownOnTime, limits), "missed_flips") == 0);
  // The rounding of an interval to a whole number of periods: a period and 0.49 over is one period (no flip missed), 1.51 is two.
  std::vector<FrameLogRecord> edge = steady;
  edge[10].displayIntervalNs = kPeriod + kPeriod * 49 / 100;
  CHECK(figureOf(analyzeFrameLog(edge, limits), "missed_flips") == 0);
  edge[10].displayIntervalNs = kPeriod + kPeriod * 51 / 100;
  CHECK(figureOf(analyzeFrameLog(edge, limits), "missed_flips") == 1);
  // The pacing gate at its limit: 0.4 ms off passes, exactly 0.5 ms passes ("outside +-0.5 ms" fails), 0.6 ms fails.
  std::vector<FrameLogRecord> off = steady;
  for (const auto& [error, expected] : {std::pair<std::int64_t, GateState>{400'000, GateState::Passed}, {500'000, GateState::Passed}, {600'000, GateState::Failed}}) {
    off[10].displayIntervalNs = kPeriod + error;
    CHECK(stateOf(analyzeFrameLog(off, limits), "pacing") == expected);
  }
  // The motion gate: 0.4 ms passes, exactly 0.5 ms fails ("under 0.5 ms"), 0.6 ms fails.
  off = steady;
  for (const auto& [error, expected] : {std::pair<std::int64_t, GateState>{400'000, GateState::Passed}, {500'000, GateState::Failed}, {600'000, GateState::Failed}}) {
    off[20].actualDisplayNs = off[20].predictedDisplayNs + error;
    CHECK(stateOf(analyzeFrameLog(off, limits), "motion") == expected);
  }
  // Where the display gave its interval it counts once: a drop of 1 counted by the pacer and a display interval of two periods at the same picture is one missed flip, not two.
  std::vector<FrameLogRecord> both = steady;
  both[500].dropped = 1;
  both[500].displayIntervalNs = 2 * kPeriod;
  CHECK(figureOf(analyzeFrameLog(both, limits), "missed_flips") == 1);
  // The first picture of a run is no motion sample, whatever its number: a log that starts at frame 1000 excludes its first row.
  std::vector<FrameLogRecord> rebased = steady;
  for (std::size_t k = 0; k < rebased.size(); ++k) rebased[k].frame = 1000 + k;
  rebased[0].actualDisplayNs = rebased[0].predictedDisplayNs + 4'000'000;
  CHECK(stateOf(analyzeFrameLog(rebased, limits), "motion") == GateState::Passed);
  // The first picture of a run is no motion sample (its prediction is made before the window's first flip): 4 ms off at frame 0 passes, the same at frame 1 fails.
  off = steady;
  off[0].actualDisplayNs = off[0].predictedDisplayNs + 4'000'000;
  CHECK(stateOf(analyzeFrameLog(off, limits), "motion") == GateState::Passed);
  off = steady;
  off[1].actualDisplayNs = off[1].predictedDisplayNs + 4'000'000;
  CHECK(stateOf(analyzeFrameLog(off, limits), "motion") == GateState::Failed);
  // The CPU budget: at its limit passes, one nanosecond over fails.
  limits.cpuBudgetNs = 1'000'000;
  CHECK(stateOf(analyzeFrameLog(steady, limits), "cpu_budget") == GateState::Passed);
  limits.cpuBudgetNs = 999'999;
  CHECK(stateOf(analyzeFrameLog(steady, limits), "cpu_budget") == GateState::Failed);
  limits = limitsAt240();
  // The regression gate: 9 % and exactly 10 % pass, 11 % fails, in the frame and in a pass; a zero baseline fails on growth and passes on none.
  const auto grown = [&](int percent, bool inPass) {
    std::vector<FrameLogRecord> run = steady;
    for (FrameLogRecord& r : run) (inPass ? r.cpuPassNs[1] : r.cpuFrameNs) = (inPass ? 200'000 : 1'000'000) * (100 + percent) / 100;
    return stateOf(analyzeFrameLog(run, limits, &steady), "regression");
  };
  CHECK(grown(9, false) == GateState::Passed && grown(10, false) == GateState::Passed && grown(11, false) == GateState::Failed);
  CHECK(grown(9, true) == GateState::Passed && grown(10, true) == GateState::Passed && grown(11, true) == GateState::Failed);
  std::vector<FrameLogRecord> zero = steady;
  for (FrameLogRecord& r : zero) r.cpuPassNs[3] = 0;
  CHECK(stateOf(analyzeFrameLog(zero, limits, &zero), "regression") == GateState::Passed);
  CHECK(stateOf(analyzeFrameLog(steady, limits, &zero), "regression") == GateState::Failed);
  CHECK(stateOf(analyzeFrameLog(troubled, limits), "regression") == GateState::Skipped);
  // The anti_aliasing GPU column (K9) is gated like the others when both logs have it: 10 % passes, 11 % fails; a baseline or a run without it is not a regression.
  {
    const std::size_t aa = static_cast<std::size_t>(GpuOnlyPass::AntiAliasing);
    std::vector<FrameLogRecord> base = steady;
    for (FrameLogRecord& r : base) r.gpuExtraNs[aa] = 1'000'000;
    const auto grownAa = [&](int percent) {
      std::vector<FrameLogRecord> run = base;
      for (FrameLogRecord& r : run) r.gpuExtraNs[aa] = 1'000'000 * (100 + percent) / 100;
      return stateOf(analyzeFrameLog(run, limits, &base), "regression");
    };
    CHECK(grownAa(10) == GateState::Passed && grownAa(11) == GateState::Failed);
    CHECK(stateOf(analyzeFrameLog(base, limits, &steady), "regression") == GateState::Passed);   // the baseline has no column
    CHECK(stateOf(analyzeFrameLog(steady, limits, &base), "regression") == GateState::Passed);   // the run has none
  }

  // What the log lacks is said, never passed: no period skips the pacing gate (and a drop still fails the flips), no actual time skips the motion gate, an empty log
  // skips everything (and the tool refuses to call that a pass).
  FrameLimits noPeriod;
  CHECK(stateOf(analyzeFrameLog(steady, noPeriod), "pacing") == GateState::Skipped && stateOf(analyzeFrameLog(steady, noPeriod), "missed_flips") == GateState::Skipped);
  CHECK(stateOf(analyzeFrameLog(troubled, noPeriod), "missed_flips") == GateState::Failed);
  std::vector<FrameLogRecord> unmeasured = steady;
  for (FrameLogRecord& r : unmeasured) r.actualDisplayNs = 0;
  CHECK(stateOf(analyzeFrameLog(unmeasured, limits), "motion") == GateState::Skipped);
  const FrameReport empty = analyzeFrameLog({}, limits);
  CHECK(empty.figures.empty() && empty.passed() && empty.skipped() == 5);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 3 && std::strcmp(argv[1], "--emit") == 0) {
    const std::string dir = argv[2];
    const std::string text = textOf(steadyRun(1000));
    std::ofstream cut(dir + "/cut.csv", std::ios::binary);
    cut << text.substr(0, text.size() - 20);
    std::ofstream none(dir + "/none.csv", std::ios::binary);
    none << frameLogHeader() << "\n";
    std::ofstream old(dir + "/steady_v1.csv", std::ios::binary);   // the same run as an older Kamata wrote it (version 1's header and columns)
    old << frameLogHeader(1) << "\n";
    for (const FrameLogRecord& r : steadyRun(1000)) old << formatFrameLogRow(r, 1) << "\n";
    if (!writeLog(dir + "/steady.csv", steadyRun(1000)) || !writeLog(dir + "/troubled.csv", troubledRun()) || !cut || !none || !old) {
      std::fprintf(stderr, "cannot write the logs to %s\n", dir.c_str());
      return 2;
    }
    return 0;
  }
  checkText();
  checkVersions();
  checkSink();
  checkGates();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("frame_log_unit: ok\n");
  return 0;
}

#include "render/present/plan/frame_log.h"

#include "render/pass_names.h"

#include <charconv>
#include <cstddef>
#include <utility>

namespace kamata::render {

namespace {

constexpr const char* kPassNames[kLoggedPassCount] = {kScenePassName, kResolvePassName, kHudPassName, kComposePassName};
constexpr const char* kGpuOnlyNames[kGpuOnlyPassCount] = {kTlasBuildPassName, kRtShadowsPassName, kRtReflectionsPassName, kAntiAliasingPassName};

// The columns, in order: where each comes from in a record and how it is bounded. One table drives the header, the row and the reading.
enum class Kind : std::uint8_t { Count, Timestamp, Duration };
struct Column {
  const char* name;
  Kind kind;
};
constexpr Column kFixedColumns[] = {{"frame", Kind::Count},        {"ticks", Kind::Count},           {"predicted_display_ns", Kind::Timestamp},
                                    {"actual_display_ns", Kind::Timestamp}, {"display_interval_ns", Kind::Duration}, {"dropped", Kind::Count},
                                    {"ticks_stepped", Kind::Count}, {"pacing_event", Kind::Count}, {"cpu_frame_ns", Kind::Duration}};
constexpr std::size_t kFixedCount = sizeof kFixedColumns / sizeof kFixedColumns[0];
constexpr std::size_t kColumnsV1 = kFixedCount + 2 * kLoggedPassCount;  // then the CPU time of each pass, then its GPU time
constexpr std::size_t kVramColumn = kColumnsV1 + kGpuOnlyPassCount;      // version 2 adds the GPU time of each GPU-only pass, then the video memory
constexpr std::size_t kSpanColumn = kVramColumn + 1;                      // version 3 adds the GPU span of the frame's list
constexpr std::size_t kEndColumn = kSpanColumn + 1;                       // version 4 adds the time from the picture's start to the GPU's end of it
constexpr std::size_t kPostColumn = kEndColumn + 1;                       // version 5 adds the GPU time of the post passes
constexpr std::size_t kPeriodColumn = kPostColumn + 1;                    // version 6 adds the pacing's picture period
constexpr std::size_t kColumnCount = kPeriodColumn + 1;                   // the most any version has

std::size_t columnsOf(unsigned version) {
  return version >= 6 ? kColumnCount : version >= 5 ? kPostColumn + 1 : version >= 4 ? kEndColumn + 1 : version >= 3 ? kSpanColumn + 1 : version >= 2 ? kVramColumn + 1 : kColumnsV1;
}

// The text of column `index` (a pass column is named from the pass).
std::string columnName(std::size_t index) {
  if (index < kFixedCount) return kFixedColumns[index].name;
  if (index == kVramColumn) return "vram_mib";
  if (index == kSpanColumn) return "gpu_frame_span_ns";
  if (index == kEndColumn) return "gpu_end_from_start_ns";
  if (index == kPostColumn) return std::string("gpu_") + kPostPassName + "_ns";
  if (index == kPeriodColumn) return "picture_period_ns";
  if (index >= kColumnsV1) return std::string("gpu_") + kGpuOnlyNames[index - kColumnsV1] + "_ns";
  const std::size_t pass = index - kFixedCount;
  return pass < kLoggedPassCount ? std::string("cpu_") + kPassNames[pass] + "_ns" : std::string("gpu_") + kPassNames[pass - kLoggedPassCount] + "_ns";
}
Kind columnKind(std::size_t index) {
  if (index == kVramColumn) return Kind::Count;
  return index < kFixedCount ? kFixedColumns[index].kind : Kind::Duration;
}

// Splits a line at its commas; false when it does not have exactly `want` columns.
bool splitColumns(std::string_view line, std::size_t want, std::array<std::string_view, kColumnCount>& columns) {
  std::size_t count = 0;
  while (true) {
    const std::size_t comma = line.find(',');
    if (count == kColumnCount) return false;
    columns[count++] = line.substr(0, comma);
    if (comma == std::string_view::npos) break;
    line.remove_prefix(comma + 1);
  }
  return count == want;
}

// A whole non-negative decimal number (no sign, no space, no overflow).
template <class Integer>
bool parseInteger(std::string_view text, Integer& value) {
  if (text.empty() || text.front() < '0' || text.front() > '9') return false;
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, value);
  return result.ec == std::errc() && result.ptr == end;
}

// One row from its first `columnCount` columns (the rest, which an older version lacks, stay 0); the empty string when it is good, else what is wrong with it (the column's name).
std::string readRow(const std::array<std::string_view, kColumnCount>& c, std::size_t columnCount, FrameLogRecord& r) {
  std::array<std::int64_t, kColumnCount> numbers{};
  for (std::size_t i = 0; i < columnCount; ++i) {
    std::int64_t value = 0;
    std::uint64_t wide = 0;
    const bool ok = columnKind(i) == Kind::Count ? parseInteger(c[i], wide) : parseInteger(c[i], value);
    if (!ok) return "column " + columnName(i) + " is not a whole number";
    if (columnKind(i) == Kind::Timestamp && value >= kLargestTimestampNs) return "column " + columnName(i) + " is out of range";
    if (columnKind(i) == Kind::Duration && value >= kLargestDurationNs) return "column " + columnName(i) + " is out of range";
    if (columnKind(i) == Kind::Count && ((i >= 5 && i <= 7) || i == kVramColumn) && wide > 0xFFFFFFFFu) return "column " + columnName(i) + " is out of range";
    numbers[i] = columnKind(i) == Kind::Count ? static_cast<std::int64_t>(wide) : value;
  }
  r.frame = static_cast<std::uint64_t>(numbers[0]);
  r.ticks = static_cast<std::uint64_t>(numbers[1]);
  r.predictedDisplayNs = numbers[2];
  r.actualDisplayNs = numbers[3];
  r.displayIntervalNs = numbers[4];
  r.dropped = static_cast<std::uint32_t>(numbers[5]);
  r.ticksStepped = static_cast<std::uint32_t>(numbers[6]);
  r.pacingEvent = static_cast<std::uint32_t>(numbers[7]);
  r.cpuFrameNs = numbers[8];
  for (std::size_t p = 0; p < kLoggedPassCount; ++p) {
    r.cpuPassNs[p] = numbers[kFixedCount + p];
    r.gpuPassNs[p] = numbers[kFixedCount + kLoggedPassCount + p];
  }
  for (std::size_t p = 0; p < kGpuOnlyPassCount; ++p) r.gpuExtraNs[p] = numbers[kColumnsV1 + p];
  r.vramMiB = static_cast<std::uint32_t>(numbers[kVramColumn]);
  r.gpuFrameSpanNs = numbers[kSpanColumn];
  r.gpuEndFromStartNs = numbers[kEndColumn];
  r.gpuPostNs = numbers[kPostColumn];
  r.picturePeriodNs = numbers[kPeriodColumn];
  return {};
}

}  // namespace

const char* loggedPassName(LoggedPass pass) { return static_cast<std::size_t>(pass) < kLoggedPassCount ? kPassNames[static_cast<std::size_t>(pass)] : "?"; }

const char* gpuOnlyPassName(GpuOnlyPass pass) { return static_cast<std::size_t>(pass) < kGpuOnlyPassCount ? kGpuOnlyNames[static_cast<std::size_t>(pass)] : "?"; }

std::string frameLogHeader(unsigned version) {
  std::string header;
  for (std::size_t i = 0; i < columnsOf(version); ++i) header += (i == 0 ? "" : ",") + columnName(i);
  return header;
}

unsigned frameLogVersionOf(std::string_view header) {
  if (header == frameLogHeader(6)) return 6;
  if (header == frameLogHeader(5)) return 5;
  if (header == frameLogHeader(4)) return 4;
  if (header == frameLogHeader(3)) return 3;
  if (header == frameLogHeader(2)) return 2;
  return header == frameLogHeader(1) ? 1 : 0;
}

std::string formatFrameLogRow(const FrameLogRecord& r, unsigned version) {
  std::string row;
  row.reserve(260);
  const auto add = [&row](const std::string& number) {
    if (!row.empty()) row += ',';
    row += number;
  };
  add(std::to_string(r.frame));
  add(std::to_string(r.ticks));
  add(std::to_string(r.predictedDisplayNs));
  add(std::to_string(r.actualDisplayNs));
  add(std::to_string(r.displayIntervalNs));
  add(std::to_string(r.dropped));
  add(std::to_string(r.ticksStepped));
  add(std::to_string(r.pacingEvent));
  add(std::to_string(r.cpuFrameNs));
  for (const std::int64_t ns : r.cpuPassNs) add(std::to_string(ns));
  for (const std::int64_t ns : r.gpuPassNs) add(std::to_string(ns));
  if (version >= 2) {
    for (const std::int64_t ns : r.gpuExtraNs) add(std::to_string(ns));
    add(std::to_string(r.vramMiB));
  }
  if (version >= 3) add(std::to_string(r.gpuFrameSpanNs));
  if (version >= 4) add(std::to_string(r.gpuEndFromStartNs));
  if (version >= 5) add(std::to_string(r.gpuPostNs));
  if (version >= 6) add(std::to_string(r.picturePeriodNs));
  return row;
}

core::Outcome<ParsedFrameLog> parseFrameLog(std::string_view text) {
  using Result = core::Outcome<ParsedFrameLog>;
  ParsedFrameLog parsed;
  if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  std::size_t lineNumber = 0;
  bool sawHeader = false;
  while (!text.empty()) {
    const std::size_t newline = text.find('\n');
    const bool unfinished = newline == std::string_view::npos;
    std::string_view line = text.substr(0, newline);
    text.remove_prefix(unfinished ? text.size() : newline + 1);
    ++lineNumber;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    const std::string where = "line " + std::to_string(lineNumber) + ": ";
    if (!sawHeader) {
      parsed.version = frameLogVersionOf(line);
      if (parsed.version == 0) return Result::failure(where + "not the frame log's header");
      sawHeader = true;
      continue;
    }
    const std::size_t want = columnsOf(parsed.version);
    std::array<std::string_view, kColumnCount> columns;
    FrameLogRecord record;
    std::string problem = splitColumns(line, want, columns) ? readRow(columns, want, record) : std::string("not a row of " + std::to_string(want) + " columns");
    if (!problem.empty()) {
      if (unfinished) {
        parsed.truncatedTail = true;  // the run stopped while this line was being written
        break;
      }
      return Result::failure(where + problem);
    }
    if (parsed.records.size() == kMostFrames) return Result::failure(where + "more than " + std::to_string(kMostFrames) + " frames");
    parsed.records.push_back(record);
  }
  if (!sawHeader) return Result::failure("the frame log is empty (no header)");
  return Result::success(std::move(parsed));
}

}  // namespace kamata::render

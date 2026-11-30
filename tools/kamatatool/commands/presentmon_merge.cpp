#include "commands/presentmon_merge.h"

#include <charconv>
#include <cstddef>
#include <set>
#include <vector>

namespace kamata::tool {

using render::kLargestTimestampNs;

namespace {

// One CSV line into its fields (RFC 4180: a field in double quotes may hold commas and a doubled quote).
bool splitLine(std::string_view line, std::vector<std::string>& fields) {
  fields.clear();
  std::string field;
  bool quoted = false, wasQuoted = false;
  for (std::size_t i = 0; i < line.size(); ++i) {
    const char c = line[i];
    if (quoted) {
      if (c == '"') {
        if (i + 1 < line.size() && line[i + 1] == '"') {
          field.push_back('"');
          ++i;
        } else {
          quoted = false;
        }
      } else {
        field.push_back(c);
      }
    } else if (c == '"' && field.empty() && !wasQuoted) {
      quoted = true;
      wasQuoted = true;
    } else if (c == ',') {
      fields.push_back(field);
      field.clear();
      wasQuoted = false;
    } else {
      field.push_back(c);
    }
  }
  if (quoted) return false;   // a quote that never closes
  fields.push_back(field);
  return true;
}

std::string_view trimEnd(std::string_view text) {
  while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.remove_suffix(1);
  return text;
}

bool parseInteger(std::string_view text, std::int64_t& value) {
  const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
  return !text.empty() && result.ec == std::errc() && result.ptr == text.data() + text.size();
}

enum class Time { Value, NotAvailable, Bad };

// Milliseconds as PresentMon writes them ("4.1667", at most about 60,000) to whole nanoseconds, rounded half up, with integer arithmetic only; "NA" is a time the capture does not have.
Time parseMilliseconds(std::string_view text, std::int64_t& ns) {
  if (text == "NA") return Time::NotAvailable;
  const std::size_t dot = text.find('.');
  std::int64_t whole = 0;
  if (!parseInteger(text.substr(0, dot), whole) || whole < 0 || whole > 60000) return Time::Bad;
  std::int64_t fractionNs = 0;   // the fraction in nanoseconds: its first six digits, the seventh rounds
  if (dot != std::string_view::npos) {
    const std::string_view digits = text.substr(dot + 1);
    if (digits.empty()) return Time::Bad;
    std::int64_t scale = 100'000;
    for (std::size_t i = 0; i < digits.size(); ++i) {
      if (digits[i] < '0' || digits[i] > '9') return Time::Bad;
      const std::int64_t digit = digits[i] - '0';
      if (i < 6) {
        fractionNs += digit * scale;
        scale /= 10;
      } else if (i == 6) {
        if (digit >= 5) ++fractionNs;
      }
    }
  }
  ns = whole * 1'000'000 + fractionNs;
  return Time::Value;
}

// The counter's ticks as nanoseconds without overflowing: whole seconds, then the remainder.
std::int64_t ticksToNanoseconds(std::int64_t ticks, std::int64_t hz) { return (ticks / hz) * 1'000'000'000 + (ticks % hz) * 1'000'000'000 / hz; }

}  // namespace

core::Outcome<std::vector<PresentRow>> parsePresentMon(std::string_view text, std::int64_t qpcHz, const PresentFilter& filter) {
  using Result = core::Outcome<std::vector<PresentRow>>;
  if (qpcHz <= 0 || qpcHz > 1'000'000'000) return Result::failure("the counter's frequency is not between 1 and 1,000,000,000");
  if (text.size() >= 3 && text.substr(0, 3) == "\xEF\xBB\xBF") text.remove_prefix(3);
  std::size_t at = 0;
  const auto nextLine = [&](std::string_view& line) {
    if (at >= text.size()) return false;
    const std::size_t end = text.find('\n', at);
    line = trimEnd(text.substr(at, end == std::string_view::npos ? std::string_view::npos : end - at));
    at = end == std::string_view::npos ? text.size() : end + 1;
    return true;
  };
  std::string_view line;
  if (!nextLine(line)) return Result::failure("the capture is empty");
  std::vector<std::string> header;
  if (!splitLine(line, header)) return Result::failure("the header has a quote that does not close");
  const auto column = [&](std::string_view name) {
    for (std::size_t i = 0; i < header.size(); ++i)
      if (header[i] == name) return static_cast<int>(i);
    return -1;
  };
  const char* const names[] = {"Application", "Dropped", "msBetweenDisplayChange", "msUntilDisplayed", "QPCTime"};
  int found[5];
  for (std::size_t i = 0; i < 5; ++i) {
    found[i] = column(names[i]);
    if (found[i] < 0) return Result::failure(std::string("the capture has no column ") + names[i] + ": capture with PresentMon's --v1_metrics --qpc_time");
  }
  const std::size_t appColumn = static_cast<std::size_t>(found[0]), droppedColumn = static_cast<std::size_t>(found[1]), betweenColumn = static_cast<std::size_t>(found[2]),
                    untilColumn = static_cast<std::size_t>(found[3]), qpcColumn = static_cast<std::size_t>(found[4]);
  const int processColumn = column("ProcessID"), chainColumn = column("SwapChainAddress");   // optional: present in the 1.x output
  if (filter.processId != 0 && processColumn < 0) return Result::failure("the capture has no column ProcessID to filter by");

  std::vector<PresentRow> rows;
  std::set<std::string> chains;
  std::vector<std::string> fields;
  std::size_t lineNumber = 1;
  while (nextLine(line)) {
    ++lineNumber;
    if (line.empty()) continue;
    if (!splitLine(line, fields) || fields.size() != header.size()) {
      return Result::failure("line " + std::to_string(lineNumber) + ": " + (fields.size() != header.size() ? std::to_string(fields.size()) + " fields, the header has " + std::to_string(header.size()) : "a quote that does not close"));
    }
    if (!filter.application.empty() && fields[appColumn] != filter.application) continue;
    if (filter.processId != 0) {
      std::int64_t pid = 0;
      if (!parseInteger(fields[static_cast<std::size_t>(processColumn)], pid)) return Result::failure("line " + std::to_string(lineNumber) + ": ProcessID is not a whole number");
      if (pid != filter.processId) continue;
    }
    if (chainColumn >= 0) chains.insert(fields[static_cast<std::size_t>(chainColumn)]);
    PresentRow row;
    std::int64_t dropped = 0, qpc = 0;
    if (!parseInteger(fields[droppedColumn], dropped) || !parseInteger(fields[qpcColumn], qpc) || qpc < 0) {
      return Result::failure("line " + std::to_string(lineNumber) + ": Dropped or QPCTime is not a whole number");
    }
    if (qpc / qpcHz >= kLargestTimestampNs / 1'000'000'000) return Result::failure("line " + std::to_string(lineNumber) + ": QPCTime is beyond what a frame log holds: check --qpc-hz");
    row.startNs = ticksToNanoseconds(qpc, qpcHz);
    if (row.startNs >= kLargestTimestampNs) return Result::failure("line " + std::to_string(lineNumber) + ": QPCTime is beyond what a frame log holds: check --qpc-hz");
    std::int64_t until = 0, between = 0;
    const Time untilState = parseMilliseconds(fields[untilColumn], until), betweenState = parseMilliseconds(fields[betweenColumn], between);
    if (untilState == Time::Bad || betweenState == Time::Bad) return Result::failure("line " + std::to_string(lineNumber) + ": msUntilDisplayed or msBetweenDisplayChange is not a time in milliseconds or NA");
    // Shown, with a time to the display. The first frame the display shows has no interval ("NA"): it is shown, with an interval of 0.
    row.displayed = dropped == 0 && untilState == Time::Value;
    if (row.displayed) {
      row.untilDisplayedNs = until;
      row.betweenDisplayNs = betweenState == Time::Value ? between : 0;
    }
    rows.push_back(row);
  }
  if (chains.size() > 1) {
    std::string list;
    for (const std::string& chain : chains) list += (list.empty() ? "" : ", ") + chain;
    return Result::failure("the capture holds " + std::to_string(chains.size()) + " swap chains of the program (" + list + "): a frame log is one swap chain's; capture the program alone or filter by process");
  }
  return Result::success(std::move(rows));
}

core::Outcome<MergeReport> mergePresents(std::vector<render::FrameLogRecord>& log, const std::vector<PresentRow>& presents) {
  using Result = core::Outcome<MergeReport>;
  // The capture ends with the program, so its last present or two may be missing (observed: 1,799 presents for 1,800 rows in the first real capture, the extra row being the last
  // frame): those rows keep no display time. More missing than that, or a capture that began after the program, is another run.
  if (presents.size() + kLargestMissingTail < log.size()) {
    return Result::failure("the capture has " + std::to_string(presents.size()) + " presents and the frame log " + std::to_string(log.size()) +
                           " rows: they are not of the same run (start the capture before the program)");
  }
  // The log's first rows were predicted on the same clock the capture's calls are on: a first present far from its prediction means the two are not of one run, or not one swap chain.
  for (std::size_t i = 0; i < log.size() && i < presents.size() && i < kCheckedPairs; ++i) {
    if (log[i].predictedDisplayNs == 0) continue;
    const std::int64_t offset = presents[i].startNs - log[i].predictedDisplayNs;
    if ((offset < 0 ? -offset : offset) > kLargestPairOffsetNs) {
      return Result::failure("present " + std::to_string(i) + " is " + std::to_string(offset / 1'000'000) + " ms from the log's prediction for frame " + std::to_string(log[i].frame) +
                             ": the capture and the log are not of the same run (or the counter's frequency is wrong: --qpc-hz)");
    }
  }
  MergeReport report;
  for (std::size_t i = 0; i < log.size(); ++i) {
    if (i >= presents.size()) {
      ++report.missingTail;
      continue;
    }
    const PresentRow& present = presents[i];
    if (present.displayed) {
      log[i].actualDisplayNs = present.startNs + present.untilDisplayedNs;
      log[i].displayIntervalNs = present.betweenDisplayNs;
    } else {
      ++log[i].dropped;   // the pacer's drops and the display's both count as pictures that were lost (the missed-flips gate adds them)
      ++report.notDisplayed;
    }
    ++report.matched;
  }
  report.surplusPresents = presents.size() > log.size() ? presents.size() - log.size() : 0;
  return Result::success(report);
}

}  // namespace kamata::tool

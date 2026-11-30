#include "commands/perf_command.h"

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "command.h"
#include "expectations.h"
#include "file_io.h"
#include "render/present/plan/frame_gates.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage =
    "usage: kamatatool perf <frame-log.csv> [--period-ns N] [--baseline <frame-log.csv>] [--interval-tolerance-ns N] [--motion-error-ns N] [--cpu-budget-ns N] "
    "[--regression-percent N] [--strict] [--expect key=value]...";

struct PerfOptions {
  std::string log;
  std::string baseline;
  render::FrameLimits limits;
  bool strict = false;  // a gate that could not be read fails the run
  Expectations expectations;
};

// A whole non-negative number that fits what the options mean (a time under a second's worth of 2^36 ns, a percentage up to 1000).
bool parseNumber(std::string_view text, std::int64_t largest, std::int64_t& value) {
  std::int64_t parsed = 0;
  const char* end = text.data() + text.size();
  const auto result = std::from_chars(text.data(), end, parsed);
  if (text.empty() || result.ec != std::errc() || result.ptr != end || parsed < 0 || parsed > largest) return false;
  value = parsed;
  return true;
}

bool parseOptions(std::span<const std::string_view> args, PerfOptions& options) {
  struct Number {
    std::int64_t* value;
    std::int64_t largest;
  };
  const std::map<std::string_view, Number> numbers = {{"--period-ns", {&options.limits.refreshPeriodNs, render::kLargestDurationNs}},
                                                      {"--interval-tolerance-ns", {&options.limits.intervalToleranceNs, render::kLargestDurationNs}},
                                                      {"--motion-error-ns", {&options.limits.motionErrorNs, render::kLargestDurationNs}},
                                                      {"--cpu-budget-ns", {&options.limits.cpuBudgetNs, render::kLargestDurationNs}},
                                                      {"--regression-percent", {&options.limits.regressionPercent, 1000}}};
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto number = numbers.find(args[i]);
    if (number != numbers.end() && i + 1 < args.size()) {
      if (!parseNumber(args[++i], number->second.largest, *number->second.value)) {
        std::fprintf(stderr, "kamatatool: %s wants a whole number up to %lld, got '%s'\n", std::string(args[i - 1]).c_str(), static_cast<long long>(number->second.largest),
                     std::string(args[i]).c_str());
        return false;
      }
    } else if (args[i] == "--baseline" && i + 1 < args.size()) {
      options.baseline = std::string(args[++i]);
    } else if (args[i] == "--strict") {
      options.strict = true;
    } else if (args[i] == "--expect" && i + 1 < args.size()) {
      if (!options.expectations.add(args[++i])) return false;
    } else if (!args[i].empty() && args[i][0] != '-' && options.log.empty()) {
      options.log = std::string(args[i]);
    } else {
      std::fprintf(stderr, "kamatatool: perf: unknown or incomplete argument '%s'\n%s\n", std::string(args[i]).c_str(), kUsage);
      return false;
    }
  }
  if (options.log.empty()) {
    std::fprintf(stderr, "%s\n", kUsage);
    return false;
  }
  return true;
}

core::Outcome<render::ParsedFrameLog> readLog(const std::string& path) {
  using Result = core::Outcome<render::ParsedFrameLog>;
  const auto file = readFile(path);
  if (!file.ok()) return Result::failure(file.error);
  auto parsed = render::parseFrameLog(std::string_view(reinterpret_cast<const char*>(file.value.data()), file.value.size()));
  if (!parsed.ok()) return Result::failure(path + ": " + parsed.error);
  if (parsed.value.truncatedTail) std::printf("note: %s ends in an unfinished row (the run stopped while it was written): the row is left out\n", path.c_str());
  return parsed;
}

const char* stateName(render::GateState state) {
  switch (state) {
    case render::GateState::Passed: return "PASS";
    case render::GateState::Failed: return "FAIL";
    case render::GateState::Skipped: return "skipped";
  }
  return "?";
}

}  // namespace

int runPerf(std::span<const std::string_view> args) {
  PerfOptions options;
  if (!parseOptions(args, options)) return kExitError;
  const auto log = readLog(options.log);
  if (!log.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", log.error.c_str());
    return kExitError;
  }
  std::vector<render::FrameLogRecord> baselineRecords;
  if (!options.baseline.empty()) {
    auto baseline = readLog(options.baseline);
    if (!baseline.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", baseline.error.c_str());
      return kExitError;
    }
    baselineRecords = std::move(baseline.value.records);
  }

  const render::FrameReport report = render::analyzeFrameLog(log.value.records, options.limits, options.baseline.empty() ? nullptr : &baselineRecords);
  for (const render::Figure& figure : report.figures) std::printf("%-26s %lld\n", figure.name.c_str(), static_cast<long long>(figure.value));
  for (const render::GateResult& gate : report.gates) std::printf("%-8s %-14s %s\n", stateName(gate.state), gate.name.c_str(), gate.detail.c_str());
  // A log with no frames proves nothing: it is not a pass. Under --strict neither is a gate that could not be read.
  const bool empty = log.value.records.empty();
  if (empty) std::printf("the log has no frames: nothing was measured\n");
  const bool failed = !report.passed() || empty || (options.strict && report.skipped() > 0);
  return options.expectations.check(
      [&](const std::string& key) {
        for (const render::Figure& figure : report.figures)
          if (figure.name == key) return std::to_string(figure.value);
        return std::string();
      },
      failed ? kExitDiffers : kExitOk);
}

}  // namespace kamata::tool

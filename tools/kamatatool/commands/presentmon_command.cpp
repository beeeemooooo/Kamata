#include "commands/presentmon_command.h"

#include <charconv>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "command.h"
#include "file_io.h"
#include "render/present/plan/frame_log.h"
#include "commands/presentmon_merge.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool presentmon-merge <frame-log.csv> <presentmon.csv> --out <merged.csv> [--application kamata.exe] [--process-id N] [--qpc-hz N]";

struct Options {
  std::string log, capture, out, application = "kamata.exe";
  std::int64_t processId = 0;
  std::int64_t qpcHz = 10'000'000;
};

bool parseOptions(std::span<const std::string_view> args, Options& options) {
  std::vector<std::string> positional;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const bool hasValue = i + 1 < args.size();
    if (args[i] == "--out" && hasValue) {
      options.out = std::string(args[++i]);
    } else if (args[i] == "--application" && hasValue) {
      options.application = std::string(args[++i]);
    } else if (args[i] == "--process-id" && hasValue) {
      const std::string_view value = args[++i];
      const auto result = std::from_chars(value.data(), value.data() + value.size(), options.processId);
      if (result.ec != std::errc() || result.ptr != value.data() + value.size() || options.processId <= 0) {
        std::fprintf(stderr, "kamatatool: --process-id wants a positive whole number, got '%s'\n", std::string(value).c_str());
        return false;
      }
    } else if (args[i] == "--qpc-hz" && hasValue) {
      const std::string_view value = args[++i];
      const auto result = std::from_chars(value.data(), value.data() + value.size(), options.qpcHz);
      if (result.ec != std::errc() || result.ptr != value.data() + value.size() || options.qpcHz <= 0) {
        std::fprintf(stderr, "kamatatool: --qpc-hz wants a positive whole number, got '%s'\n", std::string(value).c_str());
        return false;
      }
    } else if (!args[i].empty() && args[i][0] != '-') {
      positional.emplace_back(args[i]);
    } else {
      std::fprintf(stderr, "kamatatool: presentmon-merge: unknown or incomplete argument '%s'\n%s\n", std::string(args[i]).c_str(), kUsage);
      return false;
    }
  }
  if (positional.size() != 2 || options.out.empty()) {
    std::fprintf(stderr, "%s\n", kUsage);
    return false;
  }
  options.log = positional[0];
  options.capture = positional[1];
  if (options.out == options.log || options.out == options.capture) {
    std::fprintf(stderr, "kamatatool: presentmon-merge: --out must be another file than the inputs\n");
    return false;
  }
  return true;
}

std::string_view textOf(const std::vector<std::uint8_t>& bytes) { return std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()); }

}  // namespace

int runPresentMonMerge(std::span<const std::string_view> args) {
  Options options;
  if (!parseOptions(args, options)) return kExitError;
  const auto logFile = readFile(options.log);
  const auto captureFile = readFile(options.capture);
  if (!logFile.ok() || !captureFile.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", (!logFile.ok() ? logFile.error : captureFile.error).c_str());
    return kExitError;
  }
  auto log = render::parseFrameLog(textOf(logFile.value));
  if (!log.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", options.log.c_str(), log.error.c_str());
    return kExitError;
  }
  const auto presents = parsePresentMon(textOf(captureFile.value), options.qpcHz, {options.application, options.processId});
  if (!presents.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", options.capture.c_str(), presents.error.c_str());
    return kExitError;
  }
  const auto merged = mergePresents(log.value.records, presents.value);
  if (!merged.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", merged.error.c_str());
    return kExitError;
  }
  std::string text = render::frameLogHeader(log.value.version) + "\n";   // the merged log keeps the version of the log it came from
  for (const render::FrameLogRecord& record : log.value.records) text += render::formatFrameLogRow(record, log.value.version) + "\n";
  const auto written = writeFile(options.out, std::vector<std::uint8_t>(text.begin(), text.end()));
  if (!written.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", written.error.c_str());
    return kExitError;
  }
  std::printf("%zu frames merged with %zu presents of %s (%zu not shown by the display, %zu presents after the log's end, %zu rows at its end with no present); wrote %s\n", merged.value.matched, presents.value.size(), options.application.c_str(),
              merged.value.notDisplayed, merged.value.surplusPresents, merged.value.missingTail, options.out.c_str());
  return kExitOk;
}

}  // namespace kamata::tool

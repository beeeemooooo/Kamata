#include "commands/sound_compare_command.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "command.h"
#include "commands/audio_compare.h"
#include "file_io.h"
#include "parse_number.h"
#include "wav_file.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage =
    "usage: kamatatool sound-compare <kamata.wav> <oracle.wav> (--ticks-tsv <ticks.tsv> | --oracle-ticks N) [--offset-ticks N] [--window-ticks N] [--windows A-B]\n"
    "  --offset-ticks N: the row of the oracle's tick table (from 1) that is Kamata's tick 0 (default 2512, r4's: docs/behaviour/audio-compare.md 2.1)\n"
    "  --ticks-tsv F: the oracle's tick table (its third column is the count of field starts); --oracle-ticks N: no table, N equal ticks\n"
    "  --windows A-B: only these windows (0-based, inclusive); exit 0 the bar holds, 1 it does not, 2 usage or file error\n";

struct Options {
  std::string kamataPath, oraclePath, tsvPath;
  std::size_t oracleTicks = 0;
  std::size_t offsetRow = kR4OffsetRow;
  CompareSettings settings;
};

bool parseOptions(std::span<const std::string_view> args, Options& o) {
  std::vector<std::string_view> positional;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    const bool hasValue = i + 1 < args.size();
    if (arg == "--ticks-tsv" && hasValue) {
      o.tsvPath = std::string(args[++i]);
    } else if (arg == "--oracle-ticks" && hasValue) {
      if (!parseWholeNumber(args[++i], o.oracleTicks)) return false;
    } else if (arg == "--offset-ticks" && hasValue) {
      if (!parseWholeNumber(args[++i], o.offsetRow)) return false;
    } else if (arg == "--window-ticks" && hasValue) {
      if (!parseWholeNumber(args[++i], o.settings.windowTicks) || o.settings.windowTicks == 0) return false;
    } else if (arg == "--windows" && hasValue) {
      const std::string_view range = args[++i];
      const std::size_t dash = range.find('-');
      if (dash == std::string_view::npos || !parseWholeNumber(range.substr(0, dash), o.settings.firstWindow) || !parseWholeNumber(range.substr(dash + 1), o.settings.lastWindow)) return false;
    } else if (!arg.empty() && arg[0] == '-') {
      return false;
    } else {
      positional.push_back(arg);
    }
  }
  if (positional.size() != 2 || (o.tsvPath.empty() && o.oracleTicks == 0)) return false;
  o.kamataPath = std::string(positional[0]);
  o.oraclePath = std::string(positional[1]);
  return true;
}

// The two WAV files as stereo signals at 48 kHz.
core::Outcome<StereoSignal> readSignal(const std::string& path, std::uint32_t sampleRate) {
  using Result = core::Outcome<StereoSignal>;
  const auto bytes = readFile(path);
  if (!bytes.ok()) return Result::failure(bytes.error);
  const auto wav = parseWav(bytes.value);
  if (!wav.ok()) return Result::failure(path + ": " + wav.error);
  if (wav.value.channels != 2) return Result::failure(path + ": " + std::to_string(wav.value.channels) + " channels, 2 are read");
  if (wav.value.sampleRate != sampleRate) return Result::failure(path + ": " + std::to_string(wav.value.sampleRate) + " Hz, " + std::to_string(sampleRate) + " are read");
  StereoSignal s;
  const std::size_t frames = wav.value.frames();
  s.left.resize(frames);
  s.right.resize(frames);
  for (std::size_t i = 0; i < frames; ++i) {
    s.left[i] = wav.value.samples[2 * i];
    s.right[i] = wav.value.samples[2 * i + 1];
  }
  return Result::success(std::move(s));
}

// The third column of the oracle's tick table, one number a row.
core::Outcome<std::vector<std::uint64_t>> readFieldStarts(const std::string& path) {
  using Result = core::Outcome<std::vector<std::uint64_t>>;
  const auto bytes = readFile(path);
  if (!bytes.ok()) return Result::failure(bytes.error);
  std::vector<std::uint64_t> starts;
  const std::string_view text(reinterpret_cast<const char*>(bytes.value.data()), bytes.value.size());
  std::size_t at = 0;
  while (at < text.size()) {
    std::size_t end = text.find('\n', at);
    if (end == std::string_view::npos) end = text.size();
    std::string_view line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line.empty()) continue;
    std::size_t column = 0, from = 0;
    std::string_view third;
    for (std::size_t i = 0; i <= line.size(); ++i) {
      if (i == line.size() || line[i] == '\t') {
        if (column == 2) third = line.substr(from, i - from);
        ++column;
        from = i + 1;
      }
    }
    std::uint64_t value = 0;
    if (column < 3 || !parseWholeNumber(third, value)) return Result::failure(path + ": row " + std::to_string(starts.size() + 1) + " has no third column that is a number");
    starts.push_back(value);
  }
  if (starts.empty()) return Result::failure(path + ": no rows");
  return Result::success(std::move(starts));
}

const char* bandName(int band) {
  static const char* const names[kOctaveBands] = {"31.5", "63", "125", "250", "500", "1k", "2k", "4k", "8k", "16k"};
  return band < 0 ? "whole" : names[band];
}

void printReport(const Comparison& c, const CompareSettings& s, std::size_t offsetRow, std::size_t kamataTicks, std::size_t oracleFrames) {
  std::printf("time base: Kamata tick 0 = oracle row %zu; %zu Kamata ticks, %zu oracle frames; windows of %u ticks; %zu compared\n", offsetRow, kamataTicks, oracleFrames, s.windowTicks, c.windows.size());
  std::printf("window  tick   lag(frames) peak   L oracle  L kamata   R oracle  R kamata   (whole band, dBFS)\n");
  for (const WindowResult& w : c.windows) {
    char lag[24];
    if (w.lagKnown) std::snprintf(lag, sizeof lag, "%d", w.lag);
    else std::snprintf(lag, sizeof lag, "-");
    std::printf("%5zu %6zu %12s %6.3f %9.2f %9.2f %9.2f %9.2f\n", w.index, w.firstTick, lag, w.peak, w.oracle[0].whole, w.kamata[0].whole, w.oracle[1].whole, w.kamata[1].whole);
  }
  const LagSummary& l = c.lag;
  std::printf("lag: %zu reliable windows; first %d, last %d, smallest %d, largest %d, median %d frames; slope %.2f frames a window (the clock difference of audio-compare.md 2.2 is up to 40)\n", l.reliable, l.first,
              l.last, l.smallest, l.largest, l.median, l.slope);
  std::printf("%-8s %-6s %8s %8s %8s  %s\n", "channel", "band", "counted", "passed", "percent", "bar");
  for (const QuantityResult& q : c.quantities) {
    const double percent = q.counted == 0 ? 0.0 : 100.0 * static_cast<double>(q.passed) / static_cast<double>(q.counted);
    const char* verdict = q.counted == 0 ? "no window above the floor" : q.holds(s.passFraction) ? (q.inBar ? "holds" : "holds (outside the bar)") : (q.inBar ? "FAILS" : "fails (outside the bar)");
    std::printf("%-8s %-6s %8zu %8zu %7.1f%%  %s\n", q.channel == 0 ? "left" : "right", bandName(q.band), q.counted, q.passed, percent, verdict);
  }
  const auto listWindows = [&c](const std::vector<std::size_t>& indices) {
    for (const std::size_t index : indices) std::printf(" %zu", c.windows[index].index);
    if (indices.empty()) std::printf(" none");
    std::printf("\n");
  };
  std::printf("windows by quantity (counted windows only; window numbers):\n");
  for (const QuantityResult& q : c.quantities) {
    if (q.counted == 0) continue;
    std::printf("%s %s passing:", q.channel == 0 ? "left" : "right", bandName(q.band));
    listWindows(q.passing);
    std::printf("%s %s failing:", q.channel == 0 ? "left" : "right", bandName(q.band));
    listWindows(q.failing);
  }
  for (const QuantityResult& q : c.quantities) {
    if (q.worst.empty() || q.holds(s.passFraction)) continue;
    std::printf("worst windows, %s %s: window (first tick) oracle kamata delta lag\n", q.channel == 0 ? "left" : "right", bandName(q.band));
    for (const std::size_t index : q.worst) {
      const WindowResult& w = c.windows[index];
      const ChannelLevels& o = w.oracle[q.channel];
      const ChannelLevels& k = w.kamata[q.channel];
      const double ol = q.band < 0 ? o.whole : o.bands[static_cast<std::size_t>(q.band)];
      const double kl = q.band < 0 ? k.whole : k.bands[static_cast<std::size_t>(q.band)];
      std::printf("  %zu (%zu) %.2f %.2f %+.2f dB %s%d\n", w.index, w.firstTick, ol, kl, kl - ol, w.lagKnown ? "" : "lag unknown ", w.lagKnown ? w.lag : 0);
    }
  }
  std::printf("bar (+-%.2f dB in %.0f %% of the windows above %.0f dBFS): %s\n", s.toleranceDb, 100.0 * s.passFraction, s.floorDb, c.barHolds ? "HOLDS" : "FAILS");
}

}  // namespace

int runSoundCompare(std::span<const std::string_view> args) {
  Options options;
  if (!parseOptions(args, options)) {
    std::fputs(kUsage, stderr);
    return kExitError;
  }
  const auto kamata = readSignal(options.kamataPath, options.settings.sampleRate);
  if (!kamata.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", kamata.error.c_str());
    return kExitError;
  }
  const auto oracle = readSignal(options.oraclePath, options.settings.sampleRate);
  if (!oracle.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", oracle.error.c_str());
    return kExitError;
  }
  const std::size_t ticks = kamata.value.frames() / options.settings.framesPerTick;
  std::vector<double> map;
  if (!options.tsvPath.empty()) {
    const auto starts = readFieldStarts(options.tsvPath);
    if (!starts.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", starts.error.c_str());
      return kExitError;
    }
    map = mapByFieldStarts(starts.value, oracle.value.frames(), options.offsetRow, ticks);
  } else {
    map = mapUniform(options.oracleTicks, oracle.value.frames(), options.offsetRow, ticks);
  }
  const Comparison result = compareSignals(kamata.value, oracle.value, map, options.settings);
  printReport(result, options.settings, options.offsetRow, ticks, oracle.value.frames());
  return result.barHolds ? kExitOk : kExitDiffers;
}

}  // namespace kamata::tool

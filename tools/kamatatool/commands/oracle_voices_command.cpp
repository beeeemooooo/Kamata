#include "commands/oracle_voices_command.h"

#include <algorithm>
#include <bit>
#include <bitset>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <variant>
#include <vector>

#include "command.h"
#include "core/outcome.h"
#include "commands/audio_compare.h"
#include "file_io.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "parse_number.h"

namespace kamata::tool {
namespace {

constexpr std::size_t kVoices = 48;
constexpr std::size_t kVoicesPerCore = 24;
constexpr std::size_t kFirstStreamVoice = 45;   // slots 0 to 2 drive voices 47, 46 and 45 (docs/behaviour/streams.md 9)

constexpr const char* kUsage = "usage: kamatatool oracle-voices <trace.kosn> [--offset-ticks N] [--window-ticks N] [--match <starts.tsv>]\n";

constexpr std::uint32_t kStartFields = 0x600E3;     // the fields word of a voice's start (docs/formats/ORACLE_SOUND.md 6.3)
constexpr std::size_t kSetUpTicks = 2;              // starts of Kamata's ticks 0 to 2 are the set-up's (V6's count starts after tick 2)

struct Start {
  std::size_t tick = 0;       // Kamata's tick
  std::int32_t voice = 0;
  std::int32_t left = 0;
  std::int32_t right = 0;
  std::uint32_t sample = 0;   // the oracle's sample address; for Kamata's starts bank << 16 | sample
  bool used = false;
};

// Two levels agree when they differ by at most a tenth of the larger (and one unit, for the levels that are almost zero).
bool levelsAgree(std::int32_t a, std::int32_t b) {
  const std::int32_t larger = std::max(std::abs(a), std::abs(b));
  return std::abs(a - b) <= std::max(1, larger / 10);
}

// Kamata's starts from the TSV `sound-render --starts` writes (a header line, then tick, voice, left, right, bank, sample).
core::Outcome<std::vector<Start>> readKamataStarts(const std::string& path) {
  const auto bytes = readFile(path);
  if (!bytes.ok()) return core::Outcome<std::vector<Start>>::failure(bytes.error);
  std::vector<Start> starts;
  const std::string text(bytes.value.begin(), bytes.value.end());
  std::size_t lineStart = text.find('\n');   // the header
  while (lineStart != std::string::npos && lineStart + 1 < text.size()) {
    ++lineStart;
    const std::size_t end = text.find('\n', lineStart);
    const std::string line = text.substr(lineStart, end == std::string::npos ? std::string::npos : end - lineStart);
    unsigned long long tick = 0;
    int voice = 0, left = 0, right = 0;
    unsigned bank = 0, sample = 0;
    if (std::sscanf(line.c_str(), "%llu %d %d %d %u %u", &tick, &voice, &left, &right, &bank, &sample) != 6)
      return core::Outcome<std::vector<Start>>::failure(path + ": a line is not a start: " + line);
    starts.push_back({static_cast<std::size_t>(tick), voice, left, right, (bank << 16) | sample, false});
    lineStart = end;
  }
  return core::Outcome<std::vector<Start>>::success(std::move(starts));
}

struct VoiceArgs {
  std::size_t offsetRow = kR4OffsetRow, windowTicks = 60;
  std::string path, matchPath;
};

// False (with the usage printed) for anything the options do not accept.
bool parseVoiceArgs(std::span<const std::string_view> args, VoiceArgs& parsed) {
  for (std::size_t i = 0; i < args.size(); ++i) {
    const bool hasValue = i + 1 < args.size();
    if (args[i] == "--offset-ticks" && hasValue && parseWholeNumber(args[i + 1], parsed.offsetRow)) {
      ++i;
    } else if (args[i] == "--window-ticks" && hasValue && parseWholeNumber(args[i + 1], parsed.windowTicks) && parsed.windowTicks != 0) {
      ++i;
    } else if (args[i] == "--match" && hasValue && parsed.matchPath.empty()) {
      parsed.matchPath = std::string(args[++i]);
    } else if (parsed.path.empty() && !args[i].empty() && args[i][0] != '-') {
      parsed.path = std::string(args[i]);
    } else {
      std::fputs(kUsage, stderr);
      return false;
    }
  }
  if (parsed.path.empty() || parsed.offsetRow == 0) {
    std::fputs(kUsage, stderr);
    return false;
  }
  return true;
}

// What the trace's batches add up to: the starts after the set-up, the voices keyed on now, and for each tick the most voices other than the stream voices keyed on at any batch of it.
struct VoiceScan {
  std::vector<Start> oracleStarts;
  std::bitset<kVoices> on;
  std::vector<std::size_t> others;
};

// One tick's batch: the starts it writes and the keys it turns on or off.
void applyBatch(const std::vector<oracle_import::SoundBatchCommand>& commands, std::size_t t, std::size_t offsetRow, VoiceScan& scan) {
  std::size_t core = 0;
  for (const oracle_import::SoundBatchCommand& c : commands) {
    if (c.number == static_cast<std::uint32_t>(oracle_import::SoundBatchCommandNumber::SelectCore) && !c.words.empty()) {
      core = c.words[0] & 1;
    } else if (c.number == static_cast<std::uint32_t>(oracle_import::SoundBatchCommandNumber::VoiceAttributes) && c.words.size() >= 8 && std::popcount(c.words[0]) == 1 && c.words[1] == kStartFields) {
      const std::int64_t kamataTick = static_cast<std::int64_t>(t) - static_cast<std::int64_t>(offsetRow - 1);
      if (kamataTick > static_cast<std::int64_t>(kSetUpTicks))
        scan.oracleStarts.push_back({static_cast<std::size_t>(kamataTick), static_cast<std::int32_t>(core * kVoicesPerCore + std::countr_zero(c.words[0])), static_cast<std::int16_t>(c.words[2] & 0xFFFF), static_cast<std::int16_t>(c.words[2] >> 16), c.words[7], false});
    } else if (c.number == static_cast<std::uint32_t>(oracle_import::SoundBatchCommandNumber::Key) && c.words.size() >= 2) {
      for (std::size_t bit = 0; bit < kVoicesPerCore; ++bit)
        if ((c.words[1] >> bit) & 1u) scan.on.set(core * kVoicesPerCore + bit, c.words[0] != 0);
    }
  }
}

// False (with the reason printed) when a batch of the trace cannot be split.
bool scanVoices(const oracle_import::OracleSoundTrace& trace, const VoiceArgs& args, VoiceScan& scan) {
  scan.others.assign(trace.ticks.size(), 0);
  for (std::size_t t = 0; t < trace.ticks.size(); ++t) {
    for (const oracle_import::OracleSoundRecord& record : trace.ticks[t].records) {
      const auto* call = std::get_if<oracle_import::OracleSoundCall>(&record);
      if (call == nullptr || call->function != oracle_import::kSoundBatchCall) continue;
      const auto commands = oracle_import::splitSoundBatch(call->sent);
      if (!commands.ok()) {
        std::fprintf(stderr, "kamatatool: %s: tick %zu: %s\n", args.path.c_str(), t, commands.error.c_str());
        return false;
      }
      applyBatch(commands.value, t, args.offsetRow, scan);
    }
    std::size_t count = 0;
    for (std::size_t v = 0; v < kFirstStreamVoice; ++v) count += scan.on.test(v) ? 1 : 0;
    scan.others[t] = count;
  }
  return true;
}

// The table of windows and the list of the music-only ones.
void printWindows(const std::vector<std::size_t>& others, std::size_t offsetRow, std::size_t windowTicks) {
  std::vector<std::size_t> musicOnly;
  std::printf("window first-row  voices other than 45-47 keyed on (most in the window)\n");
  for (std::size_t w = 0;; ++w) {
    const std::size_t firstRow = offsetRow + w * windowTicks;   // rows count from 1: row r is the trace's tick r - 1
    if (firstRow + windowTicks - 1 > others.size()) break;
    const std::size_t most = *std::max_element(others.begin() + static_cast<std::ptrdiff_t>(firstRow - 1), others.begin() + static_cast<std::ptrdiff_t>(firstRow - 1 + windowTicks));
    std::printf("%6zu %9zu  %zu%s\n", w, firstRow, most, most == 0 ? "  music-only" : "");
    if (most == 0) musicOnly.push_back(w);
  }
  std::printf("music-only windows (%zu):", musicOnly.size());
  for (const std::size_t w : musicOnly) std::printf(" %zu", w);
  std::printf("\n");
}

// The one rule: an oracle start is matched by a Kamata start within one tick whose two levels agree (notes, voice numbers and samples ignored); a Kamata start matches once.
void printUnmatchedStarts(const std::vector<Start>& oracleStarts, std::vector<Start>& kamataStarts) {
  std::size_t unmatched = 0;
  std::printf("oracle starts after tick %zu: %zu; Kamata's: %zu\n", kSetUpTicks, oracleStarts.size(), kamataStarts.size());
  for (const Start& o : oracleStarts) {
    Start* found = nullptr;
    for (Start& k : kamataStarts) {
      if (k.used || k.tick + 1 < o.tick || k.tick > o.tick + 1 || !levelsAgree(k.left, o.left) || !levelsAgree(k.right, o.right)) continue;
      found = &k;
      break;
    }
    if (found != nullptr) {
      found->used = true;
      continue;
    }
    ++unmatched;
    std::printf("unmatched: tick %zu voice %d levels %d %d sample 0x%X\n", o.tick, o.voice, o.left, o.right, o.sample);
  }
  std::printf("oracle starts not matched: %zu of %zu\n", unmatched, oracleStarts.size());
}

}  // namespace

int runOracleVoices(std::span<const std::string_view> args) {
  VoiceArgs parsed;
  if (!parseVoiceArgs(args, parsed)) return kExitError;
  const auto bytes = readFile(parsed.path);
  if (!bytes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str());
    return kExitError;
  }
  const auto trace = oracle_import::parseOracleSoundTrace(bytes.value);
  if (!trace.ok()) {
    std::fprintf(stderr, "kamatatool: %s: %s\n", parsed.path.c_str(), trace.error.c_str());
    return kExitError;
  }

  VoiceScan scan;
  if (!scanVoices(trace.value, parsed, scan)) return kExitError;
  printWindows(scan.others, parsed.offsetRow, parsed.windowTicks);

  if (!parsed.matchPath.empty()) {
    auto kamata = readKamataStarts(parsed.matchPath);
    if (!kamata.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", kamata.error.c_str());
      return kExitError;
    }
    printUnmatchedStarts(scan.oracleStarts, kamata.value);
  }
  return kExitOk;
}

}  // namespace kamata::tool

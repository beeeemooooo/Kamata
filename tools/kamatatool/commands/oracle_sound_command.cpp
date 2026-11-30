#include "commands/oracle_sound_command.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "command.h"
#include "core/hash.h"
#include "expectations.h"
#include "file_io.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_census.h"

namespace kamata::tool {
namespace {

constexpr std::size_t kShapesShown = 12;

std::string count(std::uint64_t value) { return std::to_string(value); }
unsigned long long wide(std::uint64_t value) { return static_cast<unsigned long long>(value); }

std::string hexKey(std::uint32_t value, int digits) {
  char text[16];
  std::snprintf(text, sizeof text, "%0*x", digits, value);
  return text;
}

// A figure of a map keyed by number: "<prefix><number in hex>", 0 for a number the run does not have.
std::string mapFigure(const std::map<std::uint32_t, std::uint64_t>& map, const std::string& key, const std::string& prefix, int digits) {
  if (key.rfind(prefix, 0) != 0) return {};
  for (const auto& [number, total] : map) {
    if (key == prefix + hexKey(number, digits)) return count(total);
  }
  return "0";
}

std::uint64_t total(const std::map<std::uint32_t, std::uint64_t>& map) {
  std::uint64_t sum = 0;
  for (const auto& [number, value] : map) sum += value;
  return sum;
}

// The value of a census figure as text, or empty for a key the census does not have.
std::string figure(const oracle_import::OracleSoundTrace& trace, const oracle_import::OracleSoundCensus& c, const std::string& key) {
  if (key == "hash") return core::toHex16(trace.traceHash);
  if (key == "ticks") return count(c.ticks);
  if (key == "batches") return count(c.batches);
  if (key == "ticks_with_batch") return count(c.ticksWithBatch);
  if (key == "most_batches_in_a_tick") return count(c.mostBatchesInATick);
  if (key == "ticks_with_calls_outside_batch") return count(c.ticksWithCallsOutsideBatch);
  if (key == "blocking_calls") return count(total(c.blockingCalls));
  if (key == "nowait_calls") return count(total(c.noWaitCalls));
  if (key == "blocking_reply_bytes") return count(c.blockingReplyBytes);
  if (key == "async_replies") return count(c.asyncReplies);
  if (key == "async_reply_bytes") return count(c.asyncReplyBytes);
  if (key == "callbacks") return count(total(c.callbacks));
  if (key == "driver_writes") return count(c.driverWrites);
  if (key == "driver_write_bytes") return count(c.driverWriteBytes);
  if (key == "guest_writes") return count(c.guestWrites);
  if (key == "guest_write_bytes") return count(c.guestWriteBytes);
  if (key == "entry_state_bytes") return count(c.entryStateBytes);
  if (key == "exit_state_bytes") return count(c.exitStateBytes);
  if (key == "shapes") return count(c.tickShapes.size());
  if (key == "problems") return count(c.problems.size());
  if (key == "after_last_tick") return count(trace.afterLastTick.size());
  for (const auto& [map, prefix, digits] : {std::tuple{&c.batchCommands, "command_", 4}, std::tuple{&c.blockingCalls, "blocking_", 4}, std::tuple{&c.noWaitCalls, "nowait_", 4},
                                             std::tuple{&c.callbacks, "callback_", 1}, std::tuple{&c.marks, "mark_", 6}, std::tuple{&c.entryStates, "entry_state_", 6},
                                             std::tuple{&c.exitStates, "exit_state_", 6}, std::tuple{&c.entryArguments, "entry_args_", 6}, std::tuple{&c.returns, "return_", 6}}) {
    const std::string value = mapFigure(*map, key, prefix, digits);
    if (!value.empty()) return value;
  }
  return {};
}

void printMap(const char* title, const std::map<std::uint32_t, std::uint64_t>& map, int digits) {
  std::printf("%s", title);
  if (map.empty()) std::printf(" none");
  for (const auto& [number, value] : map) std::printf(" %0*x:%llu", digits, number, wide(value));
  std::printf("\n");
}

void printShapes(const oracle_import::OracleSoundCensus& c) {
  std::vector<std::pair<std::uint64_t, std::string>> shapes;
  for (const auto& [shape, ticks] : c.tickShapes) shapes.emplace_back(ticks, shape);
  std::sort(shapes.begin(), shapes.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first > b.first : a.second < b.second; });
  std::printf("tick shapes       %zu distinct; the commonest:\n", shapes.size());
  for (std::size_t i = 0; i < std::min(shapes.size(), kShapesShown); ++i) std::printf("  %8llu  %s\n", wide(shapes[i].first), shapes[i].second.c_str());
}

}  // namespace

int runOracleSound(std::span<const std::string_view> args) {
  const char* usage = "usage: kamatatool oracle-sound <trace.kosn> [--expect key=value]...\n";
  if (args.empty()) {
    std::fprintf(stderr, "%s", usage);
    return kExitError;
  }
  Expectations expectations;
  for (std::size_t i = 1; i < args.size(); ++i) {
    if (args[i] != "--expect" || i + 1 >= args.size()) {
      std::fprintf(stderr, "kamatatool: unknown argument '%s'\n%s", std::string(args[i]).c_str(), usage);
      return kExitError;
    }
    if (!expectations.add(args[++i])) return kExitError;
  }
  const auto bytes = readFile(std::string(args[0]));
  if (!bytes.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str());
    return kExitError;
  }
  const auto trace = oracle_import::parseOracleSoundTrace(bytes.value);
  if (!trace.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", trace.error.c_str());
    return kExitError;
  }
  const oracle_import::OracleSoundCensus c = oracle_import::censusOracleSound(trace.value);

  std::printf("hash              %s\n", core::toHex16(trace.value.traceHash).c_str());
  std::printf("ticks             %llu (records after the last tick end: %zu)\n", wide(c.ticks), trace.value.afterLastTick.size());
  std::printf("batches           %llu in %llu ticks (most in a tick: %llu)\n", wide(c.batches), wide(c.ticksWithBatch), wide(c.mostBatchesInATick));
  printMap("batch commands   ", c.batchCommands, 4);
  std::printf("outside the batch %llu ticks have a call that is not the batch\n", wide(c.ticksWithCallsOutsideBatch));
  printMap("blocking calls   ", c.blockingCalls, 4);
  printMap("no-wait calls    ", c.noWaitCalls, 4);
  std::printf("read back         %llu bytes of blocking replies; %llu no-wait replies (%llu bytes); %llu driver writes (%llu bytes)\n", wide(c.blockingReplyBytes),
              wide(c.asyncReplies), wide(c.asyncReplyBytes), wide(c.driverWrites), wide(c.driverWriteBytes));
  printMap("callbacks by type", c.callbacks, 1);
  std::printf("game's writes     %llu (%llu bytes)\n", wide(c.guestWrites), wide(c.guestWriteBytes));
  printMap("marks            ", c.marks, 6);
  printMap("entry states     ", c.entryStates, 6);
  std::printf("entry state bytes %llu\n", wide(c.entryStateBytes));
  printMap("exit states      ", c.exitStates, 6);
  std::printf("exit state bytes  %llu\n", wide(c.exitStateBytes));
  printMap("entries, arguments", c.entryArguments, 6);
  printMap("returns          ", c.returns, 6);
  printShapes(c);
  std::printf("problems          %zu\n", c.problems.size());
  for (std::size_t i = 0; i < std::min<std::size_t>(c.problems.size(), 20); ++i) std::printf("  %s\n", c.problems[i].c_str());

  return expectations.check([&](const std::string& key) { return figure(trace.value, c, key); }, c.problems.empty() ? kExitOk : kExitDiffers);
}

}  // namespace kamata::tool

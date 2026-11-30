#include "commands/oracle_replay_command.h"

#include <array>
#include <cstdio>
#include <string>

#include "command.h"
#include "core/hash.h"
#include "core/replay.h"
#include "file_io.h"
#include "oracle_import/oracle_trace.h"
#include "oracle_import/pad_log.h"
#include "oracle_import/pad_map.h"
#include "oracle_import/replay_from_oracle.h"

namespace kamata::tool {

using namespace oracle_import;

namespace {

int fail(const std::string& message) {
  std::fprintf(stderr, "kamatatool: %s\n", message.c_str());
  return kExitError;
}

std::string asText(const std::vector<std::uint8_t>& bytes) { return std::string(bytes.begin(), bytes.end()); }

}  // namespace

int runOracleReplay(std::span<const std::string_view> args) {
  if (args.size() < 3 || args.size() > 4) {
    std::fprintf(stderr, "usage: kamatatool oracle-replay <ticks.kotk> <pad.jsonl> <out.krpl> [workload.txt]\n");
    return kExitError;
  }
  const auto traceFile = readFile(std::string(args[0]));
  if (!traceFile.ok()) return fail(traceFile.error);
  const auto trace = parseOracleTrace(traceFile.value);
  if (!trace.ok()) return fail(std::string(args[0]) + ": " + trace.error);

  const auto padFile = readFile(std::string(args[1]));
  if (!padFile.ok()) return fail(padFile.error);
  const auto admissions = parsePadLog(asText(padFile.value));
  if (!admissions.ok()) return fail(std::string(args[1]) + ": " + admissions.error);

  std::array<PadSample, 2> initial{};
  if (args.size() == 4) {
    const auto workload = readFile(std::string(args[3]));
    if (!workload.ok()) return fail(workload.error);
    const auto parsed = parsePadInitial(asText(workload.value));
    if (!parsed.ok()) return fail(std::string(args[3]) + ": " + parsed.error);
    initial = parsed.value;
  }

  const PadMap map = mapPads(trace.value, admissions.value, initial);
  const core::Replay replay = makeReplay(trace.value, map, "trace " + core::toHex16(trace.value.trace_hash));
  const auto bytes = core::encodeReplay(replay);
  if (!bytes.ok()) return fail(bytes.error);
  const auto written = writeFile(std::string(args[2]), bytes.value);
  if (!written.ok()) return fail(written.error);

  std::printf("%zu ticks, %zu pad admissions (%zu read by some tick), replay %s (%zu bytes)\n",
              trace.value.ticks.size(), admissions.value.size(), map.admissions_applied, std::string(args[2]).c_str(),
              written.value);
  return kExitOk;
}

}  // namespace kamata::tool

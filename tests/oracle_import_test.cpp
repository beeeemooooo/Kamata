// The oracle trace reader, Fukami's pad log and the pad map (docs/formats/ORACLE_TRACE.md). Synthetic files only: the
// real ones come from the oracle build and are not in this repository.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#include "check.h"
#include "core/byte_io.h"
#include "core/hash.h"
#include "core/replay.h"
#include "oracle_import/oracle_trace.h"
#include "oracle_import/pad_log.h"
#include "oracle_import/pad_map.h"
#include "oracle_import/replay_from_oracle.h"

using namespace kamata::core;
using namespace kamata::oracle_import;

int g_failures = 0;

struct SyntheticTick {
  std::uint32_t tick;
  std::uint32_t tree_calls;
  std::uint64_t pad0_cycle;
  std::uint32_t pad0_buttons;
};

static void seal(ByteWriter& w) { w.u64(fnv1a64(w.bytes().data(), w.bytes().size())); }

// A mode 2 (delta) trace over one 16-byte range; each tick carries one run of `run_length` bytes at `run_offset`.
static std::vector<std::uint8_t> trace(const std::vector<SyntheticTick>& ticks, std::uint32_t mode = 2,
                                       std::uint32_t run_offset = 4, std::uint32_t run_length = 2) {
  ByteWriter w;
  w.raw(std::vector<std::uint8_t>{'K', 'O', 'T', 'K'});
  w.u32(1);
  w.u32(mode);
  w.u32(1);
  w.u32(0x1000);
  w.u32(16);
  for (const SyntheticTick& t : ticks) {
    w.u32(t.tick);
    w.u32(t.tree_calls);
    w.u64(t.tick + 6);        // starts
    w.u64(1000ull * t.tick);  // vblank cycle
    w.u64(1000ull * t.tick + 500);
    w.u64(t.pad0_cycle);
    w.u32(t.pad0_buttons);
    w.u32(0);
    w.u64(0);  // port 1: no read
    w.u32(0);
    w.u32(0);
    w.u64(0x1234);  // payload hash
    if (mode == 1) {
      for (int i = 0; i < 16; ++i) w.u8(static_cast<std::uint8_t>(i));
    } else if (mode == 2) {
      w.u32(1);
      w.u32(run_offset);
      w.u32(run_length);
      for (std::uint32_t i = 0; i < run_length; ++i) w.u8(0xEE);
    }
  }
  seal(w);
  return w.release();
}

static std::vector<std::uint8_t> resealed(std::vector<std::uint8_t> bytes) {
  bytes.resize(bytes.size() - 8);
  ByteWriter w;
  w.raw(bytes);
  seal(w);
  return w.release();
}

static const std::vector<SyntheticTick> kThree = {{1, 0, 0, 0}, {2, 1, 2500, 0x10}, {3, 1, 0, 0}};

static void test_trace_reader() {
  const auto parsed = parseOracleTrace(trace(kThree));
  CHECK(parsed.ok());
  CHECK(parsed.value.ticks.size() == 3);
  CHECK(parsed.value.data_mode == 2);
  CHECK(parsed.value.ranges.size() == 1 && parsed.value.ranges[0].address == 0x1000 && parsed.value.ranges[0].length == 16);
  CHECK(parsed.value.ticks[1].tick == 2 && parsed.value.ticks[1].tree_calls == 1);
  CHECK(parsed.value.ticks[1].starts == 8 && parsed.value.ticks[1].end_cycle == 2500);
  CHECK(parsed.value.ticks[1].pad[0].cycle == 2500 && parsed.value.ticks[1].pad[0].buttons == 0x10);
  CHECK(parsed.value.ticks[1].pad[1].cycle == 0);
  CHECK(parsed.value.ticks[2].payload_hash == 0x1234);

  CHECK(parseOracleTrace(trace(kThree, 0)).ok());  // hash only: no payload
  CHECK(parseOracleTrace(trace(kThree, 1)).ok());  // full
  CHECK(parseOracleTrace(trace({})).ok());         // no tick yet is a valid trace
}

static void test_trace_refusals() {
  const auto good = trace(kThree);
  auto wrongMagic = good;
  wrongMagic[0] = 'X';
  CHECK(!parseOracleTrace(wrongMagic).ok());

  auto version2 = good;
  version2[4] = 2;
  const auto version = parseOracleTrace(resealed(version2));
  CHECK(!version.ok() && version.error.find("version 2") != std::string::npos);

  CHECK(!parseOracleTrace(resealed(trace(kThree, 3))).ok());  // unknown data mode

  auto damaged = good;
  damaged[good.size() / 2] ^= 1;
  const auto sum = parseOracleTrace(damaged);
  CHECK(!sum.ok() && sum.error.find("checksum") != std::string::npos);

  // Every shorter prefix is refused.
  for (std::size_t n = 0; n < good.size(); ++n) {
    CHECK(!parseOracleTrace(std::span<const std::uint8_t>(good).first(n)).ok());
  }

  // A delta run that leaves its range, with a valid checksum.
  const auto outside = parseOracleTrace(trace(kThree, 2, 15, 2));
  CHECK(!outside.ok() && outside.error.find("outside its range") != std::string::npos);
}

// The streaming reader the lockstep tests and the census tools share (D70): each tick's runs reach the sink in the file's order, and the range image holds what they left.
static void test_trace_stream() {
  const auto bytes = trace(kThree);
  auto opened = OracleTraceReader::open(bytes);
  CHECK(opened.ok() && opened.value.dataMode() == 2 && opened.value.ranges().size() == 1);
  OracleRangeImage image(opened.value.ranges());
  std::size_t runs = 0;
  OracleTick tick;
  std::uint32_t last = 0;
  for (;;) {
    const auto more = opened.value.next(tick, [&](const OracleRun& run) {
      ++runs;
      CHECK(run.range == 0 && run.offset == 4 && run.bytes.size() == 2);
      image.apply(run);
    });
    CHECK(more.ok());
    if (!more.ok() || !more.value) break;
    last = tick.tick;
  }
  CHECK(runs == 3 && last == 3 && opened.value.ticksRead() == 3);
  CHECK(image.range(0)[3] == 0 && image.range(0)[4] == 0xEE && image.range(0)[5] == 0xEE && image.range(0)[6] == 0);
  const auto again = opened.value.next(tick);   // at the end it stays at the end
  CHECK(again.ok() && !again.value);

  // Data mode 1 gives each range whole at offset 0; a run outside its range and a cut record are failures of the tick, not of the open.
  // The reader keeps a view of the bytes, so they are named values that outlive it (a temporary is refused at compile time).
  const auto fullBytes = trace(kThree, 1);
  auto full = OracleTraceReader::open(fullBytes);
  std::size_t fullRuns = 0;
  CHECK(full.ok() && full.value.next(tick, [&](const OracleRun& run) { fullRuns += run.offset == 0 && run.bytes.size() == 16; }).value && fullRuns == 1);
  const auto outsideBytes = trace(kThree, 2, 15, 2);
  auto outside = OracleTraceReader::open(outsideBytes);
  CHECK(outside.ok());
  const auto refused = outside.value.next(tick);
  CHECK(!refused.ok() && refused.error.find("record 0") != std::string::npos);
}

static const char* kLine0 =
    "{\"cycle\":100,\"sequence\":1,\"port\":0,\"sample\":\"1 0 8 0.5 -0.25 0 0 0 1 1 1 1 0\",\"start\":2}";
static const char* kLine1 =
    "{\"cycle\":2500,\"sequence\":2,\"port\":0,\"sample\":\"1 0 20 0 0 0 0 0 0 1 1 1 0\",\"start\":9}";
static const char* kLine2 =
    "{\"cycle\":9000,\"sequence\":3,\"port\":0,\"sample\":\"1 0 40 0 0 0 0 0 0 1 1 1 0\",\"start\":30}";

static void test_pad_line() {
  const auto a = parsePadLine(kLine0);
  CHECK(a.ok());
  CHECK(a.value.cycle == 100 && a.value.port == 0);
  CHECK(a.value.sample.connected && a.value.sample.analog_sticks);
  CHECK(a.value.sample.buttons == 0x8);  // hexadecimal in the log
  CHECK(a.value.sample.axes[0] == 0.5f && a.value.sample.axes[1] == -0.25f && a.value.sample.axes[5] == 1.0f);

  CHECK(!parsePadLine("{\"cycle\":1,\"port\":0}").ok());                                        // no sample
  CHECK(!parsePadLine("{\"cycle\":1,\"port\":2,\"sample\":\"1 0 0 0 0 0 0 0 0 1 1 1 0\"}").ok());  // port 2
  CHECK(!parsePadLine("{\"cycle\":1,\"port\":0,\"sample\":\"1 0 0 0 0 0\"}").ok());               // short sample
  CHECK(!parsePadLine("{\"cycle\":1,\"port\":0,\"sample\":\"1 0 0 0 0 0 0 0 0 1 1 1 0 7\"}").ok());  // 14 fields
  CHECK(!parsePadLine("{\"cycle\":1,\"port\":0,\"sample\":\"1 0 0 x 0 0 0 0 0 1 1 1 0\"}").ok());  // not a number
}

static void test_pad_log() {
  const std::string good = std::string(kLine0) + "\n\n" + kLine1 + "\n";
  const auto log = parsePadLog(good);
  CHECK(log.ok() && log.value.size() == 2);
  const auto backwards = parsePadLog(std::string(kLine1) + "\n" + kLine0 + "\n");
  CHECK(!backwards.ok() && backwards.error.find("line 2") != std::string::npos);
  CHECK(!parsePadLog("not json\n").ok());
}

static void test_pad_initial() {
  const auto parsed = parsePadInitial(
      "rrv-gate3-bound-workload 1\npad_initial 0 1 5252564e45555452 0 0 0 0 0 0 0 1 1 0 0\n"
      "pad_initial 1 0 0 0 0 0 0 0 0 0 0 0 0 0\nend 3\n");
  CHECK(parsed.ok());
  CHECK(parsed.value[0].connected && parsed.value[0].analog_sticks && parsed.value[0].buttons == 0);
  CHECK(!parsed.value[1].connected);
  const auto none = parsePadInitial("nothing here\n");
  CHECK(none.ok() && !none.value[0].connected);

  // A malformed line is an error, not a port that silently starts unplugged; so is a short, long or wrong-port one.
  const auto bad = parsePadInitial("pad_initial 0 1 5252564e45555452 0 0 0\n");
  CHECK(!bad.ok() && bad.error.find("line 1") != std::string::npos);
  CHECK(!parsePadInitial("pad_initial 0 1 5252564e45555452 0 0 0 0 0 0 0 1 1 0 0 9\n").ok());
  CHECK(!parsePadInitial("pad_initial 2 1 5252564e45555452 0 0 0 0 0 0 0 1 1 0 0\n").ok());
}

static void test_pad_map() {
  const auto parsed = parseOracleTrace(trace(kThree));
  const auto log = parsePadLog(std::string(kLine0) + "\n" + kLine1 + "\n" + kLine2 + "\n");
  CHECK(parsed.ok() && log.ok());
  PadSample unplugged;
  const PadMap map = mapPads(parsed.value, log.value, {unplugged, unplugged});

  // Tick 1 did not read the pad: the initial sample. Tick 2 read at cycle 2500, so the admission at exactly 2500 is
  // seen (and the one at 100). Tick 3 did not read: it keeps tick 2's sample. The admission at 9000 is never read.
  CHECK(map.samples[0].size() == 3);
  CHECK(!map.samples[0][0].connected);
  CHECK(map.samples[0][1].buttons == 0x20);
  CHECK(map.samples[0][2].buttons == 0x20);
  CHECK(map.admissions_applied == 2);
  CHECK(!map.samples[1][1].connected);  // port 1 was never read nor admitted
}

static void test_replay() {
  const auto parsed = parseOracleTrace(trace(kThree));
  const auto log = parsePadLog(std::string(kLine0) + "\n" + kLine1 + "\n");
  const PadMap map = mapPads(parsed.value, log.value, {PadSample{}, PadSample{}});
  const Replay replay = makeReplay(parsed.value, map, "test");
  CHECK(replay.header.build_id == std::string(kImportBuildTag) + " test");  // marks the layout as this importer's
  CHECK(replay.tickCount() == 3);
  CHECK(replay.header.port_count == 2 && replay.header.record_size == kPadRecordBytes);

  // Tick 2, port 0: connected, sticks, buttons 0x20, then six floats (all zero here).
  const auto record = replay.record(1, 0);
  CHECK(record[0] == 1 && record[1] == 1 && record[2] == 0 && record[3] == 0);
  CHECK(record[4] == 0x20 && record[5] == 0 && record[6] == 0 && record[7] == 0);
  CHECK(replay.record(1, 1)[0] == 0);

  // The first admission's axis 0 is 0.5f: its bits sit in the first float slot of a tick that reads after cycle 100.
  const auto first = parsePadLog(std::string(kLine0) + "\n");
  const PadMap early = mapPads(parsed.value, first.value, {PadSample{}, PadSample{}});
  const Replay earlyReplay = makeReplay(parsed.value, early, "x");  // record() is a view into it: keep it alive
  const auto sample = earlyReplay.record(1, 0);
  std::uint32_t bits = 0;
  std::memcpy(&bits, sample.data() + 8, 4);
  float axis = 0;
  std::memcpy(&axis, &bits, 4);
  CHECK(axis == 0.5f);

  const auto encoded = encodeReplay(replay);
  CHECK(encoded.ok());
  const auto decoded = decodeReplay(encoded.value);
  CHECK(decoded.ok() && decoded.value.inputs == replay.inputs);
}

// `oracle_import_test --emit <dir>` writes the files the kamatatool CLI test reads: a trace, a pad log, a workload and
// a damaged copy of the trace.
static bool emit(const std::string& dir) {
  const auto write = [&](const char* name, const std::string& bytes) {
    std::ofstream out(dir + "/" + name, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
  };
  const auto good = trace(kThree);
  auto damaged = good;
  damaged[damaged.size() / 2] ^= 1;
  const auto text = [](const std::vector<std::uint8_t>& b) { return std::string(b.begin(), b.end()); };
  return write("ticks.kotk", text(good)) && write("ticks_damaged.kotk", text(damaged)) &&
         write("pad.jsonl", std::string(kLine0) + "\n" + kLine1 + "\n" + kLine2 + "\n") &&
         write("workload.txt", "pad_initial 0 1 5252564e45555452 0 0 0 0 0 0 0 1 1 0 0\n") &&
         write("workload_bad.txt", "pad_initial 0 1 5252564e45555452 0 0 0\n");
}

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--emit") return emit(argv[2]) ? 0 : 1;
  test_trace_reader();
  test_trace_refusals();
  test_trace_stream();
  test_pad_line();
  test_pad_log();
  test_pad_initial();
  test_pad_map();
  test_replay();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("oracle import: all checks passed\n");
  return 0;
}

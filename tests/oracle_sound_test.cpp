// The reader of the oracle's sound trace, the batch's cut into commands and the census (tools/oracle_import/oracle_sound*.h; docs/formats/ORACLE_SOUND.md) over a
// made-up trace of two ticks: every record kind read back field by field, the ticks cut where the tick ends are, every refusal, and the census's counts and shapes.
// Nothing of a real run is in it; the real trace is read by `kamatatool oracle-sound` (BASELINES "K4 O").
#include <array>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <utility>
#include <string>
#include <variant>
#include <vector>

#include "check.h"
#include "core/byte_io.h"
#include "core/hash.h"
#include "oracle_import/oracle_sound.h"
#include "oracle_import/oracle_sound_batch.h"
#include "oracle_import/oracle_sound_census.h"

using namespace kamata;
using namespace kamata::oracle_import;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::uint32_t kInlineLimit = 8;

Bytes words(std::initializer_list<std::uint32_t> values) {
  core::ByteWriter out;
  for (const std::uint32_t value : values) out.u32(value);
  return out.release();
}

// Writes a trace the way the oracle does: the header, the records, then the end record with the hash of everything before it.
class TraceWriter {
 public:
  explicit TraceWriter(std::uint32_t version = 3) {
    out_.raw(Bytes{'K', 'O', 'S', 'N'});
    out_.u32(version);
    out_.u32(kInlineLimit);
  }

  void tickEnd(std::uint32_t counter, std::uint64_t cycle) { out_.u8(1), out_.u32(counter), out_.u64(cycle); }
  void mark(std::uint32_t address) { out_.u8(2), out_.u32(address); }
  void call(std::uint64_t cycle, std::uint32_t function, std::uint32_t mode, std::uint64_t asyncId, const Bytes& sent, std::uint32_t capacity, const Bytes& reply) {
    out_.u8(3), out_.u64(cycle), out_.u32(function), out_.u32(mode), out_.u64(asyncId);
    sized(sent);
    out_.u32(capacity);
    sized(reply);
  }
  void asyncReply(std::uint64_t id, std::uint64_t done, std::uint64_t delivered, const Bytes& bytes) {
    out_.u8(4), out_.u64(id), out_.u64(done), out_.u64(delivered);
    sized(bytes);
  }
  void callback(std::uint64_t raised, std::uint64_t delivered, std::uint32_t type, std::uint32_t a1, std::uint32_t a2) {
    out_.u8(5), out_.u64(raised), out_.u64(delivered), out_.u32(type), out_.u32(a1), out_.u32(a2);
  }
  void write(bool byDriver, std::uint64_t cycle, std::uint32_t address, std::uint32_t size, std::uint64_t hash, const Bytes& first) {
    out_.u8(byDriver ? 7 : 6), out_.u64(cycle), out_.u32(address), out_.u32(size), out_.u64(hash);
    sized(first);
  }
  void entryState(std::uint32_t function, const std::vector<std::pair<std::uint32_t, Bytes>>& regions) {
    out_.u8(8), out_.u32(function), out_.u32(static_cast<std::uint32_t>(regions.size()));
    for (const auto& [address, bytes] : regions) out_.u32(address), sized(bytes);
  }
  void exitState(std::uint32_t function, const std::vector<std::pair<std::uint32_t, Bytes>>& regions) {
    out_.u8(11), out_.u32(function), out_.u32(static_cast<std::uint32_t>(regions.size()));
    for (const auto& [address, bytes] : regions) out_.u32(address), sized(bytes);
  }
  void entryArguments(std::uint32_t function, std::uint32_t returnAddress, const std::vector<std::uint32_t>& arguments) {
    out_.u8(9), out_.u32(function), out_.u32(returnAddress);
    for (const std::uint32_t argument : arguments) out_.u32(argument);
  }
  void returned(std::uint32_t function) { out_.u8(10), out_.u32(function); }
  void raw(std::uint8_t byte) { out_.u8(byte); }

  Bytes sealed() const {
    Bytes bytes = out_.bytes();
    core::ByteWriter tail;
    tail.u8(0xFF);
    tail.u64(core::fnv1a64(bytes.data(), bytes.size()));
    bytes.insert(bytes.end(), tail.bytes().begin(), tail.bytes().end());
    return bytes;
  }

 private:
  void sized(const Bytes& bytes) { out_.u32(static_cast<std::uint32_t>(bytes.size())), out_.raw(bytes); }
  core::ByteWriter out_;
};

// A batch: both cores selected and asked for their key status, a voice's attributes, a key-on.
Bytes goodBatch() {
  return words({0x0002, 0, 0x7240, 1, 0x600E3, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0x0005, 1, 3, 0x6418, 0x11, 0x0002, 1, 0x6418, 0x22, 0xFFFFFFFF, 0xDEAD});
}

// Two ticks and a record after them.
TraceWriter goodTrace() {
  TraceWriter t;
  t.write(true, 90, 0x1EE0711, 1, 0xAA, {7});
  t.callback(95, 99, 2, 0xE00000, 6);
  t.write(false, 100, 0x1EE0000, 392, 0xBB, Bytes(kInlineLimit, 9));
  t.mark(0x29F990);
  t.call(110, 0xFFFE, 1, 5, goodBatch(), 64, {});
  t.mark(0x294B00);
  t.mark(0x294B00);
  t.mark(0x2045E8);
  t.asyncReply(5, 120, 130, Bytes(64, 1));
  t.tickEnd(41, 200);
  t.mark(0x29F990);
  t.call(210, 0x4059, 0, 0, words({0x1DAC4C0, 0, 6}), 16, words({0x10B90, 0, 0, 0}));
  t.entryState(0x294F08, {{0x1D72300, Bytes(16, 3)}, {0x1D9A960, words({0x81})}, {0x1D73B70, {}}});
  t.tickEnd(42, 300);
  t.mark(0x29F990);
  return t;
}

bool refused(const Bytes& bytes, const char* part) {
  const auto result = parseOracleSoundTrace(bytes);
  if (result.ok()) return false;
  if (result.error.find(part) == std::string::npos) std::printf("refused with '%s', expected a mention of '%s'\n", result.error.c_str(), part);
  return result.error.find(part) != std::string::npos;
}

void readsEveryRecord() {
  const auto parsed = parseOracleSoundTrace(goodTrace().sealed());
  CHECK(parsed.ok());
  if (!parsed.ok()) {
    std::printf("%s\n", parsed.error.c_str());
    return;
  }
  const OracleSoundTrace& trace = parsed.value;
  CHECK(trace.inlineLimit == kInlineLimit && trace.ticks.size() == 2 && trace.afterLastTick.size() == 1);
  if (trace.ticks.size() != 2) return;
  const OracleSoundTick& first = trace.ticks[0];
  CHECK(first.counter == 41 && first.endCycle == 200 && first.records.size() == 9);
  if (first.records.size() != 9) return;

  const auto* patch = std::get_if<OracleSoundWrite>(&first.records[0]);
  CHECK(patch && patch->byDriver && patch->cycle == 90 && patch->address == 0x1EE0711 && patch->size == 1 && patch->hash == 0xAA && patch->firstBytes == Bytes{7});
  const auto* callback = std::get_if<OracleSoundCallback>(&first.records[1]);
  CHECK(callback && callback->raisedCycle == 95 && callback->deliveredCycle == 99 && callback->type == 2 && callback->a1 == 0xE00000 && callback->a2 == 6);
  const auto* stream = std::get_if<OracleSoundWrite>(&first.records[2]);
  CHECK(stream && !stream->byDriver && stream->size == 392 && stream->hash == 0xBB && stream->firstBytes.size() == kInlineLimit);
  const auto* mark = std::get_if<OracleSoundMark>(&first.records[3]);
  CHECK(mark && mark->address == 0x29F990);
  const auto* batch = std::get_if<OracleSoundCall>(&first.records[4]);
  CHECK(batch && batch->cycle == 110 && batch->function == kSoundBatchCall && batch->mode == 1 && batch->asyncId == 5 && batch->sent == goodBatch());
  CHECK(batch && batch->replyCapacity == 64 && batch->reply.empty());
  const auto* reply = std::get_if<OracleSoundAsyncReply>(&first.records[8]);
  CHECK(reply && reply->asyncId == 5 && reply->doneCycle == 120 && reply->deliveredCycle == 130 && reply->bytes == Bytes(64, 1));

  const OracleSoundTick& second = trace.ticks[1];
  CHECK(second.counter == 42 && second.endCycle == 300 && second.records.size() == 3);
  const auto* direct = second.records.size() == 3 ? std::get_if<OracleSoundCall>(&second.records[1]) : nullptr;
  CHECK(direct && direct->function == 0x4059 && direct->asyncId == 0 && direct->replyCapacity == 16 && direct->reply == words({0x10B90, 0, 0, 0}));

  const auto* entry = second.records.size() == 3 ? std::get_if<OracleSoundEntryState>(&second.records[2]) : nullptr;
  CHECK(entry && entry->function == 0x294F08 && entry->regions.size() == 3);
  if (entry && entry->regions.size() == 3) {
    CHECK(entry->regions[0].address == 0x1D72300 && entry->regions[0].bytes == Bytes(16, 3));
    CHECK(entry->regions[1].address == 0x1D9A960 && entry->regions[1].bytes == words({0x81}) && entry->regions[2].bytes.empty());
  }

  // A version 1 trace (the records of piece O) is still read.
  TraceWriter old(1);
  old.mark(0x29F990);
  old.tickEnd(1, 2);
  CHECK(parseOracleSoundTrace(old.sealed()).ok());

  // The records of version 3: an exit state, an entry with its arguments (a0 to a3, t0 to t3) and a return, read as they were written.
  TraceWriter three;
  three.mark(0x29F990);
  three.entryState(0x29F990, {{0x310958, Bytes(4, 5)}});
  three.exitState(0x29F990, {{0x1D9A948, words({1, 2})}, {0x1E36910, {}}});
  three.entryArguments(0x2A1118, 0x265A00, {3, 1, 0, 0, 7, 8, 9, 10});
  three.returned(0x2045E8);
  three.tickEnd(7, 9);
  const auto parsedThree = parseOracleSoundTrace(three.sealed());
  CHECK(parsedThree.ok() && parsedThree.value.ticks.size() == 1 && parsedThree.value.ticks[0].records.size() == 5);
  if (parsedThree.ok() && parsedThree.value.ticks.size() == 1 && parsedThree.value.ticks[0].records.size() == 5) {
    const auto& records = parsedThree.value.ticks[0].records;
    const auto* exit = std::get_if<OracleSoundExitState>(&records[2]);
    CHECK(exit && exit->function == 0x29F990 && exit->regions.size() == 2 && exit->regions[0].address == 0x1D9A948 && exit->regions[0].bytes == words({1, 2}) && exit->regions[1].bytes.empty());
    const std::array<std::uint32_t, 8> expectedArguments = {3, 1, 0, 0, 7, 8, 9, 10};
    const auto* arguments = std::get_if<OracleSoundEntryArguments>(&records[3]);
    CHECK(arguments && arguments->function == 0x2A1118 && arguments->returnAddress == 0x265A00 && arguments->arguments == expectedArguments);
    const auto* returned = std::get_if<OracleSoundReturn>(&records[4]);
    CHECK(returned && returned->function == 0x2045E8);
    // They are counted, have no letter in a tick's shape and are not the entry states.
    const OracleSoundCensus census = censusOracleSound(parsedThree.value);
    CHECK(census.exitStates.at(0x29F990) == 1 && census.exitStateBytes == 8 && census.entryArguments.at(0x2A1118) == 1 && census.returns.at(0x2045E8) == 1);
    CHECK(census.entryStates.at(0x29F990) == 1 && census.entryStateBytes == 4 && census.tickShapes.at("S") == 1);
  }

  // A trace with no record at all is a trace.
  const auto empty = parseOracleSoundTrace(TraceWriter().sealed());
  CHECK(empty.ok() && empty.value.ticks.empty() && empty.value.afterLastTick.empty());
}

void refusesWhatIsWrong() {
  const Bytes good = goodTrace().sealed();
  CHECK(refused(Bytes(10, 0), "too short"));
  Bytes magic = good;
  magic[0] = 'X';
  CHECK(refused(magic, "wrong magic"));
  CHECK(refused(TraceWriter(4).sealed(), "version 4"));
  CHECK(refused(TraceWriter(0).sealed(), "version 0"));
  Bytes damaged = good;
  damaged[40] ^= 1;
  CHECK(refused(damaged, "checksum mismatch"));
  CHECK(refused(Bytes(good.begin(), good.end() - 1), "checksum mismatch"));

  TraceWriter unknown = goodTrace();
  unknown.raw(12);
  CHECK(refused(unknown.sealed(), "tick 2, record 1: unknown record kind 12"));
  TraceWriter early(1);  // kind 8 came with version 2
  early.entryState(0x294F08, {});
  CHECK(refused(early.sealed(), "a record of kind 8 in a version 1 trace"));
  TraceWriter exitInTwo(2);  // the kinds 9 to 11 came with version 3
  exitInTwo.exitState(0x29F990, {});
  CHECK(refused(exitInTwo.sealed(), "a record of kind 11 in a version 2 trace"));
  TraceWriter secondArguments(2);
  secondArguments.entryArguments(0x2A1118, 0, {});
  CHECK(refused(secondArguments.sealed(), "a record of kind 9 in a version 2 trace"));
  TraceWriter secondReturn(2);
  secondReturn.returned(0x2045E8);
  CHECK(refused(secondReturn.sealed(), "a record of kind 10 in a version 2 trace"));
  TraceWriter shortState = goodTrace();
  shortState.raw(8), shortState.raw(0), shortState.raw(0), shortState.raw(0), shortState.raw(0);  // a state that stops after a third of its function's address
  CHECK(refused(shortState.sealed(), "truncated record"));
  TraceWriter shortArguments = goodTrace();  // an entry with its arguments that stops after the return address
  shortArguments.raw(9), shortArguments.raw(0), shortArguments.raw(0), shortArguments.raw(0), shortArguments.raw(0);
  CHECK(refused(shortArguments.sealed(), "truncated record"));
  TraceWriter cut = goodTrace();
  cut.raw(5), cut.raw(1), cut.raw(2);  // a callback of two bytes
  CHECK(refused(cut.sealed(), "truncated record"));
  TraceWriter longBlob;
  longBlob.raw(4);
  for (int i = 0; i < 24; ++i) longBlob.raw(0);
  longBlob.raw(0xFF), longBlob.raw(0xFF), longBlob.raw(0xFF), longBlob.raw(0x7F);  // a reply that says it is two gigabytes long
  CHECK(refused(longBlob.sealed(), "truncated record"));

  // A write keeps its first bytes up to the limit: all of a short one, the limit's worth of a long one.
  TraceWriter fewer;
  fewer.write(false, 1, 2, 392, 3, Bytes(kInlineLimit - 1, 0));
  CHECK(refused(fewer.sealed(), "a write whose kept bytes are not its first bytes"));
  TraceWriter more;
  more.write(true, 1, 2, 1, 3, Bytes(2, 0));
  CHECK(refused(more.sealed(), "a write whose kept bytes are not its first bytes"));
}

void cutsTheBatch() {
  const auto commands = splitSoundBatch(goodBatch());
  CHECK(commands.ok() && commands.value.size() == 6);
  if (commands.ok() && commands.value.size() == 6) {
    CHECK(commands.value[0].number == 0x0002 && commands.value[0].words == std::vector<std::uint32_t>{0});
    CHECK(commands.value[1].number == 0x7240 && commands.value[1].words.size() == 16 && commands.value[1].words[0] == 1 && commands.value[1].words[15] == 16);
    CHECK(commands.value[2].number == 0x0005 && commands.value[2].words == std::vector<std::uint32_t>({1, 3}));
    CHECK(commands.value[3].number == 0x6418 && commands.value[5].number == 0x6418 && commands.value[5].words == std::vector<std::uint32_t>{0x22});
  }
  // The other commands, each with its length; an end word alone is an empty batch.
  const auto others = splitSoundBatch(words({0x0006, 1, 0x000A, 2, 3, 0x000B, 1, 4, 0x0202, 4, 5, 0x7128, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 0x7314, 1, 2, 3, 4, 5, 0xFFFFFFFF}));
  CHECK(others.ok() && others.value.size() == 6 && others.value[4].words.size() == 10 && others.value[5].words.size() == 5);
  const auto none = splitSoundBatch(words({0xFFFFFFFF}));
  CHECK(none.ok() && none.value.empty());

  const auto unknown = splitSoundBatch(words({0x0002, 0, 0x1234, 0xFFFFFFFF}));
  CHECK(!unknown.ok() && unknown.error.find("the batch command 0x00001234 at word 2 is not known") != std::string::npos);
  const auto past = splitSoundBatch(words({0x7240, 1, 2, 3}));
  CHECK(!past.ok() && past.error.find("0x00007240 at word 0 runs past the batch") != std::string::npos);
  const auto endless = splitSoundBatch(words({0x0002, 0}));
  CHECK(!endless.ok() && endless.error.find("no end word") != std::string::npos);
  CHECK(!splitSoundBatch({}).ok());
}

void countsTheTrace() {
  const auto parsed = parseOracleSoundTrace(goodTrace().sealed());
  CHECK(parsed.ok());
  if (!parsed.ok()) return;
  const OracleSoundCensus census = censusOracleSound(parsed.value);
  CHECK(census.ticks == 2 && census.batches == 1 && census.ticksWithBatch == 1 && census.mostBatchesInATick == 1);
  CHECK(census.batchCommands.size() == 4 && census.batchCommands.at(0x0002) == 2 && census.batchCommands.at(0x6418) == 2 && census.batchCommands.at(0x7240) == 1 && census.batchCommands.at(0x0005) == 1);
  CHECK(census.blockingCalls.size() == 1 && census.blockingCalls.at(0x4059) == 1 && census.noWaitCalls.empty() && census.ticksWithCallsOutsideBatch == 1);
  CHECK(census.blockingReplyBytes == 16 && census.asyncReplies == 1 && census.asyncReplyBytes == 64);
  CHECK(census.callbacks.size() == 1 && census.callbacks.at(2) == 1);
  CHECK(census.driverWrites == 1 && census.driverWriteBytes == 1 && census.guestWrites == 1 && census.guestWriteBytes == 392);
  CHECK(census.marks.at(0x29F990) == 3 && census.marks.at(0x294B00) == 2 && census.marks.at(0x2045E8) == 1);
  CHECK(census.entryStates.size() == 1 && census.entryStates.at(0x294F08) == 1 && census.entryStateBytes == 20);  // and it leaves the shapes alone
  // A tick's shape: its records as letters in order, a run of one letter as the letter and its length.
  CHECK(census.tickShapes.size() == 2 && census.tickShapes.at("d k g S B F2 T r") == 1 && census.tickShapes.at("S c") == 1);
  CHECK(census.problems.empty());

  // A batch that cannot be cut is a problem with its tick; a no-wait call that is not the batch is counted as one.
  TraceWriter t;
  t.call(1, 0xFFFE, 1, 1, words({0x1234, 0xFFFFFFFF}), 64, {});
  t.call(2, 0x0202, 1, 2, words({0}), 16, {});
  t.tickEnd(1, 10);
  t.tickEnd(2, 20);
  const auto bad = parseOracleSoundTrace(t.sealed());
  CHECK(bad.ok());
  if (!bad.ok()) return;
  const OracleSoundCensus counted = censusOracleSound(bad.value);
  CHECK(counted.problems.size() == 1 && counted.problems[0].find("tick 0: the batch command 0x00001234") != std::string::npos);
  CHECK(counted.noWaitCalls.at(0x0202) == 1 && counted.tickShapes.at("B n") == 1 && counted.tickShapes.at("-") == 1);
}

}  // namespace

int main() {
  readsEveryRecord();
  refusesWhatIsWrong();
  cutsTheBatch();
  countsTheTrace();
  if (g_failures != 0) std::printf("%d checks failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

#include "oracle_import/oracle_sound.h"

#include <algorithm>
#include <string>
#include <utility>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::oracle_import {
namespace {

constexpr std::uint32_t kMagic = 0x4E534F4Bu;  // "KOSN" read as a little-endian u32
constexpr std::uint32_t kOldestVersion = 1, kVersion = 3;  // version 2 adds the kind 8 record, version 3 the kinds 9 to 11
constexpr std::size_t kHeaderBytes = 12;
constexpr std::size_t kTrailerBytes = 9;       // the end record: its kind and the hash

enum Kind : std::uint8_t { kTickEnd = 1, kMark = 2, kCall = 3, kAsyncReply = 4, kCallback = 5, kGuestWrite = 6, kDriverWrite = 7, kEntryState = 8, kEntryArguments = 9, kReturn = 10, kExitState = 11, kEnd = 0xFF };

using Trace = core::Outcome<OracleSoundTrace>;

// A length and that many bytes. A length past the end of the file fails the reader, and nothing is allocated for it.
std::vector<std::uint8_t> sizedBytes(core::ByteReader& in) {
  const std::uint32_t size = in.u32();
  const auto bytes = in.raw(size);
  return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
}

OracleSoundCall readCall(core::ByteReader& in) {
  OracleSoundCall call;
  call.cycle = in.u64();
  call.function = in.u32();
  call.mode = in.u32();
  call.asyncId = in.u64();
  call.sent = sizedBytes(in);
  call.replyCapacity = in.u32();
  call.reply = sizedBytes(in);
  return call;
}

OracleSoundAsyncReply readAsyncReply(core::ByteReader& in) {
  OracleSoundAsyncReply reply;
  reply.asyncId = in.u64();
  reply.doneCycle = in.u64();
  reply.deliveredCycle = in.u64();
  reply.bytes = sizedBytes(in);
  return reply;
}

OracleSoundCallback readCallback(core::ByteReader& in) {
  OracleSoundCallback callback;
  callback.raisedCycle = in.u64();
  callback.deliveredCycle = in.u64();
  callback.type = in.u32();
  callback.a1 = in.u32();
  callback.a2 = in.u32();
  return callback;
}

OracleSoundWrite readWrite(core::ByteReader& in, bool byDriver) {
  OracleSoundWrite write;
  write.byDriver = byDriver;
  write.cycle = in.u64();
  write.address = in.u32();
  write.size = in.u32();
  write.hash = in.u64();
  write.firstBytes = sizedBytes(in);
  return write;
}

// A function's address and its regions: the body of a kind 8 and a kind 11 record.
template <class State>
State readState(core::ByteReader& in) {
  State state;
  state.function = in.u32();
  const std::uint32_t count = in.u32();
  for (std::uint32_t i = 0; i < count && in.ok(); ++i) {
    OracleSoundRegion region;
    region.address = in.u32();
    region.bytes = sizedBytes(in);
    state.regions.push_back(std::move(region));
  }
  return state;
}

OracleSoundEntryArguments readEntryArguments(core::ByteReader& in) {
  OracleSoundEntryArguments entry;
  entry.function = in.u32();
  entry.returnAddress = in.u32();
  for (std::uint32_t& argument : entry.arguments) argument = in.u32();
  return entry;
}

}  // namespace

core::Outcome<OracleSoundTrace> parseOracleSoundTrace(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < kHeaderBytes + kTrailerBytes) return Trace::failure("oracle sound trace: file too short");
  const auto body = bytes.first(bytes.size() - kTrailerBytes);
  core::ByteReader in(body);
  if (in.u32() != kMagic) return Trace::failure("oracle sound trace: wrong magic (not KOSN)");
  const std::uint32_t version = in.u32();
  if (version < kOldestVersion || version > kVersion) return Trace::failure("oracle sound trace: version " + std::to_string(version) + ", expected 1 to 3");

  // The checksum comes before the body, so damage is named as damage.
  OracleSoundTrace trace;
  core::ByteReader tail(bytes.last(kTrailerBytes));
  const std::uint8_t endKind = tail.u8();
  trace.traceHash = tail.u64();
  if (endKind != kEnd || core::fnv1a64(body.data(), body.size()) != trace.traceHash) {
    return Trace::failure("oracle sound trace: checksum mismatch (damaged or truncated file)");
  }
  trace.inlineLimit = in.u32();

  std::vector<OracleSoundRecord> pending;
  while (in.remaining() > 0) {
    const std::uint8_t kind = in.u8();
    const std::string where = "oracle sound trace: tick " + std::to_string(trace.ticks.size()) + ", record " + std::to_string(pending.size()) + ": ";
    switch (kind) {
      case kTickEnd: {
        OracleSoundTick tick;
        tick.counter = in.u32();
        tick.endCycle = in.u64();
        tick.records = std::exchange(pending, {});
        trace.ticks.push_back(std::move(tick));
        break;
      }
      case kMark: pending.emplace_back(OracleSoundMark{in.u32()}); break;
      case kCall: pending.emplace_back(readCall(in)); break;
      case kAsyncReply: pending.emplace_back(readAsyncReply(in)); break;
      case kCallback: pending.emplace_back(readCallback(in)); break;
      case kGuestWrite:
      case kDriverWrite: {
        OracleSoundWrite write = readWrite(in, kind == kDriverWrite);
        if (in.ok() && write.firstBytes.size() != std::min(write.size, trace.inlineLimit)) return Trace::failure(where + "a write whose kept bytes are not its first bytes");
        pending.emplace_back(std::move(write));
        break;
      }
      case kEntryState:
        if (version < 2) return Trace::failure(where + "a record of kind 8 in a version " + std::to_string(version) + " trace");
        pending.emplace_back(readState<OracleSoundEntryState>(in));
        break;
      case kEntryArguments:
      case kReturn:
      case kExitState:
        if (version < 3) return Trace::failure(where + "a record of kind " + std::to_string(kind) + " in a version " + std::to_string(version) + " trace");
        if (kind == kEntryArguments) pending.emplace_back(readEntryArguments(in));
        else if (kind == kReturn) pending.emplace_back(OracleSoundReturn{in.u32()});
        else pending.emplace_back(readState<OracleSoundExitState>(in));
        break;
      default: return Trace::failure(where + "unknown record kind " + std::to_string(kind));
    }
    if (!in.ok()) return Trace::failure(where + "truncated record");
  }
  trace.afterLastTick = std::move(pending);
  return Trace::success(std::move(trace));
}

}  // namespace kamata::oracle_import

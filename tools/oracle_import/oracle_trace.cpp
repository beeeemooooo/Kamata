#include "oracle_import/oracle_trace.h"

#include <algorithm>
#include <string>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::oracle_import {
namespace {

constexpr std::uint32_t kVersion = 1;
constexpr std::uint32_t kMagic = 0x4B544F4Bu;  // "KOTK" read as a little-endian u32
constexpr std::uint32_t kMaxRanges = 1u << 16;
constexpr std::size_t kTrailerBytes = 8;

using Trace = core::Outcome<OracleTrace>;
using Reader = core::Outcome<OracleTraceReader>;

// The payload of one tick: a range's whole bytes (mode 1) or its delta runs (mode 2), each handed to the sink. False when a delta does not fit its range; a short read leaves `in` not ok, which the caller reports.
bool readPayload(core::ByteReader& in, std::uint32_t mode, const std::vector<OracleRange>& ranges, const OracleRunSink& sink) {
  for (std::uint32_t r = 0; r < ranges.size(); ++r) {
    const OracleRange& range = ranges[r];
    if (mode == 1) {
      const auto bytes = in.raw(range.length);
      if (in.ok() && sink) sink({r, 0, bytes});
    } else if (mode == 2) {
      const std::uint32_t runs = in.u32();
      for (std::uint32_t i = 0; i < runs && in.ok(); ++i) {
        const std::uint32_t offset = in.u32();
        const std::uint32_t length = in.u32();
        if (offset > range.length || length > range.length - offset) return false;
        const auto bytes = in.raw(length);
        if (in.ok() && sink) sink({r, offset, bytes});
      }
    }
    if (!in.ok()) return true;  // the caller reports the truncation
  }
  return true;
}

}  // namespace

core::Outcome<OracleTraceReader> OracleTraceReader::open(std::span<const std::uint8_t> bytes) {
  if (bytes.size() < 16 + kTrailerBytes) return Reader::failure("oracle trace: file too short");
  OracleTraceReader reader;
  reader.body_ = bytes.first(bytes.size() - kTrailerBytes);
  core::ByteReader in(reader.body_);
  if (in.u32() != kMagic) return Reader::failure("oracle trace: wrong magic (not KOTK)");
  const std::uint32_t version = in.u32();
  if (version != kVersion) return Reader::failure("oracle trace: version " + std::to_string(version) + ", expected 1");

  // The checksum comes before the body, as in the replay file, so damage is named as damage.
  core::ByteReader tail(bytes.last(kTrailerBytes));
  reader.traceHash_ = tail.u64();
  if (core::fnv1a64(reader.body_.data(), reader.body_.size()) != reader.traceHash_)
    return Reader::failure("oracle trace: checksum mismatch (damaged or truncated file)");

  reader.dataMode_ = in.u32();
  if (reader.dataMode_ > 2) return Reader::failure("oracle trace: unknown data mode " + std::to_string(reader.dataMode_));
  const std::uint32_t range_count = in.u32();
  if (range_count > kMaxRanges) return Reader::failure("oracle trace: too many ranges");
  for (std::uint32_t i = 0; i < range_count; ++i) {
    OracleRange range;
    range.address = in.u32();
    range.length = in.u32();
    reader.ranges_.push_back(range);
  }
  if (!in.ok()) return Reader::failure("oracle trace: header cut short");
  reader.at_ = reader.body_.size() - in.remaining();
  return Reader::success(std::move(reader));
}

core::Outcome<bool> OracleTraceReader::next(OracleTick& tick, const OracleRunSink& sink) {
  using Result = core::Outcome<bool>;
  if (at_ >= body_.size()) return Result::success(false);
  core::ByteReader in(body_.subspan(at_));
  OracleTick t;
  t.tick = in.u32();
  t.tree_calls = in.u32();
  t.starts = in.u64();
  t.vblank_cycle = in.u64();
  t.end_cycle = in.u64();
  for (OraclePadRead& pad : t.pad) {
    pad.cycle = in.u64();
    pad.buttons = in.u32();
    in.u32();  // reserved
  }
  t.payload_hash = in.u64();
  if (!readPayload(in, dataMode_, ranges_, sink)) return Result::failure("oracle trace: a delta run lies outside its range, in record " + std::to_string(ticks_));
  if (!in.ok()) return Result::failure("oracle trace: record " + std::to_string(ticks_) + " is cut short");
  at_ = body_.size() - in.remaining();
  ++ticks_;
  tick = t;
  return Result::success(true);
}

OracleRangeImage::OracleRangeImage(const std::vector<OracleRange>& ranges) {
  for (const OracleRange& range : ranges) bytes_.emplace_back(range.length, std::uint8_t{0});
}

void OracleRangeImage::apply(const OracleRun& run) {
  if (run.range >= bytes_.size() || run.offset > bytes_[run.range].size() || run.bytes.size() > bytes_[run.range].size() - run.offset) return;   // (a reader of other ranges: nothing to write)
  std::copy(run.bytes.begin(), run.bytes.end(), bytes_[run.range].begin() + run.offset);
}

core::Outcome<OracleTrace> parseOracleTrace(std::span<const std::uint8_t> bytes) {
  auto opened = OracleTraceReader::open(bytes);
  if (!opened.ok()) return Trace::failure(opened.error);
  OracleTraceReader& reader = opened.value;
  OracleTrace trace;
  trace.data_mode = reader.dataMode();
  trace.ranges = reader.ranges();
  trace.trace_hash = reader.traceHash();
  for (;;) {
    OracleTick tick;
    const auto more = reader.next(tick);
    if (!more.ok()) return Trace::failure(more.error);
    if (!more.value) break;
    trace.ticks.push_back(tick);
  }
  return Trace::success(std::move(trace));
}

}  // namespace kamata::oracle_import

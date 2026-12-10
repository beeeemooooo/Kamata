#include "host/flow_track_file.h"

#include <algorithm>
#include <iterator>
#include <string>

#include "core/byte_io.h"
#include "core/hash.h"

namespace kamata::host {
namespace {

constexpr std::uint8_t kMagic[4] = {'K', 'F', 'L', 'W'};
constexpr std::size_t kPrefix = 4 + 4 + 8;   // magic, version, sum

// The bits of the controls' flags: the first word holds the player's, the second the second pad's and the browser's.
constexpr std::uint16_t kSecondBits = 13;
constexpr std::uint32_t kFlagBits = 22;

void varint(core::ByteWriter& out, std::uint64_t value) {
  while (value >= 0x80) {
    out.u8(static_cast<std::uint8_t>(value | 0x80));
    value >>= 7;
  }
  out.u8(static_cast<std::uint8_t>(value));
}

bool readVarint(core::ByteReader& in, std::uint64_t& value) {
  value = 0;
  for (unsigned shift = 0; shift < 64; shift += 7) {
    const std::uint8_t byte = in.u8();
    if (!in.ok()) return false;
    if (shift == 63 && (byte & 0x7E) != 0) return false;   // (the tenth byte holds the top bit alone)
    value |= static_cast<std::uint64_t>(byte & 0x7F) << shift;
    if ((byte & 0x80) == 0) return true;
  }
  return false;
}

// The booleans of a `ControlState` as bits, in a fixed order (the file's: append only, with a new version).
std::uint32_t flagsOf(const ControlState& c) {
  const bool bits[] = {c.left, c.right, c.up, c.down, c.start, c.confirm, c.back, c.escape, c.l1, c.r1, c.triangle, c.square, c.circle, c.lookBack, c.select, c.devWin, c.gamepad,
                       c.browser.previous, c.browser.next, c.browser.pause, c.browser.step, c.browser.restart};
  std::uint32_t flags = 0;
  for (std::size_t n = 0; n < std::size(bits); ++n) flags |= (bits[n] ? 1u : 0u) << n;
  return flags;
}

void setFlags(ControlState& c, std::uint32_t flags) {
  bool* const bits[] = {&c.left, &c.right, &c.up, &c.down, &c.start, &c.confirm, &c.back, &c.escape, &c.l1, &c.r1, &c.triangle, &c.square, &c.circle, &c.lookBack, &c.select, &c.devWin, &c.gamepad,
                        &c.browser.previous, &c.browser.next, &c.browser.pause, &c.browser.step, &c.browser.restart};
  for (std::size_t n = 0; n < std::size(bits); ++n) *bits[n] = (flags >> n & 1u) != 0;
}

std::uint16_t secondFlagsOf(const SecondPad& s) {
  const bool bits[] = {s.left, s.right, s.up, s.down, s.accelerate, s.brake, s.start, s.confirm, s.back, s.l1, s.r1, s.lookBack, s.connected};
  std::uint16_t flags = 0;
  for (std::size_t n = 0; n < std::size(bits); ++n) flags = static_cast<std::uint16_t>(flags | (bits[n] ? 1u : 0u) << n);
  return flags;
}

void setSecondFlags(SecondPad& s, std::uint16_t flags) {
  bool* const bits[] = {&s.left, &s.right, &s.up, &s.down, &s.accelerate, &s.brake, &s.start, &s.confirm, &s.back, &s.l1, &s.r1, &s.lookBack, &s.connected};
  for (std::size_t n = 0; n < std::size(bits); ++n) *bits[n] = (flags >> n & 1u) != 0;
}

void putControls(core::ByteWriter& out, const ControlState& c) {
  out.u32(flagsOf(c));
  out.u16(secondFlagsOf(c.second));
  out.u8(c.throttle);
  out.u8(c.brake);
  out.u8(c.stickX);
  out.u8(c.stickY);
  out.u16(0);   // (reserved: zero)
}

bool getControls(core::ByteReader& in, ControlState& c) {
  const std::uint32_t flags = in.u32();
  if (flags >> kFlagBits != 0) return false;   // (an undefined bit would not come back out of `encode`)
  setFlags(c, flags);
  const std::uint16_t second = in.u16();
  if (second >> kSecondBits != 0) return false;
  setSecondFlags(c.second, second);
  c.throttle = in.u8();
  c.brake = in.u8();
  c.stickX = in.u8();
  c.stickY = in.u8();
  return in.u16() == 0 && in.ok();
}

}  // namespace

std::vector<std::uint8_t> encodeFlowTrack(const FlowTrack& track) {
  core::ByteWriter body;
  body.string16(track.version);
  body.u64(track.endTick);
  body.u8(track.extraChaseCamera ? 1 : 0);
  body.u8(static_cast<std::uint8_t>((track.hasCareer ? 1 : 0) | (track.hasStore ? 2 : 0)));
  body.u32(static_cast<std::uint32_t>(track.career.size()));
  body.raw(track.career);
  body.string16(track.refusal);
  body.u32(static_cast<std::uint32_t>(track.changes.size()));
  std::uint64_t last = 0;
  for (const FlowControlChange& change : track.changes) {
    varint(body, change.tick - last);
    last = change.tick;
    putControls(body, change.controls);
  }
  body.u32(static_cast<std::uint32_t>(track.checkpoints.size()));
  last = 0;
  for (const FlowCheckpoint& checkpoint : track.checkpoints) {
    varint(body, checkpoint.tick - last);
    last = checkpoint.tick;
    body.u8(checkpoint.mode);
    body.u32(checkpoint.random);
  }
  const auto& payload = body.bytes();
  core::ByteWriter out;
  out.raw(std::span<const std::uint8_t>(kMagic, 4));
  out.u32(kFlowTrackVersion);
  out.u64(core::fnv1a64(payload.data(), payload.size()));
  out.raw(payload);
  return out.release();
}

core::Outcome<FlowTrack> decodeFlowTrack(const std::vector<std::uint8_t>& bytes) {
  using Result = core::Outcome<FlowTrack>;
  if (bytes.size() < kPrefix) return Result::failure("the flow track is too short");
  if (!std::equal(kMagic, kMagic + 4, bytes.begin())) return Result::failure("the flow track has the wrong magic: it is not a --record-flow file");
  core::ByteReader head(std::span<const std::uint8_t>(bytes).subspan(4, 12));
  const std::uint32_t version = head.u32();
  const std::uint64_t sum = head.u64();
  if (version != kFlowTrackVersion) return Result::failure("the flow track's version " + std::to_string(version) + " is not known (this program reads " + std::to_string(kFlowTrackVersion) + ")");
  const std::span<const std::uint8_t> payload = std::span<const std::uint8_t>(bytes).subspan(kPrefix);
  if (core::fnv1a64(payload.data(), payload.size()) != sum) return Result::failure("the flow track's checksum differs: the file is damaged");

  core::ByteReader in(payload);
  FlowTrack track;
  track.version = in.string16();
  track.endTick = in.u64();
  const std::uint8_t camera = in.u8(), career = in.u8();
  if (camera > 1 || career > 3 || (career == 1)) return Result::failure("the flow track has a bad flag");   // (a career file without a store is none)
  track.extraChaseCamera = camera != 0;
  track.hasCareer = (career & 1) != 0;
  track.hasStore = (career & 2) != 0;
  const std::uint32_t careerSize = in.u32();
  if (careerSize > in.remaining()) return Result::failure("the flow track is cut short");
  const auto careerBytes = in.raw(careerSize);
  track.career.assign(careerBytes.begin(), careerBytes.end());
  track.refusal = in.string16();
  const std::uint32_t changes = in.u32();
  std::uint64_t at = 0;
  for (std::uint32_t n = 0; n < changes; ++n) {
    std::uint64_t delta = 0;
    FlowControlChange change;
    if (!readVarint(in, delta) || !getControls(in, change.controls)) return Result::failure("the flow track's controls are cut short or damaged");
    if (n > 0 && delta == 0) return Result::failure("the flow track's controls are out of order");
    if (delta > UINT64_MAX - at) return Result::failure("the flow track's control ticks overflow");
    at += delta;
    if (at > track.endTick) return Result::failure("the flow track has controls past its end");
    change.tick = at;
    track.changes.push_back(change);
  }
  const std::uint32_t checkpoints = in.u32();
  at = 0;
  for (std::uint32_t n = 0; n < checkpoints; ++n) {
    std::uint64_t delta = 0;
    if (!readVarint(in, delta)) return Result::failure("the flow track's checkpoints are cut short");
    if (n > 0 && delta == 0) return Result::failure("the flow track's checkpoints are out of order");
    if (delta > UINT64_MAX - at) return Result::failure("the flow track's checkpoint ticks overflow");
    at += delta;
    if (at > track.endTick) return Result::failure("the flow track has checkpoints past its end");
    FlowCheckpoint checkpoint;
    checkpoint.tick = at;
    checkpoint.mode = in.u8();
    checkpoint.random = in.u32();
    track.checkpoints.push_back(checkpoint);
  }
  if (!in.ok() || in.remaining() != 0) return Result::failure("the flow track has the wrong length");
  return Result::success(std::move(track));
}

}  // namespace kamata::host

#include "assets/geometry/command_stream.h"

#include <cstdio>

#include "assets/geometry/units.h"
#include "core/byte_io.h"

namespace kamata::assets::geometry {
namespace {

// Bytes of one element by unpack format number; 0 for the numbers the hardware leaves unused.
constexpr std::uint8_t kElementBytes[16] = {4, 2, 1, 0, 8, 4, 2, 0, 12, 6, 3, 0, 16, 8, 4, 2};

// The width in bytes of one component of a format, and how many a format has.
unsigned componentBytes(UnpackFormat f) {
  switch (static_cast<unsigned>(f) & 3u) {
    case 0: return 4;
    case 1: return 2;
    default: return 1;
  }
}

}  // namespace

std::int32_t unpackComponent(std::span<const std::uint8_t> s, const Unpack& u, std::size_t element, unsigned component) {
  const unsigned width = componentBytes(u.format);
  const std::size_t at = u.dataOffset + element * kElementBytes[static_cast<unsigned>(u.format)] + component * width;
  if (width == 4) return static_cast<std::int32_t>(core::readLe32(s, at));
  if (width == 2) {
    const auto value = static_cast<std::uint16_t>(s[at] | s[at + 1] << 8);
    return u.zeroExtend ? static_cast<std::int32_t>(value) : static_cast<std::int16_t>(value);
  }
  return u.zeroExtend ? static_cast<std::int32_t>(s[at]) : static_cast<std::int8_t>(s[at]);
}

bool StreamReader::fail(const char* what, std::size_t at) {
  char text[96];
  std::snprintf(text, sizeof text, "%s at stream offset 0x%zX", what, at);
  error_ = text;
  return false;
}

bool StreamReader::next(StreamCommand& command) {
  command = {};
  if (!error_.empty() || at_ + 4 > stream_.size()) return false;
  const std::size_t codeAt = at_;
  const std::uint32_t code = core::readLe32(stream_, at_);
  at_ += 4;
  const std::uint32_t cmd = (code >> 24) & 0x7Fu, num = (code >> 16) & 0xFFu, imm = code & 0xFFFFu;

  if ((cmd & 0x60u) == 0x60u) {
    const unsigned format = cmd & 0xFu;
    if (kElementBytes[format] == 0) return fail("unpack of an unused format", codeAt);
    if (cmd & 0x10u) return fail("masked unpack", codeAt);
    const std::size_t count = num ? num : 256u;
    const std::size_t bytes = count * kElementBytes[format];
    if (at_ + bytes > stream_.size()) return fail("unpack data runs past the stream", codeAt);
    command.op = StreamOp::Unpack;
    command.unpack = {static_cast<UnpackFormat>(format), static_cast<std::uint16_t>(imm & 0x3FFu), static_cast<std::uint16_t>(count),
                      (imm & 0x4000u) != 0, at_};
    at_ += (bytes + 3) & ~std::size_t{3};
    return true;
  }
  switch (cmd) {
    case 0x00:  // no operation
    case 0x11:  // wait for the end of the unit's program
      command.op = StreamOp::Skip;
      return true;
    case 0x01:  // the write cycle: the models write contiguously, which is what the lifters assume
      if ((imm & 0xFFu) != ((imm >> 8) & 0xFFu)) return fail("write cycle with a stride", codeAt);
      command.op = StreamOp::Skip;
      return true;
    case 0x05:  // the unpack mode: plain data
      if ((imm & 3u) != 0) return fail("unpack mode other than plain", codeAt);
      command.op = StreamOp::Skip;
      return true;
    case 0x14:  // run a program from an address
    case 0x15:
    case 0x17:  // continue the running program
      command.op = StreamOp::Run;
      command.program = static_cast<std::uint16_t>(imm);
      command.continuation = cmd == 0x17;
      return true;
    case 0x20:  // the mask word of a masked unpack: nothing here is masked, but the word follows
      if (at_ + 4 > stream_.size()) return fail("mask word runs past the stream", codeAt);
      at_ += 4;
      command.op = StreamOp::Skip;
      return true;
    case 0x30:  // the row and column registers: a quadword follows
    case 0x31:
      if (at_ + 16 > stream_.size()) return fail("row or column data runs past the stream", codeAt);
      at_ += 16;
      command.op = StreamOp::Skip;
      return true;
    case 0x4A: {  // a program upload: (count) doublewords
      const std::size_t bytes = (num ? num : 256u) * 8u;
      if (at_ + bytes > stream_.size()) return fail("program upload runs past the stream", codeAt);
      at_ += bytes;
      command.op = StreamOp::Skip;
      return true;
    }
    case 0x50:  // a packet for the graphics chip, the immediate counts quadwords
    case 0x51: {
      const std::size_t bytes = static_cast<std::size_t>(imm ? imm : 65536u) * 16u;
      if (at_ + bytes > stream_.size()) return fail("direct packet runs past the stream", codeAt);
      command.op = StreamOp::Direct;
      command.dataOffset = at_;
      command.dataBytes = bytes;
      at_ += bytes;
      return true;
    }
    default: {
      char text[48];
      std::snprintf(text, sizeof text, "unknown command 0x%02X", cmd);
      return fail(text, codeAt);
    }
  }
}

}  // namespace kamata::assets::geometry

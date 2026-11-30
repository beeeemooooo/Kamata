#pragma once
// A stream of the commands a model's data feeds the original's vector unit through (docs/formats/COURSE_MODEL.md, 3): data
// unpacks into the unit's memory, runs of its program, direct packets of register writes. The reader splits a stream into its
// commands and says where each one's data is; it keeps nothing of the unit. A command it does not know stops the read by name.
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace kamata::assets::geometry {

// The element formats of an unpack command: how many components of what width a vertex attribute has.
enum class UnpackFormat : std::uint8_t {
  S32 = 0, S16 = 1, S8 = 2,
  V2x32 = 4, V2x16 = 5, V2x8 = 6,
  V3x32 = 8, V3x16 = 9, V3x8 = 10,
  V4x32 = 12, V4x16 = 13, V4x8 = 14, V4x5 = 15,
};

struct Unpack {
  UnpackFormat format = UnpackFormat::S32;
  std::uint16_t address = 0;   // where in the unit's memory the data lands, in quadwords
  std::uint16_t count = 0;     // elements
  bool zeroExtend = false;     // 16- and 8-bit components are unsigned
  std::size_t dataOffset = 0;  // in the stream
};

enum class StreamOp : std::uint8_t {
  Unpack,
  Run,     // a run of the unit's program (the command's immediate is the program's address in 8-byte steps)
  Direct,  // a packet of register writes for the graphics chip
  Skip,    // a command that carries nothing a lifter reads (no-ops, flushes, masks, rows, program uploads)
};

struct StreamCommand {
  StreamOp op = StreamOp::Skip;
  Unpack unpack;                // Unpack
  std::uint16_t program = 0;    // Run: the immediate
  bool continuation = false;    // Run: continues the running program instead of starting at the address
  std::size_t dataOffset = 0;   // Direct: where the packet is
  std::size_t dataBytes = 0;    // Direct: its length
};

// Components of an element of an unpack, as integers (signed unless `zeroExtend`).
std::int32_t unpackComponent(std::span<const std::uint8_t> stream, const Unpack& unpack, std::size_t element, unsigned component);

class StreamReader {
 public:
  explicit StreamReader(std::span<const std::uint8_t> stream) : stream_(stream) {}

  // The next command. Returns false at the end of the stream and when it is not well formed; `error()` is empty in the first case.
  bool next(StreamCommand& command);

  const std::string& error() const { return error_; }

 private:
  bool fail(const char* what, std::size_t at);

  std::span<const std::uint8_t> stream_;
  std::size_t at_ = 0;
  std::string error_;
};

}  // namespace kamata::assets::geometry

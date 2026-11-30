#pragma once
// The C library's record in guest memory: a word at 0x003182CC points at it (assumed to be the library's per-thread record). Its
// first word is errno (0x2CBC88 stores a domain error there, 0x2D52E0 returns the pointer) and the state of rand (0x2D5F40) is at
// +0x58. docs/behaviour/fields-spark.md 3.
#include <optional>

#include "core/library_random.h"
#include "lazy_records.h"
#include "thunk.h"

namespace kamata::v1::library_record {

constexpr std::uint32_t kPointer = 0x3182CC;
constexpr std::uint32_t kErrno = 0x00;
constexpr std::uint32_t kRandState = 0x58;

// Where the state word is (the record the pointer names, +0x58).
inline std::uint32_t stateAddress(Call& call) { return call.readU32(kPointer) + kRandState; }

inline core::LibraryRandomStream readRandom(Call& call) { return {call.readU32(stateAddress(call))}; }
inline void writeRandom(Call& call, const core::LibraryRandomStream& random) { call.writeU32(stateAddress(call), random.state); }

// The state as a stage asks for it: read from the library's record at the first draw, stored back by `flush` when a draw was made. (A call that
// never draws does not look at the record: its pointer need not be set.)
class LazyRandom {
 public:
  LazyRandom(Call& call, AliasGuard& guard) : call_(call), guard_(guard) {}
  std::uint32_t value() {
    if (!stream_) {
      const std::uint32_t at = stateAddress(call_);
      if (registeredAt_ != at) guard_.addRange(at, sizeof(std::uint32_t));  // once for each address the library's record has been at
      registeredAt_ = at;
      stream_ = readRandom(call_);
    }
    return stream_->value();
  }
  // The state stored if a draw was made.
  void flush() {
    if (stream_) writeRandom(call_, *stream_);
  }
  // Forgotten after a flush: the next draw reads the state again (a function called in between may have drawn).
  void reset() { stream_.reset(); }

 private:
  Call& call_;
  AliasGuard& guard_;
  std::optional<core::LibraryRandomStream> stream_;
  std::optional<std::uint32_t> registeredAt_;
};

}  // namespace kamata::v1::library_record

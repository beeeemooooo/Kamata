#pragma once
// A reader of the oracle's menu trace (docs/formats/MENU_TRACE.md, versions 1 and 2) for the menus' test module. It reads the whole file into memory (12.5 MB for walk W1, a few milliseconds), walks the records without
// building anything for the ticks before the span, keeps the delta-coded memory blocks up to date, and returns the ticks of the span with their calls, draws, words and the pad and menu blocks as they stand at the tick's end.
#include <cstdint>
#include <string>
#include <vector>

namespace kamata::menutest {

// A value the writer read through an integer argument at the call's entry (version 2): `arg` is the argument's index, `mode` 0 a fixed count of bytes, 1 a string.
struct TracePointerRead {
  std::uint8_t arg = 0;
  std::uint8_t mode = 0;
  std::uint16_t length = 0;
};

struct TraceFunction {
  std::uint32_t address = 0;
  char kind = 'P';             // 'P' primitive, 'S' sound call, 'W' loader wait, 'R' srand, 'C' memory-card wrapper
  std::uint8_t ints = 0;
  std::uint8_t floats = 0;
  std::uint8_t stack = 0;
  std::string name;
  bool returns = false;                         // version 2: the call's v0 and f0 follow its arguments
  std::vector<TracePointerRead> pointers;       // version 2
};

struct TraceCall {
  std::uint32_t function = 0;          // index into the header's table
  std::uint32_t returnAddress = 0;
  std::uint8_t flags = 0;
  std::vector<std::uint32_t> ints, floats, stack;
  std::vector<std::vector<std::uint8_t>> pointed;   // version 2: the bytes behind each pointer read, in the header's order
  bool hasReturn = false;
  std::uint32_t v0 = 0;                // version 2: what the call returned
  std::uint32_t f0 = 0;                // and its float result's bits
};

struct TraceDraw {
  std::uint32_t returnAddress = 0;
  std::uint32_t stateBefore = 0;
};

// One record of a tick in the order the game made it: a call (index into `calls`) or a draw (index into `draws`).
struct TraceEvent {
  bool isDraw = false;
  std::uint32_t index = 0;
};

struct TraceTick {
  std::uint32_t counter = 0;
  std::vector<std::uint32_t> words;    // the header's word list at the tick's end
  std::uint32_t randState = 0;
  std::uint32_t randDraws = 0;
  std::vector<TraceCall> calls;
  std::vector<TraceDraw> draws;
  std::vector<TraceEvent> events;
  std::vector<std::vector<std::uint8_t>> blocks;   // each block's bytes at the tick's end
};

struct TraceBlockInfo {
  std::uint32_t address = 0;
  std::uint32_t length = 0;
  bool indirect = false;   // version 2: `address` names a word that holds the block's address (the colour table)
};

class MenuTrace {
 public:
  // False with a message when the file cannot be read or is not a version-1 trace.
  bool open(const std::string& path, std::string& error);

  const std::vector<TraceFunction>& functions() const { return functions_; }
  const std::vector<std::uint32_t>& wordAddresses() const { return wordAddresses_; }
  const std::vector<TraceBlockInfo>& blockInfo() const { return blockInfo_; }
  std::uint32_t version() const { return version_; }
  std::uint32_t firstTick() const { return first_; }
  std::uint32_t lastTick() const { return last_; }

  // The index of the logged function at `address`, or -1.
  int functionAt(std::uint32_t address) const;
  // The index of the word at `address` in a tick's `words`, or -1.
  int wordIndex(std::uint32_t address) const;
  // The index of the block that starts at `address`, or -1.
  int blockIndex(std::uint32_t address) const;
  // The index of the indirect block (a word that names the block's address, read again each tick) at `address`, or -1: a trace may hold the pointer word and the block behind it under one address.
  int indirectBlockIndex(std::uint32_t address) const;

  // What a span read gives besides the ticks: the last tick before the span (the machine's entry state: its words and blocks, no calls) and every call of kind 'S' made before the span, in order (for a model of the
  // state those calls left, such as the music's track).
  struct Before {
    TraceTick entry;
    bool hasEntry = false;
    std::vector<TraceCall> soundCalls;
  };

  // The ticks whose counter is in [from, to], in order, each with the blocks as they stand at its end. False with a message on a bad file.
  bool readSpan(std::uint32_t from, std::uint32_t to, std::vector<TraceTick>& out, Before& before, std::string& error) const;

  std::vector<std::uint8_t> data_;
  std::vector<TraceFunction> functions_;
  std::vector<std::uint32_t> wordAddresses_;
  std::vector<TraceBlockInfo> blockInfo_;
  std::uint32_t version_ = 0;
  std::uint32_t first_ = 0, last_ = 0;
  std::uint32_t chunk_ = 16;
  std::size_t body_ = 0;
};

}  // namespace kamata::menutest

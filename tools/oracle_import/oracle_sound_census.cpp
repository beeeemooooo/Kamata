#include "oracle_import/oracle_sound_census.h"

#include <algorithm>
#include <utility>

#include "oracle_import/oracle_sound_batch.h"

namespace kamata::oracle_import {
namespace {

// The letters of a tick's shape (docs/formats/ORACLE_SOUND.md 5).
constexpr std::uint32_t kTreeRoot = 0x2045E8, kCarSounds = 0x29F990, kReplyWait = 0x298F90, kThirdCall = 0x293538, kCoreFlush = 0x294B00;

char markLetter(std::uint32_t address) {
  switch (address) {
    case kTreeRoot: return 'T';
    case kCarSounds: return 'S';
    case kReplyWait: return 'W';
    case kThirdCall: return 'M';
    case kCoreFlush: return 'F';
    default: return '?';
  }
}

// What one tick (or the records after the last tick) adds to the census, and the tick's shape.
class TickCounter {
 public:
  TickCounter(OracleSoundCensus& census, std::string name) : census_(census), name_(std::move(name)) {}

  void operator()(const OracleSoundMark& mark) {
    ++census_.marks[mark.address];
    letter(markLetter(mark.address));
  }

  void operator()(const OracleSoundCall& call) {
    if (call.function == kSoundBatchCall) {
      ++census_.batches;
      ++batches_;
      const auto commands = splitSoundBatch(call.sent);
      if (!commands.ok()) census_.problems.push_back(name_ + ": " + commands.error);
      for (const SoundBatchCommand& command : commands.value) ++census_.batchCommands[command.number];
      letter('B');
      return;
    }
    outsideBatch_ = true;
    if (call.asyncId == 0) {
      ++census_.blockingCalls[call.function];
      census_.blockingReplyBytes += call.reply.size();
      letter('c');
    } else {
      ++census_.noWaitCalls[call.function];
      letter('n');
    }
  }

  // A state captured at an entry or an exit, an entry with its arguments and a return are no exchange with the driver: they are counted and have no letter, so that the shapes stay those of version 1.
  void operator()(const OracleSoundEntryState& state) {
    ++census_.entryStates[state.function];
    for (const OracleSoundRegion& region : state.regions) census_.entryStateBytes += region.bytes.size();
  }

  void operator()(const OracleSoundExitState& state) {
    ++census_.exitStates[state.function];
    for (const OracleSoundRegion& region : state.regions) census_.exitStateBytes += region.bytes.size();
  }

  void operator()(const OracleSoundEntryArguments& entry) { ++census_.entryArguments[entry.function]; }

  void operator()(const OracleSoundReturn& returned) { ++census_.returns[returned.function]; }

  void operator()(const OracleSoundAsyncReply& reply) {
    ++census_.asyncReplies;
    census_.asyncReplyBytes += reply.bytes.size();
    letter('r');
  }

  void operator()(const OracleSoundCallback& callback) {
    ++census_.callbacks[callback.type];
    letter('k');
  }

  void operator()(const OracleSoundWrite& write) {
    if (write.byDriver) {
      ++census_.driverWrites;
      census_.driverWriteBytes += write.size;
      letter('d');
    } else {
      ++census_.guestWrites;
      census_.guestWriteBytes += write.size;
      letter('g');
    }
  }

  // Closes a tick: its shape and what it says about the batch.
  void endTick() {
    flushRun();
    ++census_.ticks;
    ++census_.tickShapes[shape_.empty() ? "-" : shape_];
    census_.ticksWithBatch += batches_ > 0;
    census_.mostBatchesInATick = std::max(census_.mostBatchesInATick, batches_);
    census_.ticksWithCallsOutsideBatch += outsideBatch_;
  }

 private:
  // A run of the same letter is the letter and its length ("F2"), so that a tick's shape does not depend on how many times a thing repeats only through its number.
  void letter(char c) {
    if (c == run_) {
      ++runLength_;
      return;
    }
    flushRun();
    run_ = c;
    runLength_ = 1;
  }

  void flushRun() {
    if (run_ == 0) return;
    if (!shape_.empty()) shape_ += ' ';
    shape_ += run_;
    if (runLength_ > 1) shape_ += std::to_string(runLength_);
    run_ = 0;
  }

  OracleSoundCensus& census_;
  std::string name_;
  std::string shape_;
  char run_ = 0;
  std::uint64_t runLength_ = 0;
  std::uint64_t batches_ = 0;
  bool outsideBatch_ = false;
};

}  // namespace

OracleSoundCensus censusOracleSound(const OracleSoundTrace& trace) {
  OracleSoundCensus census;
  for (std::size_t index = 0; index < trace.ticks.size(); ++index) {
    TickCounter counter(census, "tick " + std::to_string(index));
    for (const OracleSoundRecord& record : trace.ticks[index].records) std::visit(counter, record);
    counter.endTick();
  }
  TickCounter rest(census, "after the last tick");
  for (const OracleSoundRecord& record : trace.afterLastTick) std::visit(rest, record);
  return census;
}

}  // namespace kamata::oracle_import

#pragma once
// The records of one kind that a stage asks for, read from guest memory the first time each is asked for and stored back, as changes, at the end
// (docs/behaviour/simstate.md 7.7: a large table is reached through a callable that reads lazily). One address gives one object for the whole
// call, so two references to the same bytes see the same record; a stage never holds two copies of a record. Records of different addresses and
// kinds must not share a byte (7.5): an `AliasGuard` shared by the kinds a call uses traps when they do. Test tool: it knows the layout of guest
// memory through the field map it is given.
#include <cstdint>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "field_map.h"
#include "record_io.h"
#include "thunk.h"

namespace kamata::v1 {

// The bytes of the fields of every record a call has read: a new record whose fields lie on them is a violation, because the stage would see
// two copies of the same bytes.
class AliasGuard {
 public:
  explicit AliasGuard(Call& call) : call_(call) {}

  // A word or a run of bytes that is not a record (the library's random state).
  void addRange(std::uint32_t address, std::uint32_t bytes) {
    for (const std::pair<std::uint32_t, std::uint32_t>& range : ranges_)
      if (rangesOverlap(address, bytes, range.first, range.second)) {
        call_.trap("two records of one call share a byte of guest memory");
        return;
      }
    ranges_.emplace_back(address, bytes);
  }

  template <std::size_t N>
  void add(std::uint32_t address, const FieldMap<N>& map) {
    for (const FieldEntry& f : map) {
      const std::uint32_t at = address + f.gameOffset;
      for (const std::pair<std::uint32_t, std::uint32_t>& range : ranges_)
        if (rangesOverlap(at, gameBytesOf(f), range.first, range.second)) {
          call_.trap("two records of one call share a byte of guest memory");
          return;
        }
    }
    for (const FieldEntry& f : map) ranges_.emplace_back(address + f.gameOffset, gameBytesOf(f));
  }

 private:
  Call& call_;
  std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges_;  // start and byte count
};

template <class Record, const auto& Map>
class LazyRecords {
 public:
  LazyRecords(Call& call, AliasGuard& guard) : call_(call), guard_(guard) {}

  // The record at `address`.
  Record& at(std::uint32_t address) {
    Entry& entry = entries_[address];
    if (!entry.now) {
      guard_.add(address, Map);
      entry.before = std::make_unique<Record>(readRecord<Record>(call_, address, Map));
      entry.now = std::make_unique<Record>(*entry.before);
    }
    return *entry.now;
  }

  // The fields that changed, stored.
  void flush() {
    for (auto& [address, entry] : entries_) writeChanges(call_, address, *entry.before, *entry.now, Map);
  }

  // Every record read again from guest memory, in place (a function called after a flush may have written any of them); the references handed
  // out stay valid.
  void reload() {
    for (auto& [address, entry] : entries_) {
      *entry.before = readRecord<Record>(call_, address, Map);
      *entry.now = *entry.before;
    }
  }

 private:
  struct Entry {
    std::unique_ptr<Record> before, now;
  };
  Call& call_;
  AliasGuard& guard_;
  std::map<std::uint32_t, Entry> entries_;
};

}  // namespace kamata::v1

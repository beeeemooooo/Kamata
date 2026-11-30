#include "career/rules/awards.h"

#include <algorithm>

namespace kamata::career {
namespace {

constexpr std::size_t kFirst = 1;                  // entry 0 is never used
constexpr std::size_t kEnd = 30;                   // entries 1..29
constexpr std::uint8_t kFreeMarker = 0x10;         // the type of an entry that is free for the kinds that take any free entry
constexpr std::uint32_t kLastCount = 28;

std::uint8_t low(std::int32_t v) { return static_cast<std::uint8_t>(v); }

// The first entry (from 1) whose type is `type`, or kEnd.
std::size_t find_type(const Record& r, std::int32_t type) {
  for (std::size_t i = kFirst; i < kEnd; ++i)
    if (r.event_log[i].type == type) return i;
  return kEnd;
}

}  // namespace

void raise_award(Record& r, std::int32_t kind, std::int32_t a, std::int32_t b, std::int32_t value) {
  auto& log = r.event_log;
  const auto same = [&](std::size_t i) { return log[i].type == kind && log[i].a == a && log[i].b == b; };
  const auto settype = [&](std::size_t i) { log[i].type = low(kind); };

  if (kind == kFreeMarker) {  // kind 16 is the placeholder 13 and 14 later fill: taken only once, refused when an entry of kind 13, 14 or 16 is there
    for (std::size_t i = kFirst; i < kEnd; ++i)
      if (log[i].type == 0x0D || log[i].type == 0x0E || log[i].type == kFreeMarker) return;
  }
  if (static_cast<std::uint32_t>(kind) - 0x0D < 2) {  // 13 and 14: the first free entry, else the entry of the same news with the lower value
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == kFreeMarker) {
        log[i] = EventLogEntry{low(a), low(b), low(value), low(kind)};
        return;
      }
    }
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (same(i)) {
        if (static_cast<std::int32_t>(log[i].c) <= value) return;
        log[i].c = low(value);
        return;
      }
    }
  }
  if (static_cast<std::uint32_t>(kind) - 0x0B < 2) {  // 11 and 12: a 12 becomes the new kind, a 11 is already there
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].a == a) {
        if (log[i].type == 0x0C) {
          settype(i);
          return;
        }
        if (log[i].type == 0x0B) return;
      }
    }
  }
  if (static_cast<std::uint32_t>(kind) - 0x1A < 2) {  // 26 and 27
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == 0x1B) {
        settype(i);
        return;
      }
      if (log[i].type == 0x1A) return;
    }
  }
  if (kind == 0x15) {  // 21: adds to the entry with the same first argument
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == 0x15 && log[i].a == a) {
        log[i].b = static_cast<std::uint8_t>(log[i].b + low(b));
        log[i].c = static_cast<std::uint8_t>(log[i].c + low(value));
        return;
      }
    }
  }
  if (static_cast<std::uint32_t>(kind) - 9 < 2) {  // 9 and 10
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == 0x09) {
        settype(i);
        return;
      }
      if (log[i].type == 0x0A) return;
    }
  }
  if (static_cast<std::uint32_t>(kind) - 0x16 < 2) {  // 22 and 23: the entry of kind 22 takes the new kind and keeps the LARGER first argument
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == 0x16) {
        settype(i);
        if (a <= static_cast<std::int32_t>(log[i].a)) return;
        log[i].a = low(a);
        return;
      }
      if (log[i].type == 0x17) return;
    }
  }
  if (static_cast<std::uint32_t>(kind) - 0x18 < 2) {  // 24 and 25
    for (std::size_t i = kFirst; i < kEnd; ++i) {
      if (log[i].type == 0x19) {
        settype(i);
        return;
      }
      if (log[i].type == 0x18) return;
    }
  }
  if (static_cast<std::uint32_t>(kind) - 0x2E < 2) {  // 46 and 47: the entry of kind 46 takes the new first argument and the new kind
    const std::size_t i = find_type(r, 0x2E);
    if (i != kEnd) {
      log[i].a = low(a);
      settype(i);
      return;
    }
  }

  // The general case: append, the oldest entry dropping out of a full list.
  std::uint32_t count = std::min(r.event_log_count, kLastCount + 1);
  if (count > kLastCount) {
    for (std::size_t i = kFirst; i < kFirst + kLastCount; ++i) log[i] = log[i + 1];
    count = kLastCount;
  }
  log[count + 1] = EventLogEntry{low(a), low(b), low(value), low(kind)};
  r.event_log_count = count + (count != kLastCount ? 1 : 0);
}

void clear_awards(Record& r) {
  for (auto& e : r.event_log) e = EventLogEntry{};
  r.event_log_count = 0;
}

}  // namespace kamata::career

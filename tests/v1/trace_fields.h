#pragma once
// The field comparison the two trace tools share (trace_compare.cpp, trace_lockstep.cpp; K6 M0): which `SimState` fields are compared against a tick trace's
// bytes, which are left out, which lie in the trace's ranges, and the differences between two states over them. Test tool.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "sim/sim_state.h"
#include "state_walk.h"
#include "field_map.h"
#include "thunks/intro_clock_map.h"

namespace kamata::v1::trace {

namespace sim = kamata::sim;

// What the plan's Reversal (K3_PLAN, 2026-11-06) leaves out of the comparison, and the fields that carry the random low nibble of the shown times.
// --keep-stream: the first random stream and the race's time words are compared too. They were left out while the particles' ageing, which draws the stream and decides the digits
// the times take from it, was not in `sim` (K3b B2b, D32 closed that).
inline bool g_keepStream = false;

inline bool excluded(const std::string& label, const std::string& field, bool viewed) {
  if (label.rfind("pad ", 0) == 0) return field == "channelPeak";  // the sound driver asks the pad channel for vibration (0x29CE10, K4)
  if (label == "words") return (!g_keepStream && field == "randomFirst") || field == "frameWord" || field == "trailCounter";
  // The permission is real in a viewed run (the draw selection grants it); the demo's is the replay camera's choice (K6) and is not modelled.
  if (label.rfind("car ", 0) == 0) return (!viewed && field == "particlesAllowed") || field == "sparkWait";
  if (label == "race" && !g_keepStream) {
    for (const char* name : {"lapMilliseconds", "sectionMarks", "sectionSpans", "bestSectionSpans", "bestLapMilliseconds", "sectionStamps", "bestLap", "bestLapSections", "bestLapSectionsBefore",
                             "signTimers", "lapSums", "timeShown", "zoneMilliseconds"})
      if (field.rfind(name, 0) == 0) return true;
  }
  return false;
}

struct Difference {
  std::string where;
  std::string ours, theirs;
  bool flush = false;     // every differing lane is a zero or a denormal on both sides, of one sign: the PS2's unit flushes it, the plain float does not (arithmetic.md 3.6, 3.7, 6.12)
  bool tiny = false;      // every differing lane is a flush or has both values below 1e-30 in magnitude (the class `tiny` is `tiny && !flush`): the cause is not established (arithmetic.md 6.12, register row D1084), not a divergence
  float size = 0;         // the largest difference of a lane, for floats
  bool isFloat = false;   // the field is a float (or a vector of them)
  std::uint32_t bytes = 0;  // how many bytes of the field differ
};

inline std::string valueOf(const std::uint8_t* bytes, const v1::FieldEntry& f) {
  char text[64];
  if (f.bytes >= 4) {
    std::uint32_t word;
    std::memcpy(&word, bytes, 4);
    float value;
    std::memcpy(&value, bytes, 4);
    std::snprintf(text, sizeof text, f.isFloat ? "%.9g (0x%08X)" : "%d (0x%08X)", f.isFloat ? static_cast<double>(value) : static_cast<double>(static_cast<std::int32_t>(word)), word);
  } else {
    std::uint32_t word = 0;
    std::memcpy(&word, bytes, f.bytes);
    std::snprintf(text, sizeof text, "%u", word);
  }
  return text;
}

// Whether two different float lanes are a flush the PS2's unit does and the plain float does not (arithmetic.md 3.3, 3.6, 3.7, 6.12): both exponent fields are zero (each lane is a
// zero or a denormal; a normal float, however small, is never one) and the signs agree (the unit's flush keeps the sign of the product, so a denormal and a zero of the other sign,
// or two denormals of different signs, are a different value, not a flush).
// The bound of the `tiny` class: both values of a lane are smaller than this in magnitude (the threshold of the first version of this comparison, kept only as this class's bound).
constexpr float kTinyBound = 1e-30f;

inline bool flushDifference(float a, float b) {
  std::uint32_t x = 0, y = 0;
  std::memcpy(&x, &a, 4);
  std::memcpy(&y, &b, 4);
  constexpr std::uint32_t kExponent = 0x7F800000u, kSign = 0x80000000u;
  return (x & kExponent) == 0 && (y & kExponent) == 0 && (x & kSign) == (y & kSign);
}

struct Range {
  std::uint32_t address, length;
};

// Whether every byte of [address, address + bytes) is inside a range the trace dumps (the ranges are the trace's: the oracle dumped the bytes some function of the tree wrote in
// the runs that chose them, so a field outside them has no value in the trace and is not compared).
inline bool covered(const std::vector<Range>& ranges, std::uint32_t address, std::uint32_t bytes) {
  for (std::uint32_t at = address; at < address + bytes;) {
    bool inside = false;
    for (const Range& r : ranges)
      if (r.address <= at && at < r.address + r.length) {
        at = r.address + r.length;
        inside = true;
        break;
      }
    if (!inside) return false;
  }
  return true;
}

// The game address of a record's field: the base of the record by its label.
inline bool addressOf(const std::string& label, const v1::FieldEntry& f, std::uint32_t& address) {
  constexpr std::uint32_t kHub = 0x1DBFCE0, kWordsBase = 0x334A80, kPads = 0x368380, kPadStride = 0x90;
  if (label == "race") address = kHub + f.gameOffset;
  else if (label == "words") address = kWordsBase + f.gameOffset;
  else if (label.rfind("car ", 0) == 0) address = 0x1DB2AB0 + 0xEE0 * static_cast<std::uint32_t>(std::stoi(label.substr(4))) + f.gameOffset;
  else if (label == "intro") address = v1::intro::kClock + f.gameOffset;
  else if (label.rfind("pad ", 0) == 0) address = kPads + kPadStride * static_cast<std::uint32_t>(std::stoi(label.substr(4))) + f.gameOffset;
  else return false;
  return true;
}

// The compared fields of `ours` that differ from `theirs`, among those the trace holds the bytes of.
inline std::vector<Difference> differences(const sim::SimState& ours, const sim::SimState& theirs, const std::vector<Range>& ranges, bool viewed, std::size_t& comparedFields) {
  std::vector<Difference> out;
  v1::walkMappedRecords(ours, theirs, theirs, [&](const auto& a, const auto& b, const auto&, const auto& map, const std::string& label, v1::Scope) {
    const bool wanted = label == "race" || label == "words" || label == "intro" || label.rfind("car ", 0) == 0 || label.rfind("pad ", 0) == 0;
    if (!wanted) return;
    const auto* x = reinterpret_cast<const std::uint8_t*>(&a);
    const auto* y = reinterpret_cast<const std::uint8_t*>(&b);
    for (const v1::FieldEntry& f : map) {
      if (f.kind != v1::FieldClass::State || excluded(label, f.name, viewed)) continue;
      std::uint32_t address = 0;
      if (!addressOf(label, f, address) || !covered(ranges, address, f.bytes)) continue;
      ++comparedFields;
      if (std::memcmp(x + f.memberOffset, y + f.memberOffset, f.bytes) == 0) continue;
      // The first lane that differs, for the values.
      std::uint32_t lane = 0;
      while (lane * 4 + 4 <= f.bytes && std::memcmp(x + f.memberOffset + lane * 4, y + f.memberOffset + lane * 4, 4) == 0) ++lane;
      const std::uint32_t at = f.bytes >= 4 ? lane * 4 : 0;
      v1::FieldEntry one = f;
      one.bytes = std::min<std::uint32_t>(f.bytes - at, 4);
      std::string where = label + " " + (f.group != nullptr ? std::string(f.group) + "[" + std::to_string(f.element) + "] " : std::string()) + f.name + (f.bytes > 4 ? "." + std::to_string(lane) : std::string());
      Difference d{where, valueOf(x + f.memberOffset + at, one), valueOf(y + f.memberOffset + at, one)};
      d.isFloat = f.isFloat;
      for (std::uint32_t b = 0; b < f.bytes; ++b) d.bytes += x[f.memberOffset + b] != y[f.memberOffset + b] ? 1u : 0u;
      if (f.isFloat) {
        const auto lane = [](const std::uint8_t* p, std::uint32_t i) {
          float v;
          std::memcpy(&v, p + 4 * i, 4);
          return v;
        };
        d.flush = true;
        d.tiny = true;
        for (std::uint32_t i = 0; i * 4 + 4 <= f.bytes; ++i) {
          const float u = lane(x + f.memberOffset, i), w = lane(y + f.memberOffset, i);
          if (std::memcmp(&u, &w, 4) != 0) {
            const bool flushed = flushDifference(u, w);
            if (!flushed) d.flush = false;
            if (!flushed && !(u > -kTinyBound && u < kTinyBound && w > -kTinyBound && w < kTinyBound)) d.tiny = false;
          }
          const float apart = u > w ? u - w : w - u;
          if (apart == apart && apart > d.size) d.size = apart;
        }
      }
      out.push_back(std::move(d));
    }
  });
  return out;
}


}  // namespace kamata::v1::trace

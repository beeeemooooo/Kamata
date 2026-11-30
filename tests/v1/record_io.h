#pragma once
// The two directions between a record of `src/sim` and the original's block in guest memory, through a field map (field_map.h;
// docs/behaviour/simstate.md 5 and 7). `readRecord` fills the record from the block; `writeChanges` stores into the block the fields that
// differ between the record read and the record after the step (a field the step left as it was is not stored, so the bytes the generated code
// owns stay as they were); `writeRecord` stores every field (the round trip test and the loader). Test tools: they know the layout of guest
// memory.
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <unordered_map>

#include "access_trace.h"
#include "denormal_count.h"
#include "envelope_words.h"
#include "field_map.h"
#include "thunk.h"

namespace kamata::v1 {

namespace record_io_detail {

// The fields are moved as words, then a halfword, then a byte, so that a vector or a matrix is moved a word at a time.
template <class Visit>
void eachPiece(const FieldEntry& field, Visit visit) {
  std::uint32_t done = 0;
  for (; done + 4 <= field.bytes; done += 4) visit(done, 4u);
  if (done + 2 <= field.bytes) {
    visit(done, 2u);
    done += 2;
  }
  if (done < field.bytes) visit(done, 1u);
}

// The census (access_trace.h) sees a field once, as the kind the map gives it, not as the words the load and the store are made of.
class TraceMute {
 public:
  TraceMute() : saved_(g_accessTrace) { g_accessTrace = nullptr; }
  ~TraceMute() { g_accessTrace = saved_; }
  TraceMute(const TraceMute&) = delete;
  TraceMute& operator=(const TraceMute&) = delete;

 private:
  std::unordered_map<std::uint64_t, std::uint64_t>* saved_;
};

inline AccessKind kindOf(const FieldEntry& field) {
  if (field.convert == FieldConvert::EnvelopeWords) return AccessKind::U32;
  if (field.bytes == 64) return AccessKind::Mat4;
  if (field.bytes == 16) return AccessKind::Vec4;
  if (field.bytes == 4) return field.isFloat ? AccessKind::Float : AccessKind::U32;
  return field.bytes == 2 ? AccessKind::U16 : AccessKind::U8;
}

inline std::uint32_t load(Call& call, std::uint32_t address, std::uint32_t bytes) {
  if (bytes == 4) return call.readU32(address);
  if (bytes == 2) return call.readU16(address);
  return call.readU8(address);
}

inline void store(Call& call, std::uint32_t address, std::uint32_t bytes, std::uint32_t value) {
  if (bytes == 4) call.writeU32(address, value);
  else if (bytes == 2) call.writeU16(address, static_cast<std::uint16_t>(value));
  else call.writeU8(address, static_cast<std::uint8_t>(value));
}

// An envelope field: the two words of the game's block, decoded into the member's bytes; and the member's, encoded over the words (the second word's bit 13, which the envelope has no field for, is stored clear).
inline void loadEnvelope(Call& call, std::uint32_t address, std::uint8_t* member) {
  const core::SoundEnvelope envelope = assets::decodeEnvelopeWords(call.readU16(address), call.readU16(address + 2));
  std::memcpy(member, &envelope, sizeof envelope);
}

inline void storeEnvelope(Call& call, std::uint32_t address, const std::uint8_t* member) {
  core::SoundEnvelope envelope;
  std::memcpy(&envelope, member, sizeof envelope);
  const EnvelopeWords words = encodeEnvelopeWords(envelope);
  call.writeU16(address, words.first);
  call.writeU16(address + 2, words.second);
}

template <class Record>
constexpr void requireRecord() {
  static_assert(std::is_trivially_copyable_v<Record> && std::is_standard_layout_v<Record>, "a record is plain values");
}

}  // namespace record_io_detail

// The record at `address` in guest memory, read through the map.
template <class Record, std::size_t N>
Record readRecord(Call& call, std::uint32_t address, const FieldMap<N>& map) {
  record_io_detail::requireRecord<Record>();
  Record record{};
  auto* base = reinterpret_cast<std::uint8_t*>(&record);
  for (const FieldEntry& field : map) {
    traceAccess(call.function(), address + field.gameOffset, record_io_detail::kindOf(field), false);
    const record_io_detail::TraceMute mute;
    if (field.convert == FieldConvert::EnvelopeWords) {
      record_io_detail::loadEnvelope(call, address + field.gameOffset, base + field.memberOffset);
      continue;
    }
    record_io_detail::eachPiece(field, [&](std::uint32_t at, std::uint32_t bytes) {
      const std::uint32_t value = record_io_detail::load(call, address + field.gameOffset + at, bytes);
      std::memcpy(base + field.memberOffset + at, &value, bytes);
    });
  }
  return record;
}

// Every field of the record stored at `address`.
template <class Record, std::size_t N>
void writeRecord(Call& call, std::uint32_t address, const Record& record, const FieldMap<N>& map) {
  record_io_detail::requireRecord<Record>();
  const auto* base = reinterpret_cast<const std::uint8_t*>(&record);
  for (const FieldEntry& field : map) {
    traceAccess(call.function(), address + field.gameOffset, record_io_detail::kindOf(field), true);
    const record_io_detail::TraceMute mute;
    if (field.convert == FieldConvert::EnvelopeWords) {
      record_io_detail::storeEnvelope(call, address + field.gameOffset, base + field.memberOffset);
      continue;
    }
    record_io_detail::eachPiece(field, [&](std::uint32_t at, std::uint32_t bytes) {
      std::uint32_t value = 0;
      std::memcpy(&value, base + field.memberOffset + at, bytes);
      record_io_detail::store(call, address + field.gameOffset + at, bytes, value);
    });
  }
}

// The fields of `after` that differ from `before`, stored at `address`. Counted as the thunks' float stores are: a float field (a Mat4 too)
// whose new word is a denormal raises the count that gives a call its denormal allowance. (Unlike `writeVec4`, an unchanged lane of a changed
// vector is not counted: the oracle's state already holds it.) A field with a changed piece is one write in the census.
template <class Record, std::size_t N>
void writeChanges(Call& call, std::uint32_t address, const Record& before, const Record& after, const FieldMap<N>& map) {
  record_io_detail::requireRecord<Record>();
  const auto* was = reinterpret_cast<const std::uint8_t*>(&before);
  const auto* now = reinterpret_cast<const std::uint8_t*>(&after);
  for (const FieldEntry& field : map) {
    if (std::memcmp(was + field.memberOffset, now + field.memberOffset, field.bytes) == 0) continue;
    traceAccess(call.function(), address + field.gameOffset, record_io_detail::kindOf(field), true);
    const record_io_detail::TraceMute mute;
    if (field.convert == FieldConvert::EnvelopeWords) {
      record_io_detail::storeEnvelope(call, address + field.gameOffset, now + field.memberOffset);
      continue;
    }
    record_io_detail::eachPiece(field, [&](std::uint32_t at, std::uint32_t bytes) {
      if (std::memcmp(was + field.memberOffset + at, now + field.memberOffset + at, bytes) == 0) return;
      std::uint32_t value = 0;
      std::memcpy(&value, now + field.memberOffset + at, bytes);
      if (field.isFloat && bytes == 4) countDenormal(std::bit_cast<float>(value));
      record_io_detail::store(call, address + field.gameOffset + at, bytes, value);
    });
  }
}

}  // namespace kamata::v1

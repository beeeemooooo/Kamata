#pragma once
// A field map: the table that says where each member of a record of `src/sim` sits in the original's block (docs/behaviour/simstate.md 4 and 7).
// An entry is {name, offset in the game's block, offset of the member in the record, bytes, class}. The record holds the fields of its map and
// nothing else, so what the game keeps between them is not state. Nothing here touches guest memory or the runtime: the loader, the thunks and the
// trail all build on this header. Test tools: the only code that knows the game's offsets.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <type_traits>
#include <utility>

#include "assets/sound/sound_envelope.h"
#include "core/sound_envelope.h"
#include "core/vec4.h"

static_assert(std::endian::native == std::endian::little, "the maps move fields of 1 and 2 bytes as the low bytes of a word");

namespace kamata::v1 {

// What a field is to the simulation (simstate.md 2): written and read by the tree (State), written and never read by it, for the renderer and
// the sound (Output), read and never written by the ported code (External: it comes from outside the tree, with the snapshot; it becomes State when
// the function that writes it is ported, and is SimData if nothing ever writes it), or a constant of the loader (Data, which belongs to SimData
// once that exists). The census of thunks cannot tell External from Data; the table says which. Work is a temporary of one car's update (the work record is cleared at its start).
enum class FieldClass : std::uint8_t { State, Output, External, Data, Work };

// How a field's bytes in the game's block become its member: copied as they are (None), or read as the two packed envelope words of a tone and decoded into a `core::SoundEnvelope` (`EnvelopeWords`: K4_PLAN decision 6, the
// record keeps the meaning and the test side keeps the game's words). The words lie side by side from `gameOffset`, the first word first.
enum class FieldConvert : std::uint8_t { None, EnvelopeWords };
inline constexpr std::uint32_t kEnvelopeWordsBytes = 4;
// A member that is converted may be wider than the bytes it comes from: a map's member side may run past the game's block by at most this many bytes.
inline constexpr std::uint32_t kConversionSlack = 16;

struct FieldEntry {
  const char* name;            // the member's path in the record: a stable key for the trail and the loader
  std::uint32_t gameOffset;    // in the game's block
  std::uint32_t memberOffset;  // in the record
  std::uint32_t bytes;
  bool isFloat;                // the lanes are floats: a stored denormal is counted, as the thunks' writeFloat does
  FieldClass kind;
  bool isRef;                  // a word that holds a guest pointer: an index once the loader turns it into one (simstate.md 3.3)
  const char* group = nullptr;  // the member of the parent record this entry is inside ("wheels"), with `element` its index
  std::uint16_t element = 0;
  FieldConvert convert = FieldConvert::None;
};

// How many bytes of the game's block the field covers (`bytes` is the member's).
constexpr std::uint32_t gameBytesOf(const FieldEntry& field) { return field.convert == FieldConvert::EnvelopeWords ? kEnvelopeWordsBytes : field.bytes; }

// The member types a map moves: integers of 1, 2 and 4 bytes, floats, vectors and matrices, and a `std::array` of them (contiguous, moved as one
// field of the array's bytes: the parallel arrays of the spark slot). Anything else (a bool, a sub-record) is mapped by its leaves.
template <class T>
inline constexpr bool kIsFloatField = std::is_same_v<T, float> || std::is_same_v<T, core::Vec4> || std::is_same_v<T, core::Mat4>;
template <class Element, std::size_t N>
inline constexpr bool kIsFloatField<std::array<Element, N>> = kIsFloatField<Element>;
template <class T>
inline constexpr bool kIsLeafField = kIsFloatField<T> || std::is_same_v<T, std::uint8_t> || std::is_same_v<T, std::int8_t> ||
                                     std::is_same_v<T, std::uint16_t> || std::is_same_v<T, std::int16_t> || std::is_same_v<T, std::uint32_t> ||
                                     std::is_same_v<T, std::int32_t>;
template <class Element, std::size_t N>
inline constexpr bool kIsLeafField<std::array<Element, N>> = kIsLeafField<Element>;

template <class Member>
constexpr FieldEntry makeField(const char* name, std::size_t memberOffset, std::uint32_t gameOffset, FieldClass kind, bool isRef = false) {
  static_assert(kIsLeafField<Member>, "a map entry is an integer, a float, a Vec4, a Mat4 or an array of them: map a sub-record by its members");
  return {name, gameOffset, static_cast<std::uint32_t>(memberOffset), static_cast<std::uint32_t>(sizeof(Member)), kIsFloatField<Member>, kind, isRef, nullptr, 0};
}

// A tone's envelope, the member `member` (a `core::SoundEnvelope`), kept in the game's block as two packed words from `gameOffset` (`FieldConvert::EnvelopeWords`).
template <class Member>
constexpr FieldEntry makeEnvelopeField(const char* name, std::size_t memberOffset, std::uint32_t gameOffset, FieldClass kind) {
  static_assert(std::is_same_v<Member, core::SoundEnvelope>, "an envelope entry is a core::SoundEnvelope");
  return {name, gameOffset, static_cast<std::uint32_t>(memberOffset), static_cast<std::uint32_t>(sizeof(Member)), false, kind, false, nullptr, 0, FieldConvert::EnvelopeWords};
}

// One entry of a map: the member `member` (a path, `suspension.travel` for a member of a member) of `Record` sits at `gameOffset` in the
// game's block and is of class `kind` (State, Output, External or Data).
#define KAMATA_FIELD(Record, member, gameOffset, kind)                                                                              \
  ::kamata::v1::makeField<std::remove_cvref_t<decltype(std::declval<Record>().member)>>(#member, offsetof(Record, member), (gameOffset), \
                                                                                      ::kamata::v1::FieldClass::kind)

// The same for a word that holds a guest pointer (a `u32` member).
#define KAMATA_REF(Record, member, gameOffset, kind)                                                                                \
  ::kamata::v1::makeField<std::remove_cvref_t<decltype(std::declval<Record>().member)>>(#member, offsetof(Record, member), (gameOffset), \
                                                                                      ::kamata::v1::FieldClass::kind, true)

// The same for a tone's envelope member (a `core::SoundEnvelope`), whose words are at `gameOffset` and the next two bytes.
#define KAMATA_ENVELOPE(Record, member, gameOffset, kind) \
  ::kamata::v1::makeEnvelopeField<std::remove_cvref_t<decltype(std::declval<Record>().member)>>(#member, offsetof(Record, member), (gameOffset), \
                                                                                              ::kamata::v1::FieldClass::kind)

// A table of entries; `std::to_array<FieldEntry>({...})` gives one whose size is counted.
template <std::size_t N>
using FieldMap = std::array<FieldEntry, N>;

// A map over `count` records of a member of a parent, each `gameStride` bytes apart in the game's block from `gameBase` and `memberStride` apart
// in the parent from `memberBase` (the wheels of a car).
template <std::size_t Count, std::size_t N>
constexpr auto repeatMap(const FieldMap<N>& map, std::uint32_t gameBase, std::uint32_t gameStride, std::size_t memberBase, std::size_t memberStride,
                         const char* group) {
  std::array<FieldEntry, N * Count> out{};
  for (std::size_t i = 0; i < Count; ++i)
    for (std::size_t j = 0; j < N; ++j) {
      FieldEntry e = map[j];
      e.gameOffset = gameBase + static_cast<std::uint32_t>(i) * gameStride + map[j].gameOffset;
      e.memberOffset = static_cast<std::uint32_t>(memberBase + i * memberStride) + map[j].memberOffset;
      e.group = group;
      e.element = static_cast<std::uint16_t>(i);
      out[i * N + j] = e;
    }
  return out;
}

// Several maps one after the other.
template <std::size_t... Ns>
constexpr auto concatMaps(const std::array<FieldEntry, Ns>&... maps) {
  std::array<FieldEntry, (Ns + ...)> out{};
  std::size_t k = 0;
  ((void)[&] {
    for (const FieldEntry& e : maps) out[k++] = e;
  }(), ...);
  return out;
}

// The map is sound: every field lies inside the game's block of `Block` bytes and inside the record of `recordBytes`, no two fields share a
// byte of either, and together they are the whole record (no member left out; only the tail padding of the type, less than its alignment).
// What is wrong with a map, as a number (0: nothing): 1 a field outside the game's block, 2 a field outside the record, 3 two fields share a byte
// of the block, 4 two share a byte of the record, 5 a gap inside the record or a member left out, 6 a field of 4 or more bytes not at a multiple of 4 in the block (or of 2 or more bytes not at a multiple of 2): fields are moved as words, then a halfword. The number is the first problem found; `entry` is where.
struct MapProblem {
  int code;
  std::size_t entry;
};

template <std::uint32_t Block, std::size_t N>
constexpr MapProblem mapProblem(const FieldMap<N>& map, std::uint32_t recordBytes, std::uint32_t alignment = 1) {
  std::array<bool, Block> game{};
  std::array<bool, Block + kConversionSlack> member{};
  std::uint32_t covered = 0, lastEnd = 0;
  std::size_t index = 0;
  for (const FieldEntry& f : map) {
    const std::uint32_t gameBytes = gameBytesOf(f);
    if (f.gameOffset + gameBytes > Block) return {1, index};
    if (f.memberOffset + f.bytes > Block + kConversionSlack || f.memberOffset + f.bytes > recordBytes) return {2, index};
    const bool misplaced = f.convert == FieldConvert::None ? (f.bytes >= 4 && f.gameOffset % 4 != 0) || (f.bytes >= 2 && f.gameOffset % 2 != 0) : f.gameOffset % 2 != 0;  // a conversion reads halfwords
    if (misplaced) return {6, index};
    for (std::uint32_t i = 0; i < gameBytes; ++i) {
      if (game[f.gameOffset + i]) return {3, index};
      game[f.gameOffset + i] = true;
    }
    for (std::uint32_t i = 0; i < f.bytes; ++i) {
      if (member[f.memberOffset + i]) return {4, index};
      member[f.memberOffset + i] = true;
    }
    covered += f.bytes;
    if (f.memberOffset + f.bytes > lastEnd) lastEnd = f.memberOffset + f.bytes;
    ++index;
  }
  // the members are contiguous from the start of the record to `lastEnd`, and only the tail padding of the type (less than its alignment) follows
  if (covered != lastEnd || recordBytes - lastEnd >= alignment) return {5, lastEnd};  // for code 5 `entry` is the byte where the record's members end
  return {0, 0};
}

template <std::uint32_t Block, std::size_t N>
constexpr bool validMap(const FieldMap<N>& map, std::uint32_t recordBytes, std::uint32_t alignment = 1) {
  return mapProblem<Block>(map, recordBytes, alignment).code == 0;
}

// Where the member at `memberOffset` of the record (offsetof), `bytes` long, sits in the game's block, from the map: the adapters that hand a
// field's address to a function of the tree use it instead of a constant. A member the map does not hold, or holds as another size (a
// sub-record asked for by its first leaf), is a compile-time error: use it through KAMATA_GAME_OFFSET, in a constant.
template <std::size_t N>
consteval std::uint32_t gameOffsetOf(const FieldMap<N>& map, std::size_t memberOffset, std::size_t bytes) {
  for (const FieldEntry& f : map)
    if (f.memberOffset == memberOffset && f.bytes == bytes) return f.gameOffset;
  throw "gameOffsetOf: the member is not in the map, or the map holds it as something else";
}

// The place in the game's block of `member` of `Record` according to `map`.
#define KAMATA_GAME_OFFSET(map, Record, member) \
  ::kamata::v1::gameOffsetOf((map), offsetof(Record, member), sizeof(std::declval<Record>().member))

// Whether two ranges of guest memory share a byte (a stage that reads two records at once needs them disjoint: simstate.md 7.5).
constexpr bool rangesOverlap(std::uint32_t firstAt, std::uint32_t firstBytes, std::uint32_t secondAt, std::uint32_t secondBytes) {
  return firstAt < secondAt + secondBytes && secondAt < firstAt + firstBytes;
}

}  // namespace kamata::v1

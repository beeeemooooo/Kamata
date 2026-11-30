#pragma once
// V2 locator (plan 7.3): a per-function hash trail and the comparer that names
// the first divergence. Format: docs/formats/TRAIL.md.
//
// A trail is the ordered list of function entries and exits an update walk
// made. Each entry carries the hash of every state field the function owns at
// that point. Two trails of the same walk are equal. When they are not, the
// first entry that differs names the function, and the first field hash that
// differs names the field.
//
// This is the skeleton: the oracle that writes real trails is a later branch
// (plan 7.2). Synthetic trails test it.
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"

namespace kamata::trail {

enum class EntryKind : std::uint8_t { Enter = 0, Exit = 1 };

struct FieldHash {
  std::uint32_t field;   // id from the field map (plan 7.3: V1's field map)
  std::uint64_t hash;
  friend bool operator==(const FieldHash& a, const FieldHash& b) { return a.field == b.field && a.hash == b.hash; }
};

struct Entry {
  std::uint32_t function = 0;  // guest address of the function (e.g. 0x204c28)
  std::uint32_t tick = 0;      // main-loop iteration
  EntryKind kind = EntryKind::Enter;
  std::vector<FieldHash> fields;  // strictly ascending by field id
};

struct Trail {
  std::vector<Entry> entries;
};

// Names for display. Both are optional; an unnamed id prints as a number.
struct NameMap {
  std::map<std::uint32_t, std::string> fields;
  std::map<std::uint32_t, std::string> functions;
  std::string field(std::uint32_t id) const;
  std::string function(std::uint32_t addr) const;
};

enum class DivergenceKind : std::uint8_t {
  None,     // the trails are equal
  Control,  // the walk differs: another function, kind or tick at the same position
  Data,     // same walk position, a field hash differs (or one side lacks the field)
  Length,   // one trail is a strict prefix of the other
};

struct Divergence {
  DivergenceKind kind = DivergenceKind::None;
  std::size_t index = 0;                  // position of the first differing entry
  std::uint32_t tick = 0;
  std::uint32_t function = 0;             // for Control: the function in trail A (or B when A ended)
  std::uint32_t function_b = 0;           // for Control: the function in trail B
  EntryKind entry_kind = EntryKind::Enter;
  std::uint32_t field = 0;                // for Data
  bool field_in_a = false, field_in_b = false;  // for Data: which side has it
  std::uint64_t hash_a = 0, hash_b = 0;   // for Data
  bool a_continues = false;               // for Length: A is the longer trail
  std::vector<std::uint32_t> path;        // functions entered and not yet exited before `index`
};

// The first divergence of two trails; kind None when equal.
Divergence compare(const Trail& a, const Trail& b);

// One or two lines for a person: function, field, tick and call path.
std::string describe(const Divergence& d, const NameMap& names);

// A hash of the whole trail (FNV-1a over a canonical serialisation), to say
// "equal" cheaply and to label files.
std::uint64_t digest(const Trail& t);

// ---- Bytes ------------------------------------------------------------------
// The file of docs/formats/TRAIL.md as bytes; the files themselves are read and written by the caller.
std::vector<std::uint8_t> encodeTrail(const Trail& t);
// A trail, or what is wrong with the bytes (wrong magic, unknown version, truncation, a kind above 1, field ids that do not ascend).
core::Outcome<Trail> decodeTrail(std::span<const std::uint8_t> bytes);

// Text name map: lines "field <id> <name>" and "function <hex address> <name>"; '#' starts a comment. The outcome names the line of a bad one.
core::Outcome<NameMap> parseNameMap(std::string_view text);

}  // namespace kamata::trail

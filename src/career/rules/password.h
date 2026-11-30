#pragma once
// The Time Attack record's password (rule RL11, found in K8 C2; the game's `0x290750` with `0x2904A8`, `0x290670`, `0x290570`, `0x2905A0`, `0x2905D0`, `0x2906F8`
// and `0x2906C8`). When a Time Attack run sets a record the entry screen (`0x26F6E0`) shows a 12-character code made from a run's fields and two random bits.
// [observed in the export's direct-call graph] no function reads a code back: only `0x26F6E0` calls the coder, and it only shows the result. (`0x2905D0` has
// an unused subtract mode, the key step run in reverse; its only caller never uses it.) Data and indirect references were not searched. The field names are
// from the ranges the coder checks and from its caller: [assumed].
//
// The coder: five 10-bit words are packed from the fields and the random bits; each is xor-ed with 0x357; their sum (mod 1024) is the check value; each word
// then gets a byte of the 11-letter key added, the key starting at (check mod 11); each word becomes two characters of a 32-character alphabet (its
// low 5 bits and the next 5; a word with the key added can pass 10 bits, and the carry is lost in that split), and the check value becomes the last two. The alphabet and the key are tables of the user's executable: the host reads
// them at load and gives them here.
#include <array>
#include <cstdint>

#include "core/outcome.h"

namespace kamata::career {

struct PasswordFields {
  std::uint32_t course_kind = 0;   // 0..13: course + 7 * direction
  std::uint32_t car = 0;           // 0..26 [assumed]: the car's value in the game's car table
  std::uint32_t lap_time = 0;      // below 240,000 (milliseconds [assumed]): the run's best lap
  std::uint32_t total_time = 0;    // below 480,000: the run's total
  std::uint32_t pad_class = 0;     // 0..2: the game derives it from a controller word at the entry screen
};

struct PasswordTables {
  std::array<std::uint8_t, 32> alphabet{};  // the 32 characters a 5-bit group becomes
  std::array<std::uint8_t, 11> key{};       // the 11 bytes added to the words
};

using Password = std::array<std::uint8_t, 12>;  // twelve characters (the game adds a terminating NUL after them)

// Whether every field is inside the range the coder accepts: a caller keeping the game's random sequence asks it before it draws the random bits.
bool password_fields_in_range(const PasswordFields& fields);

// Fails when a field is out of its range (the game then makes no code and answers 1). `random_bits` is the game's library random number: only its low 2 bits are
// used. The game draws it only after the range checks pass, so a caller keeping the game's random sequence draws it only for valid fields.
core::Outcome<Password> encode_password(const PasswordFields& fields, const PasswordTables& tables, std::uint32_t random_bits);

}  // namespace kamata::career

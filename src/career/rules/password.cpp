#include "career/rules/password.h"

namespace kamata::career {
namespace {

constexpr std::uint32_t kXor = 0x357;
constexpr std::uint32_t kWordMask = 0x3FF;

void two_characters(std::uint32_t word, const PasswordTables& t, Password& out, std::size_t at) {
  out[at] = t.alphabet[word & 0x1F];
  out[at + 1] = t.alphabet[(word >> 5) & 0x1F];
}

}  // namespace

bool password_fields_in_range(const PasswordFields& f) {
  return f.total_time < 480000 && f.lap_time < 240000 && f.car <= 0x1A && f.course_kind <= 0x0D && f.pad_class < 3;
}

core::Outcome<Password> encode_password(const PasswordFields& f, const PasswordTables& t, std::uint32_t random_bits) {
  using Result = core::Outcome<Password>;
  if (!password_fields_in_range(f)) return Result::failure("a password field is out of its range");

  std::array<std::uint32_t, 5> w;
  w[0] = f.total_time & 0x3FF;
  w[1] = ((f.total_time >> 10) & 0x1FF) | ((f.course_kind & 1) << 9);
  w[2] = ((f.course_kind & 0xE) >> 1) | ((f.lap_time & 0x7F) << 3);
  w[3] = (f.lap_time >> 7) & 0x3FF;
  w[4] = ((f.lap_time >> 17) & 1) | ((random_bits & 3) << 8) | ((f.pad_class & 3) << 6) | ((f.car & 0x1F) << 1);

  std::uint32_t sum = 0;
  for (auto& v : w) {
    v ^= kXor;
    sum += v;
  }
  const std::uint32_t check = sum & kWordMask;

  std::size_t k = check % t.key.size();
  Password out{};
  for (std::size_t i = 0; i < w.size(); ++i) {
    two_characters(w[i] + t.key[k], t, out, 2 * i);
    k = (k + 1) % t.key.size();
  }
  two_characters(check, t, out, 10);
  return Result::success(out);
}

}  // namespace kamata::career

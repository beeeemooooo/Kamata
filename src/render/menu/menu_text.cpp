#include "render/menu/menu_text.h"

#include <cstddef>
#include <cstdio>
#include <cstring>

#include "core/byte_io.h"

namespace kamata::render::menu {
namespace {

constexpr int kMaxDepth = 8;
constexpr std::uint8_t kFormatRecord = 0x01, kJoinRecord = 0x02;

// A word of the pool of characters (its bytes, little-endian); false when the pool ends first.
bool readU32(const std::vector<char>& pool, std::size_t at, std::uint32_t& out) {
  return core::readLe32({reinterpret_cast<const std::uint8_t*>(pool.data()), pool.size()}, at, out);
}

std::string resolve(std::uint32_t word, const std::vector<char>& pool, const MenuTextLookup& lookup, int depth);

// The format record at `at` (after its kind byte): format word, count, then 's'/'d' and a u32 each.
std::string formatRecord(const std::vector<char>& pool, std::size_t at, const MenuTextLookup& lookup, int depth) {
  std::uint32_t formatWord = 0;
  if (!readU32(pool, at, formatWord) || at + 5 > pool.size()) return {};
  const std::size_t count = static_cast<std::uint8_t>(pool[at + 4]);
  struct Arg {
    bool text;
    std::uint32_t value;
    bool real;   // tag 'f' (K8 R7): the bits of a float, printed as a double
  };
  std::vector<Arg> args;
  std::size_t p = at + 5;
  for (std::size_t i = 0; i < count; ++i, p += 5) {
    std::uint32_t value = 0;
    if (p >= pool.size() || !readU32(pool, p + 1, value)) return {};
    args.push_back({pool[p] == 's', value, pool[p] == 'f'});
  }
  const std::string format = resolve(formatWord, pool, lookup, depth + 1);
  std::string out;
  std::size_t next = 0;
  for (std::size_t i = 0; i < format.size(); ++i) {
    if (format[i] != '%' || i + 1 >= format.size()) {
      out.push_back(format[i]);
      continue;
    }
    std::size_t j = i + 1;
    int width = 0;
    bool zero = false;
    if (format[j] == '0') zero = true, ++j;
    while (j < format.size() && format[j] >= '0' && format[j] <= '9') width = width * 10 + (format[j++] - '0');
    int precision = -1;   // K8 R7: `%3.3f`
    if (j < format.size() && format[j] == '.') {
      precision = 0;
      while (++j < format.size() && format[j] >= '0' && format[j] <= '9') precision = precision * 10 + (format[j] - '0');
    }
    if (j >= format.size()) break;
    const char kind = format[j];
    if (kind == '%') {
      out.push_back('%');
    } else if (kind == 'f' && next < args.size() && args[next].real) {
      float real;
      std::memcpy(&real, &args[next++].value, sizeof real);
      char digits[64];
      std::snprintf(digits, sizeof digits, zero ? "%0*.*f" : "%*.*f", width, precision < 0 ? 6 : precision, static_cast<double>(real));
      out += digits;
    } else if (next < args.size() && (kind == 's' || kind == 'd' || kind == 'c')) {
      const Arg& a = args[next++];
      if (kind == 's') {
        out += resolve(a.value, pool, lookup, depth + 1);
      } else if (kind == 'c') {
        out.push_back(static_cast<char>(a.value));
      } else {
        char digits[16];
        std::snprintf(digits, sizeof digits, zero ? "%0*d" : "%*d", width, static_cast<int>(a.value));
        out += digits;
      }
    }
    i = j;
  }
  return out;
}

std::string resolve(std::uint32_t word, const std::vector<char>& pool, const MenuTextLookup& lookup, int depth) {
  if (depth > kMaxDepth) return {};
  if ((word & 0xC0000000u) != 0x40000000u) return lookup ? lookup(word) : std::string{};
  const std::size_t at = word & 0x3FFFFFFFu;
  if (at >= pool.size()) return {};
  const std::uint8_t kind = static_cast<std::uint8_t>(pool[at]);
  if (kind == kFormatRecord) return formatRecord(pool, at + 1, lookup, depth);
  if (kind == kJoinRecord) {
    if (at + 2 > pool.size()) return {};
    const std::size_t count = static_cast<std::uint8_t>(pool[at + 1]);
    std::string out;
    for (std::size_t i = 0; i < count; ++i) {
      std::uint32_t part = 0;
      if (!readU32(pool, at + 2 + 4 * i, part)) return out;
      out += resolve(part, pool, lookup, depth + 1);
    }
    return out;
  }
  std::size_t end = at;
  while (end < pool.size() && pool[end] != '\0') ++end;   // the pool's own end bounds a string with no terminator
  return std::string(pool.data() + at, end - at);
}

}  // namespace

std::string resolveMenuText(std::uint32_t word, const std::vector<char>& pool, const MenuTextLookup& lookup) { return resolve(word, pool, lookup, 0); }

}  // namespace kamata::render::menu

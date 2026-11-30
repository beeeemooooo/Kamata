#include "assets/code_constants.h"

#include <cstdio>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kLuiOp = 0x0F, kOriOp = 0x0D, kAddiuOp = 0x09, kSpecialOp = 0x00, kDsllFunct = 0x38;
constexpr std::uint32_t kWideSpan = 20;   // the last `ori` of a 64-bit constant, from its `lui`

std::uint32_t opOf(std::uint32_t word) { return word >> 26; }
std::uint32_t rsOf(std::uint32_t word) { return (word >> 21) & 31; }
std::uint32_t rtOf(std::uint32_t word) { return (word >> 16) & 31; }
std::uint32_t rdOf(std::uint32_t word) { return (word >> 11) & 31; }
std::uint32_t shiftOf(std::uint32_t word) { return (word >> 6) & 31; }

std::string hex(std::uint32_t v) {
  char buffer[16];
  std::snprintf(buffer, sizeof buffer, "0x%X", v);
  return buffer;
}

}  // namespace

template <class T>
T CodeConstants::refuse(std::uint32_t address, const char* wanted) {
  if (error_.empty()) error_ = "the word at " + hex(address) + " is not " + wanted;
  return T{};
}

std::int32_t CodeConstants::read(const CodeConstant& at) {
  if (!error_.empty()) return 0;
  const std::uint32_t first = reader_.u32(at.first);
  if (at.second == 0) {
    if (opOf(first) == kAddiuOp) return static_cast<std::int16_t>(first & 0xFFFF);
    if (opOf(first) == kOriOp) return static_cast<std::int32_t>(first & 0xFFFF);
    return refuse<std::int32_t>(at.first, "an `addiu` or `ori`");
  }
  const std::uint32_t second = reader_.u32(at.second);
  const std::uint32_t reg = rtOf(first);
  if (opOf(first) != kLuiOp || opOf(second) != kOriOp || rtOf(second) != reg || rsOf(second) != reg) return refuse<std::int32_t>(at.first, "a `lui` and its `ori`");
  return static_cast<std::int32_t>(((first & 0xFFFF) << 16) | (second & 0xFFFF));
}

std::uint64_t CodeConstants::readWide(const CodeConstant& at) {
  if (!error_.empty()) return 0;
  if (at.second != at.first + kWideSpan) return refuse<std::uint64_t>(at.first, "a 64-bit constant's `lui` 20 bytes before its last `ori`");
  const std::uint32_t lui = reader_.u32(at.first);
  if (opOf(lui) != kLuiOp || rsOf(lui) != 0) return refuse<std::uint64_t>(at.first, "a `lui`");
  const std::uint32_t reg = rtOf(lui);
  // The `lui` puts its 16 bits at bits 16 to 31 (sign-extended to 64: the two shifts of 16 move the extension out of the word's top, so it is left out here).
  std::uint64_t value = std::uint64_t{lui & 0xFFFF} << 16;
  for (std::uint32_t k = 1; k < 6; ++k) {
    const std::uint32_t address = at.first + 4 * k;
    const std::uint32_t word = reader_.u32(address);
    if (k % 2 == 1) {   // ori reg, reg, immediate
      if (opOf(word) != kOriOp || rsOf(word) != reg || rtOf(word) != reg) return refuse<std::uint64_t>(address, "the 64-bit constant's `ori` on its register");
      value |= word & 0xFFFF;
    } else {            // dsll reg, reg, 16
      if (opOf(word) != kSpecialOp || (word & 0x3F) != kDsllFunct || rsOf(word) != 0 || rtOf(word) != reg || rdOf(word) != reg || shiftOf(word) != 16)
        return refuse<std::uint64_t>(address, "the 64-bit constant's `dsll 16` on its register");
      value <<= 16;
    }
  }
  return value;
}

}  // namespace kamata::assets

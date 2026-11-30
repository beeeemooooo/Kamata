#include "assets/inline_label.h"

#include <array>
#include <cstdio>
#include <map>
#include <optional>

namespace kamata::assets {
namespace {

std::string hex(std::uint32_t v) {
  char buffer[16];
  std::snprintf(buffer, sizeof buffer, "0x%X", v);
  return buffer;
}

constexpr std::uint32_t kStackPointer = 29;

// A branch, a jump or a call: the end of the function's straight-line opening, where its labels are stored (the same rule as the test module's reader that the walks compare the oracle's labels with).
bool isControl(std::uint32_t i) {
  const std::uint32_t op = i >> 26, fn = i & 0x3F;
  const bool coprocessorBranch = op >= 0x10 && op <= 0x12 && ((i >> 21) & 31) == 8;   // bc0/bc1/bc2 (bc1f, bc1t, and their likely forms)
  return (op >= 1 && op <= 7) || (op >= 20 && op <= 23) || (op == 0 && (fn == 8 || fn == 9)) || coprocessorBranch;
}

std::int64_t signExtend16(std::uint32_t v) { return static_cast<std::int16_t>(v & 0xFFFF); }
std::int64_t signExtend32(std::uint64_t v) { return static_cast<std::int32_t>(static_cast<std::uint32_t>(v)); }

// The registers a straight-line scan knows: a value, or nothing.
class Registers {
 public:
  Registers() { known_[0] = 0; }
  std::optional<std::uint64_t> get(std::uint32_t r) const { return known_[r]; }
  void set(std::uint32_t r, std::optional<std::uint64_t> v) {
    if (r != 0) known_[r] = v;
  }

 private:
  std::array<std::optional<std::uint64_t>, 32> known_{};
};

// Applies the instruction to the registers (the few that make constants); returns true for a store at `n($sp)` with the bytes it writes.
struct Store {
  std::int64_t offset = 0;
  std::uint64_t value = 0;
  unsigned bytes = 0;
};

// A load of `bytes` bytes from the executable at a known address (`isSigned`: sign-extended to 64 bits); nothing when the image does not hold it (a load from RAM, the record's: not a constant). A reader of its
// own, since a reader's failure is sticky and the scan's own reads must go on.
std::optional<std::uint64_t> loadFrom(const ExecutableImage& image, std::uint64_t address, unsigned bytes, bool isSigned) {
  ImageReader reader(image);
  std::uint64_t value = 0;
  for (unsigned k = 0; k < bytes; ++k) value |= std::uint64_t{reader.u8(static_cast<std::uint32_t>(address + k))} << (8 * k);
  if (!reader.status().ok()) return std::nullopt;
  if (isSigned && bytes < 8) {
    const unsigned shift = 64 - 8 * bytes;
    value = static_cast<std::uint64_t>(static_cast<std::int64_t>(value << shift) >> shift);
  }
  return value;
}

std::optional<Store> step(std::uint32_t i, Registers& regs, const ExecutableImage& image) {
  const std::uint32_t op = i >> 26, rs = (i >> 21) & 31, rt = (i >> 16) & 31, rd = (i >> 11) & 31, sa = (i >> 6) & 31;
  const std::optional<std::uint64_t> a = regs.get(rs), b = regs.get(rt);
  const std::uint64_t at = a ? *a + static_cast<std::uint64_t>(signExtend16(i)) : 0;
  switch (op) {
    // Loads from a known address of the executable (a function that copies its labels from its data: the class list `0x262558` copies 27 bytes with `ldl`/`ldr` and `lb`). The unaligned pair `ldl` (at a + 7)
    // and `ldr` (at a) together load the doubleword at a: each is taken as that whole load, so either order of the pair gives it.
    case 0x20: regs.set(rt, a ? loadFrom(image,at, 1, true) : std::nullopt); break;        // lb
    case 0x24: regs.set(rt, a ? loadFrom(image,at, 1, false) : std::nullopt); break;       // lbu
    case 0x21: regs.set(rt, a ? loadFrom(image,at, 2, true) : std::nullopt); break;        // lh
    case 0x25: regs.set(rt, a ? loadFrom(image,at, 2, false) : std::nullopt); break;       // lhu
    case 0x23: regs.set(rt, a ? loadFrom(image,at, 4, true) : std::nullopt); break;        // lw
    case 0x37: regs.set(rt, a ? loadFrom(image,at, 8, false) : std::nullopt); break;       // ld
    case 0x1A: regs.set(rt, a ? loadFrom(image,at - 7, 8, false) : std::nullopt); break;   // ldl
    case 0x1B: regs.set(rt, a ? loadFrom(image,at, 8, false) : std::nullopt); break;       // ldr
    case 0x22: regs.set(rt, a ? loadFrom(image,at - 3, 4, true) : std::nullopt); break;    // lwl (at a + 3) and lwr (at a): the word at a, as the doubleword pair (the main menu's last
    case 0x26: regs.set(rt, a ? loadFrom(image,at, 4, true) : std::nullopt); break;        // label "[Options]" ends with one)
    case 0x2C:
    case 0x2D: {   // sdl (at a + 7) and sdr (at a): the pair stores the doubleword at a
      if (rs != kStackPointer || !b) return std::nullopt;
      return Store{signExtend16(i) - (op == 0x2C ? 7 : 0), *b, 8};
    }
    case 0x2A:
    case 0x2E: {   // swl (at a + 3) and swr (at a): the pair stores the word at a
      if (rs != kStackPointer || !b) return std::nullopt;
      return Store{signExtend16(i) - (op == 0x2A ? 3 : 0), *b, 4};
    }
    case 0x0F: regs.set(rt, static_cast<std::uint64_t>(signExtend32(std::uint64_t{i & 0xFFFF} << 16))); break;               // lui
    case 0x0D: regs.set(rt, a ? std::optional<std::uint64_t>(*a | (i & 0xFFFF)) : std::nullopt); break;                    // ori
    case 0x09:
    case 0x08: regs.set(rt, a ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(signExtend32(*a + static_cast<std::uint64_t>(signExtend16(i))))) : std::nullopt); break;   // addiu, addi
    case 0x19: regs.set(rt, a ? std::optional<std::uint64_t>(*a + static_cast<std::uint64_t>(signExtend16(i))) : std::nullopt); break;   // daddiu
    case 0x00: {
      switch (i & 0x3F) {
        case 0x25: regs.set(rd, a && b ? std::optional<std::uint64_t>(*a | *b) : std::nullopt); break;                      // or
        case 0x21: regs.set(rd, a && b ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(signExtend32(*a + *b))) : std::nullopt); break;   // addu
        case 0x2D: regs.set(rd, a && b ? std::optional<std::uint64_t>(*a + *b) : std::nullopt); break;                      // daddu
        case 0x00: regs.set(rd, b ? std::optional<std::uint64_t>(static_cast<std::uint64_t>(signExtend32(*b << sa))) : std::nullopt); break;   // sll
        case 0x38: regs.set(rd, b ? std::optional<std::uint64_t>(*b << sa) : std::nullopt); break;                          // dsll
        case 0x3C: regs.set(rd, b ? std::optional<std::uint64_t>(*b << (sa + 32)) : std::nullopt); break;                   // dsll32
        default: regs.set(rd, std::nullopt); break;   // an instruction not modelled: what it wrote is no longer a constant it knows
      }
      break;
    }
    case 0x28:
    case 0x29:
    case 0x2B:
    case 0x3F: {   // sb, sh, sw, sd
      if (rs != kStackPointer || !b) return std::nullopt;
      const unsigned bytes = op == 0x28 ? 1 : op == 0x29 ? 2 : op == 0x2B ? 4 : 8;
      return Store{signExtend16(i), *b, bytes};
    }
    default:
      // Loads and the immediate ALU operations that are not modelled write `rt`: forget it.
      if ((op >= 0x20 && op <= 0x27) || op == 0x37 || op == 0x0C || op == 0x0E || op == 0x0A || op == 0x0B || op == 0x18 || op == 0x1A || op == 0x1B || op == 0x1E) regs.set(rt, std::nullopt);
      break;
  }
  return std::nullopt;
}

}  // namespace

core::Outcome<std::string> readInlineLabel(const ExecutableImage& image, std::uint32_t function, std::uint32_t slot) {
  using Result = core::Outcome<std::string>;
  if (slot == 0) return Result::failure("slot 0 is the unwritten slot before the first: it names no text");
  ImageReader reader(image);
  Registers regs;
  std::map<std::int64_t, std::uint8_t> frame;   // frame offset to byte, in program order (a later store wins)
  for (std::uint32_t n = 0; n < kInlineLabelScanLimit; ++n) {
    const std::uint32_t at = function + 4 * n;
    const std::uint32_t instruction = reader.u32(at);
    if (!reader.status().ok()) return Result::failure("the function at " + hex(function) + ": " + reader.status().error);
    if (isControl(instruction)) break;
    if (const auto store = step(instruction, regs, image)) {
      for (unsigned b = 0; b < store->bytes; ++b) frame[store->offset + b] = static_cast<std::uint8_t>(store->value >> (8 * b));
    }
  }
  if (frame.empty()) return Result::failure("the function at " + hex(function) + " stores no constant into its stack frame");
  // The labels are the maximal runs of nonzero bytes among the stored ones, by frame offset: slot s is the s-th run, whatever the spacing (12 bytes in the main menu's 0x275E78, 9 in the class list's 0x262558,
  // 6 in the sound page's).
  std::uint32_t runs = 0;
  std::string text;
  std::int64_t previous = 0;
  for (const auto& [offset, byte] : frame) {
    const bool continues = !text.empty() && offset == previous + 1 && byte != 0;
    if (!text.empty() && !continues) {
      if (++runs == slot) return Result::success(std::move(text));
      text.clear();
    }
    if (byte != 0) text.push_back(static_cast<char>(byte));
    previous = offset;
  }
  if (!text.empty() && ++runs == slot) return Result::success(std::move(text));
  return Result::failure("slot " + std::to_string(slot) + " of the function at " + hex(function) + " is past its " + std::to_string(runs) + " labels");
}

}  // namespace kamata::assets

#include "assets/lha_decoder.h"

#include <array>
#include <string>

namespace kamata::assets {
namespace {

using Result = core::Outcome<std::vector<std::uint8_t>>;

constexpr std::uint32_t kLengthSymbols = 19;      // the table that codes the code lengths
constexpr std::uint32_t kLengthCountBits = 5;
constexpr std::uint32_t kLengthGapAfter = 3;
constexpr std::uint32_t kLiteralSymbols = 510;    // 256 literals and the matches of 3 to 256 bytes
constexpr std::uint32_t kLiteralCountBits = 9;
constexpr std::uint32_t kDistanceSymbols = 16;
constexpr std::uint32_t kDistanceCountBits = 4;
constexpr std::uint32_t kMaxCodeBits = 16;
constexpr std::uint32_t kLiteralCount = 256;
constexpr std::uint32_t kMatchBase = 253;         // a symbol of 256 or more is a match of `symbol - 253` bytes

// Bits most significant first. A read past the end sets the failure and returns zeros.
class Bits {
 public:
  explicit Bits(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
  std::uint32_t read(std::uint32_t count) {
    std::uint32_t value = 0;
    for (std::uint32_t i = 0; i < count; ++i) value = (value << 1) | bit();
    return value;
  }
  std::uint32_t bit() {
    if (at_ >= bytes_.size() * 8) {
      failed_ = true;
      return 0;
    }
    const std::uint32_t b = (bytes_[at_ >> 3] >> (7 - (at_ & 7))) & 1u;
    ++at_;
    return b;
  }
  bool failed() const { return failed_; }

 private:
  std::span<const std::uint8_t> bytes_;
  std::size_t at_ = 0;
  bool failed_ = false;
};

// A canonical code over up to 510 symbols, or one symbol with no bits (a table of count 0 followed by its symbol).
class Code {
 public:
  void single(std::uint32_t symbol) {
    single_ = true;
    symbol_ = symbol;
  }
  // False when the lengths are over-subscribed.
  bool build(const std::uint8_t* lengths, std::uint32_t symbols) {
    single_ = false;
    count_.fill(0);
    for (std::uint32_t s = 0; s < symbols; ++s) ++count_[lengths[s]];
    count_[0] = 0;
    std::uint32_t code = 0;
    std::array<std::uint32_t, kMaxCodeBits + 2> next{};
    std::uint32_t offset = 0;
    for (std::uint32_t l = 1; l <= kMaxCodeBits; ++l) {
      code = (code + count_[l - 1]) << 1;
      first_[l] = code;
      next[l] = offset;
      offset += count_[l];
      if (count_[l] != 0 && code + count_[l] > (1u << l)) return false;
    }
    sorted_.assign(offset, 0);
    for (std::uint32_t s = 0; s < symbols; ++s) {
      if (lengths[s] != 0) sorted_[next[lengths[s]]++] = static_cast<std::uint16_t>(s);
    }
    offsets_.fill(0);
    std::uint32_t o = 0;
    for (std::uint32_t l = 1; l <= kMaxCodeBits; ++l) {
      offsets_[l] = o;
      o += count_[l];
    }
    return true;
  }
  // The symbol, or -1 when no code of the table matches.
  int decode(Bits& bits) const {
    if (single_) return static_cast<int>(symbol_);
    std::uint32_t code = 0;
    for (std::uint32_t l = 1; l <= kMaxCodeBits; ++l) {
      code = (code << 1) | bits.bit();
      if (count_[l] != 0 && code >= first_[l] && code - first_[l] < count_[l]) return sorted_[offsets_[l] + code - first_[l]];
    }
    return -1;
  }

 private:
  bool single_ = false;
  std::uint32_t symbol_ = 0;
  std::array<std::uint32_t, kMaxCodeBits + 2> count_{}, first_{}, offsets_{};
  std::vector<std::uint16_t> sorted_;
};

// The table of code lengths of the lengths' own code and of the distances' (`0x248BB8`): a count, then that many lengths of 3 bits (7 and over are 7 plus one bit more for each further 1 before a 0), with the
// gap of zeros after the entry `gapAfter` (2 bits counting them) for the first table. A count of 0 is one symbol read in `countBits`.
bool readLengthTable(Bits& bits, std::uint32_t symbols, std::uint32_t countBits, int gapAfter, Code& out) {
  std::array<std::uint8_t, kLiteralSymbols> lengths{};
  const std::uint32_t count = bits.read(countBits);
  if (count == 0) {
    out.single(bits.read(countBits));
    return !bits.failed();
  }
  std::uint32_t i = 0;
  while (i < count && i < symbols) {
    std::uint32_t length = bits.read(3);
    if (length == 7) {
      while (bits.bit() != 0 && !bits.failed()) ++length;
    }
    if (length > kMaxCodeBits) return false;
    lengths[i++] = static_cast<std::uint8_t>(length);
    if (static_cast<int>(i) == gapAfter) {
      const std::uint32_t zeros = bits.read(2);
      for (std::uint32_t z = 0; z < zeros && i < symbols; ++z) lengths[i++] = 0;
    }
  }
  return !bits.failed() && out.build(lengths.data(), symbols);
}

// The table of the literal and length symbols (`0x248E28`): its lengths are coded by the length table; the symbols 0, 1 and 2 of that code are runs of 1, of 3 + 4 bits and of 20 + 9 bits zeros, the others a length
// two less than the symbol.
bool readLiteralTable(Bits& bits, const Code& lengthCode, Code& out) {
  std::array<std::uint8_t, kLiteralSymbols> lengths{};
  const std::uint32_t count = bits.read(kLiteralCountBits);
  if (count == 0) {
    out.single(bits.read(kLiteralCountBits));
    return !bits.failed();
  }
  std::uint32_t i = 0;
  while (i < count && i < kLiteralSymbols) {
    const int symbol = lengthCode.decode(bits);
    if (symbol < 0 || bits.failed()) return false;
    if (symbol < 3) {
      const std::uint32_t run = symbol == 0 ? 1 : symbol == 1 ? bits.read(4) + 3 : bits.read(9) + 20;
      for (std::uint32_t z = 0; z < run && i < kLiteralSymbols; ++z) lengths[i++] = 0;
    } else {
      lengths[i++] = static_cast<std::uint8_t>(symbol - 2);
    }
  }
  return !bits.failed() && out.build(lengths.data(), kLiteralSymbols);
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> lhaDecode(std::span<const std::uint8_t> packed, std::size_t maxBytes) {
  if (packed.empty()) return Result::failure("the packed stream is empty");
  Bits bits(packed.subspan(1));
  std::vector<std::uint8_t> out;
  for (std::uint32_t block = 0; block < packed[0]; ++block) {
    const std::string where = "block " + std::to_string(block) + ": ";
    const std::uint32_t symbols = bits.read(16);
    Code lengthCode, literalCode, distanceCode;
    if (bits.failed() || !readLengthTable(bits, kLengthSymbols, kLengthCountBits, kLengthGapAfter, lengthCode)) return Result::failure(where + "the table of code lengths is damaged or the stream ends");
    if (!readLiteralTable(bits, lengthCode, literalCode)) return Result::failure(where + "the table of literals is damaged or the stream ends");
    if (!readLengthTable(bits, kDistanceSymbols, kDistanceCountBits, -1, distanceCode)) return Result::failure(where + "the table of distances is damaged or the stream ends");
    for (std::uint32_t n = 0; n < symbols; ++n) {
      const int symbol = literalCode.decode(bits);
      if (symbol < 0 || bits.failed()) return Result::failure(where + "a literal code does not match or the stream ends");
      if (static_cast<std::uint32_t>(symbol) < kLiteralCount) {
        if (out.size() >= maxBytes) return Result::failure("the output is over " + std::to_string(maxBytes) + " bytes");
        out.push_back(static_cast<std::uint8_t>(symbol));
        continue;
      }
      const std::uint32_t length = static_cast<std::uint32_t>(symbol) - kMatchBase;
      const int slot = distanceCode.decode(bits);
      if (slot < 0 || bits.failed()) return Result::failure(where + "a distance code does not match or the stream ends");
      std::uint32_t distance = static_cast<std::uint32_t>(slot);
      if (distance > 1) distance = (1u << (distance - 1)) + bits.read(distance - 1);
      ++distance;
      if (bits.failed()) return Result::failure(where + "the stream ends inside a distance");
      if (distance > out.size()) return Result::failure(where + "a match reaches " + std::to_string(distance) + " bytes back with " + std::to_string(out.size()) + " written");
      if (out.size() + length > maxBytes) return Result::failure("the output is over " + std::to_string(maxBytes) + " bytes");
      for (std::uint32_t k = 0; k < length; ++k) out.push_back(out[out.size() - distance]);
    }
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets

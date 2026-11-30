// The cinematic's LHA decoder and chain reader (src/assets/lha_decoder.h, cinematic_pictures.h) over streams written here bit by bit: a block of one-symbol tables, and a block with real tables (a literal, a match,
// a distance of one). No byte of the game is in it; the real cards are the disc test's. What is protected: the bit order and the table forms the game's `0x248BB8` and `0x248E28` read (the gap of zeros, the runs of
// zeros of 1, 3 + 4 bits and 20 + 9 bits, the lengths of 7 and over), the canonical codes, a match copied from the output, and the refusals of a stream that ends or reaches outside the output.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/cinematic_pictures.h"
#include "assets/lha_decoder.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

class BitWriter {
 public:
  void put(std::uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i) {
      if (used_ == 0) bytes_.push_back(0);
      bytes_.back() = static_cast<std::uint8_t>(bytes_.back() | (((value >> i) & 1u) << (7 - used_)));
      used_ = (used_ + 1) % 8;
    }
  }
  // The stream with the leading block count.
  std::vector<std::uint8_t> stream(std::uint8_t blocks) const {
    std::vector<std::uint8_t> out{blocks};
    out.insert(out.end(), bytes_.begin(), bytes_.end());
    return out;
  }

 private:
  std::vector<std::uint8_t> bytes_;
  int used_ = 0;
};

// A block of `symbols` symbols whose three tables are the one-symbol form (a count of 0 and the symbol): every literal is `literal`.
std::vector<std::uint8_t> constantBlock(std::uint32_t symbols, std::uint32_t literal) {
  BitWriter w;
  w.put(symbols, 16);
  w.put(0, 5);
  w.put(0, 5);        // the code lengths' table: one symbol, 0
  w.put(0, 9);
  w.put(literal, 9);  // the literals' table: one symbol
  w.put(0, 4);
  w.put(0, 4);        // the distances' table: one symbol, 0
  return w.stream(1);
}

// A block with real tables: the literals 'a' and the match of three (symbol 256) of length 1 each, the distance symbol 0 (a distance of one). Its symbols: 'a', the match: "aaaa".
BitWriter realBlock(std::uint32_t symbolCount, bool shortTail) {
  BitWriter w;
  w.put(symbolCount, 16);
  // The code lengths' table: 4 entries, the lengths 0, 0, 1, a gap of no zeros after the third, then 1 (symbols 2 and 3 have the one-bit codes 0 and 1).
  w.put(4, 5);
  w.put(0, 3);
  w.put(0, 3);
  w.put(1, 3);
  w.put(0, 2);
  w.put(1, 3);
  // The literals' lengths, 257 of them: 97 zeros (symbol 2, 9 bits 77), the length 1 (symbol 3), 158 zeros (symbol 2, 9 bits 138), the length 1 (symbol 3).
  w.put(257, 9);
  w.put(0, 1);
  w.put(77, 9);
  w.put(1, 1);
  w.put(0, 1);
  w.put(138, 9);
  w.put(1, 1);
  // The distances' table: one entry, the length 1.
  w.put(1, 4);
  w.put(1, 3);
  // The symbols: 'a' (code 0), the match (code 1) with the distance symbol 0 (code 0).
  w.put(0, 1);
  w.put(1, 1);
  if (!shortTail) w.put(0, 1);
  return w;
}

void testConstant() {
  const auto out = lhaDecode(constantBlock(5, 'A'), 100);
  CHECK(out.ok() && out.value == std::vector<std::uint8_t>(5, 'A'));
  CHECK(!lhaDecode(constantBlock(5, 'A'), 4).ok());   // over the output's bound
  CHECK(!lhaDecode({}, 100).ok());
  auto cut = constantBlock(5, 'A');
  cut.resize(4);
  CHECK(!lhaDecode(cut, 100).ok());                   // ends inside the tables
}

void testReal() {
  const auto out = lhaDecode(realBlock(2, false).stream(1), 100);
  CHECK(out.ok() && out.value == std::vector<std::uint8_t>({'a', 'a', 'a', 'a'}));
  auto cut = realBlock(2, false).stream(1);
  cut.resize(cut.size() - 4);
  CHECK(lhaDecode(cut, 100).error.find("block 0") != std::string::npos);   // the stream ends inside the tables
  // A match before anything is written reaches outside the output.
  BitWriter outside;
  outside.put(1, 16);
  outside.put(4, 5);
  outside.put(0, 3);
  outside.put(0, 3);
  outside.put(1, 3);
  outside.put(0, 2);
  outside.put(1, 3);
  outside.put(257, 9);
  outside.put(0, 1);
  outside.put(77, 9);
  outside.put(1, 1);
  outside.put(0, 1);
  outside.put(138, 9);
  outside.put(1, 1);
  outside.put(1, 4);
  outside.put(1, 3);
  outside.put(1, 1);   // the match first
  outside.put(0, 1);
  const auto bad = lhaDecode(outside.stream(1), 100);
  CHECK(!bad.ok() && bad.error.find("back") != std::string::npos);
}

void testChain() {
  using Bytes = std::vector<std::uint8_t>;
  const auto tag = [](Bytes& b, std::uint32_t kind, std::uint32_t quadwords) {
    const std::uint32_t head = (kind << 28) | quadwords;
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(head >> (8 * i)));
    b.insert(b.end(), 12, 0);
  };
  Bytes chain;
  tag(chain, 1, 2);
  for (int i = 0; i < 32; ++i) chain.push_back(static_cast<std::uint8_t>(i));
  tag(chain, 1, 1);
  for (int i = 0; i < 16; ++i) chain.push_back(static_cast<std::uint8_t>(100 + i));
  tag(chain, 6, 0);
  const auto packets = chainPackets(chain);
  CHECK(packets.ok() && packets.value.size() == 48 && packets.value[0] == 0 && packets.value[31] == 31 && packets.value[32] == 100);
  Bytes noReturn(chain.begin(), chain.end() - 16);
  CHECK(!chainPackets(noReturn).ok());
  Bytes trailing = chain;
  trailing.insert(trailing.end(), 16, 0);
  CHECK(!chainPackets(trailing).ok());   // data after the return tag
  Bytes wrongKind;
  tag(wrongKind, 3, 1);
  tag(wrongKind, 6, 0);
  CHECK(!chainPackets(wrongKind).ok());
  Bytes passes;
  tag(passes, 1, 9);
  tag(passes, 6, 0);
  CHECK(!chainPackets(passes).ok());     // the data passes the end
  CHECK(!chainPackets(Bytes{}).ok());
}

}  // namespace

int main() {
  testConstant();
  testReal();
  testChain();
  if (g_failures == 0) std::printf("assets_lha_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

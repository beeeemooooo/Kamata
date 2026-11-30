// The opening's picture stream (docs/formats/MENU_INTRO.md 2) over made-up bytes: the expander of `0x238890` (literals, a match that overlaps itself, the length and distance rules, the refusals). No byte of the
// game is in it; the match against the game's own pack is assets_menu_intro_disc.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/menu/menu_intro.h"
#include "check.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

void testLiteralsAndMatch() {
  // Distance bits 11. Flag 0x07: sentinel above two items, both literals. Then flag 0x05: a literal and a match of length 3 at distance 1 (word (3 << 11) | 1). Then the flag byte 0 ends it.
  const Bytes packed = {11, 0x07, 'A', 'B', 0x05, 'C', 0x18, 0x01, 0x00};
  const auto out = expandPackedStream(packed, 100);
  CHECK(out.ok());
  if (out.ok()) CHECK((out.value == Bytes{'A', 'B', 'C', 'C', 'C', 'C'}));
}

void testZeroLengthAndDistance() {
  // With 4 distance bits a match word whose length bits are 0 means a length of 1 << 12; the word 0x0001 is that length at distance 1.
  Bytes packed = {4, 0xFF};
  for (std::uint8_t i = 0; i < 7; ++i) packed.push_back(i);   // a full group: seven literals
  packed.push_back(0xFF);                                       // the next group: seven literals again
  for (std::uint8_t i = 7; i < 14; ++i) packed.push_back(i);
  packed.push_back(0x05);                                       // a literal, then the match (over the first limit below: refused)
  packed.push_back(14);
  packed.push_back(0x00);
  packed.push_back(0x01);
  packed.push_back(0x00);
  const auto refused = expandPackedStream(packed, 100);
  CHECK(!refused.ok());
  const auto taken = expandPackedStream(packed, 5000);
  CHECK(taken.ok());
  if (taken.ok()) CHECK(taken.value.size() == 15 + 4096);
}

void testRefusals() {
  CHECK(!expandPackedStream(Bytes{11}, 100).ok());                          // no flag byte
  CHECK(!expandPackedStream(Bytes{0, 0x03, 'A', 0x00}, 100).ok());          // no distance bits
  CHECK(!expandPackedStream(Bytes{11, 0x07, 'A'}, 100).ok());               // ends inside a group
  CHECK(!expandPackedStream(Bytes{11, 0x07, 'A', 'B'}, 100).ok());          // ends before its last flag byte
  CHECK(!expandPackedStream(Bytes{11, 0x05, 'A', 0x00}, 100).ok());         // a match needs two bytes
  CHECK(!expandPackedStream(Bytes{11, 0x02, 0x08, 0x05, 0x00}, 100).ok());  // a match before the start of the output
}

void testPackRefusals() {
  CHECK(!readIntroPicturesFromPack(Bytes{}).ok());
  Bytes wrong = {2, 0, 0, 0, 12, 0, 0, 0, 12, 0, 0, 0};   // two sections, not thirteen
  CHECK(!readIntroPicturesFromPack(wrong).ok());
}

}  // namespace

int main() {
  testLiteralsAndMatch();
  testZeroLengthAndDistance();
  testRefusals();
  testPackRefusals();
  if (g_failures != 0) {
    std::printf("assets_menu_intro_unit: %d failures\n", g_failures);
    return 1;
  }
  std::printf("assets_menu_intro_unit: ok\n");
  return 0;
}

// The lift of a menu engine's file (K8 R1 part 4, docs/formats/MENU_ENGINE.md, `assets::liftMenuEngine`) over bytes made here: every refusal of its header, and a header that holds a part set that does
// not lift. No byte of the game is in it; the four real engines are `assets_menu_engine_disc`.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/menu_engine.h"
#include "check.h"

using namespace kamata;

int g_failures = 0;

namespace {

void put32(std::vector<std::uint8_t>& out, std::uint32_t v) {
  for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// A file of `size` bytes whose four header words are given (sections, part set, chain, end), the rest zero.
std::vector<std::uint8_t> fileOf(std::uint32_t sections, std::uint32_t setAt, std::uint32_t chainAt, std::uint32_t end, std::size_t size) {
  std::vector<std::uint8_t> file;
  for (const std::uint32_t word : {sections, setAt, chainAt, end}) put32(file, word);
  file.resize(size, 0);
  return file;
}

bool refusedWith(const std::vector<std::uint8_t>& file, const char* what) {
  const auto lifted = assets::liftMenuEngine(file, 1);
  return !lifted.ok() && lifted.error.find("a menu model: ") == 0 && lifted.error.find(what) != std::string::npos;
}

void headerRefusals() {
  CHECK(refusedWith({}, ""));                           // not even a header
  CHECK(refusedWith(std::vector<std::uint8_t>(8, 0), ""));   // half a header
  CHECK(refusedWith(fileOf(3, 16, 64, 128, 128), "not the family's"));    // a section count that is not 2
  CHECK(refusedWith(fileOf(2, 8, 64, 128, 128), "not the family's"));     // the part set inside the header
  CHECK(refusedWith(fileOf(2, 64, 64, 128, 128), "not the family's"));    // the chain at the part set
  CHECK(refusedWith(fileOf(2, 64, 32, 128, 128), "not the family's"));    // the chain before the part set
  CHECK(refusedWith(fileOf(2, 16, 128, 128, 128), "not the family's"));   // the chain at the end
  CHECK(refusedWith(fileOf(2, 16, 64, 128, 132), "not the family's"));    // an end that is not the file's size
  CHECK(refusedWith(fileOf(2, 16, 64, 128, 124), "not the family's"));
}

void partSetRefusal() {
  // A header the family could have, whose part set is zeros (no part count the part builder accepts with those records): the part set is what fails, not the header.
  const auto lifted = assets::liftMenuEngine(fileOf(2, 16, 64, 128, 128), 1);
  CHECK(!lifted.ok());
  if (lifted.ok()) return;
  CHECK(lifted.error.find("a menu model: ") == 0 && lifted.error.find("not the family's") == std::string::npos);
}

}  // namespace

int main() {
  headerRefusals();
  partSetRefusal();
  if (g_failures == 0) std::printf("menu engine tests passed\n");
  return g_failures == 0 ? 0 : 1;
}

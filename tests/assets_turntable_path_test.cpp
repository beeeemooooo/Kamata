// Playtest 4: the turntable path reader over made-up bytes (assets/turntable_path.h, docs/formats/TURNTABLE_PATH.md), no disc: two shots with their keys, the lamp table after them, the two frame rules, and the
// refusals (a count of 0 or below, a file shorter than its shots, a lamp table past the file's end).
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "assets/turntable_path.h"
#include "check.h"

int g_failures = 0;

namespace {

using namespace kamata;

void putWord(std::vector<std::uint8_t>& bytes, std::size_t at, std::uint32_t word) { std::memcpy(bytes.data() + at, &word, 4); }
void putReal(std::vector<std::uint8_t>& bytes, std::size_t at, float value) { std::memcpy(bytes.data() + at, &value, 4); }

// Two shots (lengths 150 and 120, steps 60 and 120), shot 0's first `from` vector (1, 2, 3, 4) and scalar 30, shot 1's last `to` vector's z 9 and scalar 40; then the lamp table: two events, start bytes 1, 0, 2.
std::vector<std::uint8_t> sample(bool lamps) {
  std::vector<std::uint8_t> bytes(2 * 0xF0 + (lamps ? 4 + 2 * 4 : 0), 0);
  putWord(bytes, 0, 150);
  putWord(bytes, 4, 60);
  putWord(bytes, 8, 2);
  for (int i = 0; i < 4; ++i) putReal(bytes, 0x10 + 4 * i, static_cast<float>(i + 1));
  putReal(bytes, 0x70, 30.0f);
  putWord(bytes, 0xF0, 120);
  putWord(bytes, 0xF4, 120);
  putReal(bytes, 0xF0 + 0x80 + 5 * 16 + 8, 9.0f);
  putReal(bytes, 0xF0 + 0xE0, 40.0f);
  if (lamps) {
    const std::size_t table = 2 * 0xF0;
    bytes[table] = 2;
    bytes[table + 1] = 1;
    bytes[table + 3] = 2;
    putWord(bytes, table + 4, 510u | (1u << 16) | (1u << 24));
    putWord(bytes, table + 8, 735u | (0u << 16) | (3u << 24));
  }
  return bytes;
}

}  // namespace

int main() {
  const auto car = assets::parseTurntablePath(sample(true), true);
  CHECK(car.ok());
  if (car.ok()) {
    const assets::TurntablePath& p = car.value;
    CHECK(p.shots.size() == 2 && p.shots[0].length == 150 && p.shots[0].step == 60 && p.shots[1].length == 120);
    CHECK(p.shots[0].from.vectors[0].x == 1.0f && p.shots[0].from.vectors[0].w == 4.0f && p.shots[0].from.scalar == 30.0f);
    CHECK(p.shots[1].to.vectors[5].z == 9.0f && p.shots[1].to.scalar == 40.0f);
    CHECK(p.lampStart[0] == 1 && p.lampStart[1] == 0 && p.lampStart[2] == 2);
    CHECK(p.lampEvents.size() == 2 && p.lampEvents[0].frame == 510 && p.lampEvents[0].field == 1 && p.lampEvents[0].value == 1 && p.lampEvents[1].frame == 735 && p.lampEvents[1].value == 3);
    CHECK(assets::turntableCarFrames(p) == 180 && assets::turntableEngineFrames(p) == 270);   // the steps' sum, the lengths' sum
  }
  const auto engine = assets::parseTurntablePath(sample(false), false);
  CHECK(engine.ok() && engine.value.lampEvents.empty());
  // Refusals.
  std::vector<std::uint8_t> zero = sample(false);
  putWord(zero, 8, 0);
  CHECK(!assets::parseTurntablePath(zero, false).ok());
  std::vector<std::uint8_t> negative = sample(false);
  putWord(negative, 8, 0xFFFFFFFFu);
  CHECK(!assets::parseTurntablePath(negative, false).ok());
  std::vector<std::uint8_t> shortened = sample(false);
  shortened.resize(0xF0 + 0x40);   // the second shot cut
  CHECK(!assets::parseTurntablePath(shortened, false).ok());
  CHECK(!assets::parseTurntablePath(sample(false), true).ok());   // a car's lamp table read past the end of an engine's file
  CHECK(!assets::parseTurntablePath(std::vector<std::uint8_t>(4, 0), false).ok());   // no count at all
  if (g_failures == 0) std::printf("turntable path unit tests passed\n");
  return g_failures == 0 ? 0 : 1;
}

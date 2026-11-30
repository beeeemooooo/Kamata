// The engine table reader (src/assets/sound/engine_table.h, docs/formats/SOUND_BANK.md 4b) over a made-up section: a header and two groups of 16 records, every field read from where the
// format puts it, and every refusal. No byte of the game: the real tables are what the survey in the format page counts.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "assets/sound/engine_table.h"
#include "check.h"

using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

constexpr std::size_t kHeader = 16, kRecord = 0x84, kRecords = 32;

void put16(Bytes& out, std::size_t at, std::uint16_t value) {
  out[at] = static_cast<std::uint8_t>(value);
  out[at + 1] = static_cast<std::uint8_t>(value >> 8);
}
void put32(Bytes& out, std::size_t at, std::uint32_t value) {
  put16(out, at, static_cast<std::uint16_t>(value));
  put16(out, at + 2, static_cast<std::uint16_t>(value >> 16));
}

// A section whose record n has its fields set from n, so that a field read from the wrong place shows.
Bytes makeSection() {
  Bytes out(kHeader + kRecords * kRecord, 0);
  put32(out, 0, 49);
  put32(out, 4, 16);
  for (std::size_t n = 0; n < kRecords; ++n) {
    const std::size_t at = kHeader + n * kRecord;
    put32(out, at, n == 31 ? 0xFFFFFFFFu : static_cast<std::uint32_t>(n));
    put32(out, at + 4, static_cast<std::uint32_t>(60 + n));
    put16(out, at + 8, 48);
    put16(out, at + 10, 3072);
    for (std::size_t i = 0; i < 14; ++i) out[at + 12 + i] = static_cast<std::uint8_t>(0xA0 + i);
    for (std::size_t i = 0; i < 12; ++i) {
      put16(out, at + 0x1A + 2 * i, static_cast<std::uint16_t>(100 * i + n));
      put16(out, at + 0x32 + 2 * i, static_cast<std::uint16_t>(i + 1));
      put16(out, at + 0x4A + 2 * i, static_cast<std::uint16_t>(200 * i + n));
      put16(out, at + 0x62 + 2 * i, static_cast<std::uint16_t>(0x10000 - 1 - i));  // negative values
    }
    put16(out, at + 0x7A, 0xFFFF);
  }
  return out;
}

void readsEveryField() {
  const Bytes section = makeSection();
  const auto table = readEngineTable(section);
  CHECK(table.ok());
  if (!table.ok()) return;
  CHECK(table.value.identifier == 49 && table.value.recordsPerGroup == 16 && table.value.records.size() == kRecords);
  const EngineRecord& r = table.value.records[5];
  CHECK(r.slot == 5 && r.sampleWord == 65 && r.pitchNote == 48 && r.pitchSpan == 3072);
  CHECK(r.followsSpeed == static_cast<std::int16_t>(0xA1A0) && r.startChance == static_cast<std::int16_t>(0xA3A2) && r.width == static_cast<std::int16_t>(0xA5A4));
  CHECK(r.lowAt == static_cast<std::int16_t>(0xA7A6) && r.highAt == static_cast<std::int16_t>(0xA9A8) && r.mixWeight == 0xABAA && r.fadeWeight == 0xADAC);
  CHECK(r.pitch.revs[0] == 5 && r.pitch.revs[11] == 1105 && r.pitch.values[0] == 1 && r.pitch.values[11] == 12);
  CHECK(r.volume.revs[0] == 5 && r.volume.revs[11] == 2205 && r.volume.values[0] == -1 && r.volume.values[11] == -12);
  CHECK(r.lastWord == -1);
  CHECK(table.value.records[31].slot == -1);  // the second group's last record
  CHECK(table.value.records[16].pitch.revs[1] == 116);  // the first of the second group
}

void refuses() {
  Bytes section = makeSection();
  CHECK(!readEngineTable(std::span<const std::uint8_t>(section).first(kHeader + 16 * kRecord - 1)).ok());  // a group cut short
  CHECK(!readEngineTable(std::span<const std::uint8_t>(section).first(kHeader)).ok());                      // no record
  CHECK(!readEngineTable(std::span<const std::uint8_t>(section).first(7)).ok());                            // not even a header
  Bytes group = section;
  put32(group, 4, 8);
  CHECK(!readEngineTable(group).ok());
  Bytes reserved = section;
  put32(reserved, 8, 1);
  CHECK(!readEngineTable(reserved).ok());
  Bytes padded = section;
  padded[kHeader + 3 * kRecord + 0x7C] = 1;
  CHECK(!readEngineTable(padded).ok());
}

}  // namespace

int main() {
  readsEveryField();
  refuses();
  if (g_failures == 0) std::printf("engine table: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

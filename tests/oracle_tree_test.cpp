// The oracle's tree snapshot reader (docs/formats/ORACLE_TREE.md). Synthetic files only: the real ones come from the
// oracle build and are not in this repository.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/byte_io.h"
#include "core/hash.h"
#include "oracle_import/oracle_tree.h"

using namespace kamata::core;
using namespace kamata::oracle_import;

int g_failures = 0;

namespace {

constexpr std::uint32_t kRam = 0x2000000u, kScratch = 0x4000u;

void seal(ByteWriter& w) { w.u64(fnv1a64(w.bytes().data(), w.bytes().size())); }

void header(ByteWriter& w, std::uint32_t version = 2, std::uint32_t ram = kRam, std::uint32_t scratch = kScratch) {
  w.raw(std::vector<std::uint8_t>{'K', 'O', 'T', 'R'});
  w.u32(version);
  w.u32(ram);
  w.u32(scratch);
}

void delta(ByteWriter& w, std::uint32_t offset, const std::vector<std::uint8_t>& bytes) {
  w.u32(1);
  w.u32(offset);
  w.u32(static_cast<std::uint32_t>(bytes.size()));
  w.raw(bytes);
}

void emptyDelta(ByteWriter& w) { w.u32(0); }

// An entry that writes `ram_bytes` at `ram_offset` and carries a register image whose bytes count up.
void entry(ByteWriter& w, std::uint32_t tick, std::uint32_t ram_offset, const std::vector<std::uint8_t>& ram_bytes) {
  w.u32(0);
  w.u32(tick);
  w.u32(77);
  std::vector<std::uint8_t> registers(kTreeRegisterImageBytes);
  for (std::size_t i = 0; i < registers.size(); ++i) registers[i] = static_cast<std::uint8_t>(i);
  w.raw(registers);
  delta(w, ram_offset, ram_bytes);
  emptyDelta(w);
}

void exitRecord(ByteWriter& w, std::uint32_t tick, std::uint32_t ram_offset, const std::vector<std::uint8_t>& ram_bytes,
                std::uint32_t events) {
  w.u32(1);
  w.u32(tick);
  w.u32(0);
  delta(w, ram_offset, ram_bytes);
  emptyDelta(w);
  w.u32(events);
  for (std::uint32_t i = 0; i < events; ++i) {
    w.u32(2 + i);
    w.u64(0x1000u + i);
    w.u32(1);
  }
}

std::vector<std::uint8_t> twoCalls() {
  ByteWriter w;
  header(w);
  entry(w, 5, 100, {1, 2, 3, 4});
  exitRecord(w, 5, 102, {9, 9}, 2);
  entry(w, 6, 0, {7});
  exitRecord(w, 6, 100, {5}, 0);
  seal(w);
  return w.release();
}

void testReadsRecordsAndKeepsRunningImages() {
  const auto file = twoCalls();
  auto opened = TreeReader::open(file);
  CHECK(opened.ok());
  TreeReader r = std::move(opened.value);
  TreeRecord rec;

  CHECK(r.next(rec) && rec.kind == TreeRecordKind::Entry && rec.tick == 5 && rec.counter == 77);
  CHECK(rec.registers.size() == kTreeRegisterImageBytes && rec.registers[300] == static_cast<std::uint8_t>(300));
  CHECK(r.ram()[100] == 1 && r.ram()[103] == 4 && r.ram().size() == kRam && r.scratchpad().size() == kScratch);

  CHECK(r.next(rec) && rec.kind == TreeRecordKind::Exit && rec.events.size() == 2);
  CHECK(rec.events[1].rule == 3 && rec.events[1].site == 0x1001u && rec.events[1].lanes == 1);
  CHECK(r.ram()[100] == 1 && r.ram()[102] == 9 && r.ram()[103] == 9);  // a delta is written over the previous bytes

  CHECK(r.next(rec) && rec.kind == TreeRecordKind::Entry && r.ram()[0] == 7 && r.ram()[102] == 9);
  CHECK(r.next(rec) && rec.kind == TreeRecordKind::Exit && rec.events.empty() && r.ram()[100] == 5);
  CHECK(!r.next(rec) && r.ok());  // the end is not a failure
}

void testRefusals() {
  auto good = twoCalls();
  CHECK(!TreeReader::open(std::vector<std::uint8_t>(10)).ok());  // too short

  auto damaged = good;
  damaged[200] ^= 1;
  CHECK(!TreeReader::open(damaged).ok());  // the trailer hash notices

  auto truncated = good;
  truncated.resize(truncated.size() - 9);
  CHECK(!TreeReader::open(truncated).ok());

  const auto sealed = [](ByteWriter w) {
    seal(w);
    return w.release();
  };
  {
    ByteWriter w;
    header(w, 1);
    CHECK(!TreeReader::open(sealed(std::move(w))).ok());  // version 1: exits at the first return, refused
  }
  {
    ByteWriter w;
    header(w, 1, kRam / 2);
    CHECK(!TreeReader::open(sealed(std::move(w))).ok());  // not the sizes the format fixes
  }
  {
    ByteWriter w;
    w.raw(std::vector<std::uint8_t>{'X', 'O', 'T', 'R'});
    w.u32(2);
    w.u32(kRam);
    w.u32(kScratch);
    CHECK(!TreeReader::open(sealed(std::move(w))).ok());  // magic
  }
  {
    ByteWriter w;  // a delta whose run leaves the image
    header(w);
    entry(w, 1, kRam - 2, {1, 2, 3, 4});
    const auto bytes = sealed(std::move(w));  // the reader views these bytes: they must outlive it
    auto opened = TreeReader::open(bytes);
    CHECK(opened.ok());
    TreeRecord rec;
    CHECK(!opened.value.next(rec) && !opened.value.ok());
  }
  {
    ByteWriter w;  // a record cut short inside the register image
    header(w);
    w.u32(0);
    w.u32(1);
    w.u32(2);
    w.raw(std::vector<std::uint8_t>(10));
    const auto bytes = sealed(std::move(w));  // the reader views these bytes: they must outlive it
    auto opened = TreeReader::open(bytes);
    CHECK(opened.ok());
    TreeRecord rec;
    CHECK(!opened.value.next(rec) && !opened.value.ok());
  }
}

}  // namespace

int main() {
  testReadsRecordsAndKeepsRunningImages();
  testRefusals();
  std::printf(g_failures ? "%d check(s) failed\n" : "oracle tree tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}

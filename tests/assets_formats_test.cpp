// The formats of the assets layer that need no disc: the compression of R5.ALL, the table, the release table, paths and the
// split by fixed index. Every stream here is made by the test (assets_test_support.h); no byte of the game is in it.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/path.h"
#include "assets/r5_compression.h"
#include "assets/r5_table.h"
#include "assets/release.h"
#include "assets_test_support.h"
#include "check.h"
#include "core/byte_io.h"
#include "core/fixed_split.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::assets::test;

int g_failures = 0;

namespace {

std::vector<std::uint8_t> bytesOf(const std::string& text) { return {text.begin(), text.end()}; }

// A header and a stream that the test writes by hand.
std::vector<std::uint8_t> stored(unsigned distanceBits, unsigned flagBytes, std::uint32_t unpacked, const std::vector<std::uint8_t>& stream) {
  core::ByteWriter w;
  w.u8(static_cast<std::uint8_t>(distanceBits));
  w.u8(static_cast<std::uint8_t>(flagBytes));
  w.u32(unpacked);
  w.u32(static_cast<std::uint32_t>(stream.size()));
  w.raw(stream);
  return w.release();
}

bool fails(const core::Outcome<std::vector<std::uint8_t>>& r, const char* wanted) {
  if (r.ok()) return false;
  if (r.error.find(wanted) == std::string::npos) std::printf("  error was: %s\n", r.error.c_str());
  return r.error.find(wanted) != std::string::npos;
}

}  // namespace

// An overlapping reference copies byte by byte: "AB" then four bytes from two back is ABABAB.
static void test_overlapping_reference() {
  const auto out = unpackR5(stored(4, 1, 6, {0x03, 'A', 'B', 0x00, 0x42}), 6);
  CHECK(out.ok() && out.value == bytesOf("ABABAB"));
}

// A length field of zero means the longest length of the width, and a distance field of zero the longest distance.
static void test_zero_fields_mean_the_longest() {
  const auto lengths = unpackR5(stored(12, 1, 17, {0x01, 'Z', 0x00, 0x01}), 17);  // one 'Z', then 16 from one back
  CHECK(lengths.ok() && lengths.value == std::vector<std::uint8_t>(17, 'Z'));

  std::vector<std::uint8_t> stream = {0xFF, 0xFF, 0x00, 0x00};  // 16 literals in the low bits of 4 flag bytes: the 17th item is a reference
  std::vector<std::uint8_t> expected;
  for (int i = 0; i < 16; ++i) {
    stream.push_back(static_cast<std::uint8_t>('a' + i));
    expected.push_back(static_cast<std::uint8_t>('a' + i));
  }
  stream.push_back(0x00);  // reference: length 3, distance field 0 = 1 << 4 = 16
  stream.push_back(0x30);
  expected.insert(expected.end(), {'a', 'b', 'c'});
  const auto distances = unpackR5(stored(4, 4, 19, stream), 19);
  CHECK(distances.ok() && distances.value == expected);
}

// What the encoder of the test packs, the decoder gives back, for every distance width and flag size the format allows.
static void test_round_trip_every_width() {
  std::vector<std::uint8_t> data;
  std::uint32_t state = 12345;
  for (int i = 0; i < 3000; ++i) {
    state = state * 1664525u + 1013904223u;
    data.push_back(static_cast<std::uint8_t>((state >> 24) % 5 == 0 ? (state >> 16) & 0xFF : 'x' + (i / 7) % 3));  // runs, repeats and noise
  }
  for (unsigned bits = 1; bits <= 15; ++bits) {
    for (unsigned flagBytes : {1u, 2u, 4u, 8u}) {
      const auto packed = packR5(data, bits, flagBytes);
      const auto out = unpackR5(packed, static_cast<std::uint32_t>(data.size()));
      CHECK(out.ok() && out.value == data);
    }
  }
}

static void test_every_refusal() {
  const std::vector<std::uint8_t> good = {0x03, 'A', 'B', 0x00, 0x42};
  CHECK(fails(unpackR5(std::vector<std::uint8_t>(9, 0), 1), "10-byte header"));
  CHECK(fails(unpackR5(stored(0, 1, 6, good), 6), "distance bits"));
  CHECK(fails(unpackR5(stored(16, 1, 6, good), 6), "distance bits"));
  CHECK(fails(unpackR5(stored(4, 0, 6, good), 6), "flag bytes"));
  CHECK(fails(unpackR5(stored(4, 9, 6, good), 6), "flag bytes"));
  CHECK(fails(unpackR5(stored(4, 1, 6, good), 7), "the table"));  // the table says another size than the header

  auto wrongPacked = stored(4, 1, 6, good);
  wrongPacked.push_back(0);  // a byte stored that the header's packed size does not cover
  CHECK(fails(unpackR5(wrongPacked, 6), "packed size"));

  CHECK(fails(unpackR5(stored(4, 1, 6, {0x03, 'A', 'B', 0x00, 0x43}), 6), "reaches 3 bytes back"));  // distance 3 with two bytes written
  CHECK(fails(unpackR5(stored(4, 1, 5, good), 5), "passes the end"));                               // the reference runs past the output
  CHECK(fails(unpackR5(stored(4, 1, 6, {0x03, 'A', 'B', 0x00}), 6), "inside a reference"));
  CHECK(fails(unpackR5(stored(4, 1, 6, {0x03, 'A'}), 6), "literal byte"));
  CHECK(fails(unpackR5(stored(4, 2, 6, {0x03}), 6), "flags"));
  CHECK(fails(unpackR5(stored(4, 1, 2, {0x03, 'A', 'B', 'C'}), 2), "unused"));  // the output is done with a packed byte left over
}

static void test_a_stream_may_be_empty_when_the_entry_is() {
  const auto out = unpackR5(stored(4, 1, 0, {}), 0);
  CHECK(out.ok() && out.value.empty());
}

static std::vector<std::uint8_t> tableBytes(const std::vector<std::vector<std::uint32_t>>& rows) {
  core::ByteWriter w;
  for (const auto& row : rows) {
    for (std::uint32_t v : row) w.u32(v);
  }
  return w.release();
}

static void test_table_parse_and_refusals() {
  // Two entries (one stored, one compressed) and the marker.
  const auto good = tableBytes({{10, 2, 3000, 3000}, {12, 1, 100, 400}, {13, 0, 0, 0}});
  const auto table = parseR5Table(good, 2);
  CHECK(table.ok() && table.value.entries.size() == 2 && table.value.endSector == 13);
  CHECK(table.ok() && !table.value.entries[0].compressed() && table.value.entries[1].compressed());

  CHECK(!parseR5Table(good, 3).ok());  // fewer bytes than the count needs
  CHECK(parseR5Table(tableBytes({{10, 2, 3000, 3000}, {13, 1, 100, 400}, {14, 0, 0, 0}}), 2).error.find("entry 1 starts at sector 13") != std::string::npos);
  CHECK(parseR5Table(tableBytes({{10, 2, 5000, 5000}, {12, 0, 0, 0}}), 1).error.find("entry 0 stores 5000 bytes in 2 sectors") != std::string::npos);
  CHECK(parseR5Table(tableBytes({{10, 1, 4, 400}, {11, 0, 0, 0}}), 1).error.find("compressed and stores only 4") != std::string::npos);
  CHECK(parseR5Table(tableBytes({{10, 1, 100, 100}, {12, 0, 0, 0}}), 1).error.find("the end marker starts at sector 12") != std::string::npos);
  CHECK(parseR5Table(tableBytes({{10, 1, 100, 100}, {11, 1, 0, 0}}), 1).error.find("end marker is not") != std::string::npos);
}

static void test_boot_executable_and_release() {
  const std::string cnf = "BOOT2 = cdrom0:\\SLUS_200.02;1\r\nVER = 1.10\r\nVMODE = NTSC\r";  // as the disc has it: no final line feed
  CHECK(parseBootExecutable(cnf).ok() && parseBootExecutable(cnf).value == "SLUS_200.02");
  CHECK(parseBootExecutable("boot2=cdrom0:/SCES_500.00;1\n").value == "SCES_500.00");
  CHECK(!parseBootExecutable("VER = 1.10\n").ok());
  CHECK(!parseBootExecutable("BOOT2 = cdrom0:\\;1\n").ok());

  const auto us = identifyRelease(cnf);
  CHECK(us.ok() && us.value->archive == "R5.ALL" && us.value->archiveEntryCount == 1135 && us.value->archiveTableOffset == 0x10D258);
  const auto unknown = identifyRelease("BOOT2 = cdrom0:\\SCES_500.00;1\n");
  CHECK(!unknown.ok() && unknown.error.find("SCES_500.00") != std::string::npos);
  CHECK(!knownReleases().empty());
  // The streams' channel counts: four in entries 2 and 4, two in the others.
  CHECK(us.ok() && us.value->sound.streamChannels(0) == 2 && us.value->sound.streamChannels(2) == 4 && us.value->sound.streamChannels(3) == 2 && us.value->sound.streamChannels(4) == 4);
}

static void test_paths() {
  CHECK(splitPath("").ok() && splitPath("").value.empty());
  CHECK(splitPath("/").ok() && splitPath("/").value.empty());
  CHECK(splitPath("R5.ALL").value == std::vector<std::string>{"R5.ALL"});
  CHECK(splitPath("/a\\b/c").value == (std::vector<std::string>{"a", "b", "c"}));
  CHECK(!splitPath("a/b/").ok());  // a trailing separator leaves an empty component
  CHECK(!splitPath("a//b").ok());
  CHECK(!splitPath("a/../b").ok());
  CHECK(!splitPath("./a").ok());
  CHECK(!splitPath("C:/windows").ok());
  CHECK(foldCase("R5.ALL;1") == "r5.all;1");
  CHECK(joinPath({"a", "b"}) == "a/b" && joinPath({}).empty());
}

// True when the blocks tile 0..count in order, with no gap and no overlap.
static bool tiles(const std::vector<core::IndexRange>& blocks, std::size_t count) {
  std::size_t next = 0;
  for (const auto& b : blocks) {
    if (b.begin != next || b.end < b.begin) return false;
    next = b.end;
  }
  return next == count;
}

static void test_split_by_fixed_index() {
  // Items of equal weight are cut into blocks that tile them and differ in size by at most one.
  for (std::size_t count : {0u, 1u, 7u, 1135u}) {
    for (std::size_t parts : {1u, 2u, 3u, 8u, 13u}) {
      const auto blocks = core::splitByWeight(std::vector<std::uint64_t>(count, 1), parts);
      std::size_t smallest = count, largest = 0;
      for (const auto& b : blocks) {
        smallest = std::min(smallest, b.end - b.begin);
        largest = std::max(largest, b.end - b.begin);
      }
      CHECK(blocks.size() == parts && tiles(blocks, count) && largest - smallest <= 1);
    }
  }
  // Blocks by weight tile the items, and one heavy item does not drag its neighbours with it.
  const std::vector<std::uint64_t> weights = {1000, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1000, 1, 1, 1, 1000};
  for (std::size_t parts : {1u, 2u, 3u, 4u, 8u}) CHECK(tiles(core::splitByWeight(weights, parts), weights.size()));
  const auto three = core::splitByWeight(weights, 3);
  CHECK(three[0].end == 5 && three[1].end == 11 && three[2].end == 15);  // 1004 | 1005 | 1003: each block holds one heavy item
  CHECK(tiles(core::splitByWeight(std::vector<std::uint64_t>(5, 0), 3), 5));  // no weight at all: still a valid cut
  CHECK(tiles(core::splitByWeight({}, 3), 0));
  CHECK(core::splitByWeight(weights, 0).empty());
  core::runBlocks({}, [](std::size_t, core::IndexRange) { CHECK(false); });  // no blocks, no work
  CHECK(core::partsFor(0, 8) == 1 && core::partsFor(3, 8) == 3 && core::partsFor(100, 8) == 8);

  // The same slots come out whatever the thread count: each part writes its own, the sum is taken in index order.
  std::vector<std::uint64_t> reference;
  for (unsigned threads : {1u, 2u, 3u, 8u, 64u}) {
    std::vector<std::uint64_t> slots(1135);
    core::runBlocks(core::splitByWeight(std::vector<std::uint64_t>(slots.size(), 1), core::partsFor(slots.size(), threads)), [&](std::size_t, core::IndexRange range) {
      for (std::size_t i = range.begin; i < range.end; ++i) slots[i] = i * 2654435761u + 7;
    });
    if (reference.empty()) reference = slots;
    CHECK(slots == reference);
  }
}

int main() {
  test_overlapping_reference();
  test_zero_fields_mean_the_longest();
  test_round_trip_every_width();
  test_every_refusal();
  test_a_stream_may_be_empty_when_the_entry_is();
  test_table_parse_and_refusals();
  test_boot_executable_and_release();
  test_paths();
  test_split_by_fixed_index();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("assets formats: all checks passed\n");
  return 0;
}

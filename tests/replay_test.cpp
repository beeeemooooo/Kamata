// The replay file (docs/formats/REPLAY.md): the layout is fixed byte for byte,
// a wrong or damaged file is refused with a reason, and a recorded run says
// when this build cannot reproduce it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "check.h"
#include "core/byte_io.h"
#include "core/hash.h"
#include "core/maths_fingerprint.h"
#include "core/replay.h"
#include "core/replay_compat.h"

using namespace kamata::core;

int g_failures = 0;

// Byte offsets of the fixed header (REPLAY.md, section 2).
constexpr std::size_t kVersionAt = 4;
constexpr std::size_t kPortCountAt = 48;
constexpr std::size_t kRecordSizeAt = 49;
constexpr std::size_t kTickRecordSizeAt = 51;
constexpr std::size_t kTickCountAt = 52;
constexpr std::size_t kBuildIdAt = 56;

static Replay sample() {
  Replay r;
  r.header.seed = 0x0102030405060708ull;
  r.header.maths_hash = 0x1111111111111111ull;
  r.header.disc_fingerprint = 0x2222222222222222ull;
  r.header.elf_fingerprint = 0;
  r.header.settings_hash = 0x4444444444444444ull;
  r.header.port_count = 2;
  r.header.record_size = 3;
  r.header.tick_record_size = 1;
  r.header.build_id = "abc";
  r.header.gpu_name = "GPU";
  r.header.driver_name = "";
  r.header.race_start = {0xAA, 0xBB};
  r.header.controls = {0xCC};
  r.inputs = {0x0A, 1, 2, 3, 4, 5, 6, 0x0B, 7, 8, 9, 10, 11, 12};  // two ticks: a 1-byte tick record, then two 3-byte port records
  return r;
}

// Replace the checksum, so a test can change a field and still get past it.
static std::vector<std::uint8_t> reseal(std::vector<std::uint8_t> bytes) {
  bytes.resize(bytes.size() - 8);
  const std::uint64_t sum = fnv1a64(bytes.data(), bytes.size());
  for (int i = 0; i < 8; ++i) bytes.push_back(static_cast<std::uint8_t>(sum >> (8 * i)));
  return bytes;
}

// A file written by hand with any header values, including ones the encoder refuses.
static std::vector<std::uint8_t> handMade(std::uint8_t ports, std::uint16_t recordSize, std::uint32_t ticks,
                                          const std::string& buildId, std::span<const std::uint8_t> inputs) {
  ByteWriter w;
  w.raw(std::vector<std::uint8_t>{'K', 'R', 'P', 'L'});
  w.u32(3);
  for (int i = 0; i < 5; ++i) w.u64(0);
  w.u8(ports);
  w.u16(recordSize);
  w.u8(0);
  w.u32(ticks);
  w.string16(buildId);
  w.string16("");
  w.string16("");
  w.u16(0);
  w.u16(0);
  w.raw(inputs);
  w.u64(0);
  return reseal(w.release());
}

static bool decodeFails(const std::vector<std::uint8_t>& bytes, const char* reasonFragment) {
  const auto out = decodeReplay(bytes);
  if (out.ok() || out.error.find(reasonFragment) == std::string::npos) {
    std::printf("  decode of %zu bytes gave: %s\n", bytes.size(), out.ok() ? "success" : out.error.c_str());
    return false;
  }
  return true;
}

// The file as the format document lays it out; a change to the layout must change this and the document.
static void test_layout_is_fixed() {
  const auto out = encodeReplay(sample());
  CHECK(out.ok());
  const std::vector<std::uint8_t> head = {
      'K', 'R', 'P', 'L',                              // magic
      3, 0, 0, 0,                                      // version
      8, 7, 6, 5, 4, 3, 2, 1,                          // seed
      0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11,  // maths_hash
      0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22, 0x22,  // disc_fingerprint
      0, 0, 0, 0, 0, 0, 0, 0,                          // elf_fingerprint
      0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44, 0x44,  // settings_hash
      2,                                               // port_count
      3, 0,                                            // record_size
      1,                                               // tick_record_size
      2, 0, 0, 0,                                      // tick_count
      3, 0, 'a', 'b', 'c',                             // build_id
      3, 0, 'G', 'P', 'U',                             // gpu_name
      0, 0,                                            // driver_name
      2, 0, 0xAA, 0xBB,                                // race_start
      1, 0, 0xCC,                                      // controls
      0x0A, 1, 2, 3, 4, 5, 6, 0x0B, 7, 8, 9, 10, 11, 12};  // inputs: per tick the tick's byte, then the ports
  CHECK(out.value.size() == head.size() + 8);
  CHECK(std::equal(head.begin(), head.end(), out.value.begin()));
  const std::uint64_t sum = fnv1a64(head.data(), head.size());
  for (int i = 0; i < 8; ++i) CHECK(out.value[head.size() + i] == static_cast<std::uint8_t>(sum >> (8 * i)));
  CHECK(out.value[kPortCountAt] == 2 && out.value[kBuildIdAt] == 3);  // the offsets this file's tests rely on
}

static void test_round_trip() {
  const Replay in = sample();
  const auto bytes = encodeReplay(in);
  CHECK(bytes.ok());
  const auto out = decodeReplay(bytes.value);
  CHECK(out.ok());
  const ReplayHeader& h = out.value.header;
  CHECK(h.seed == in.header.seed && h.maths_hash == in.header.maths_hash);
  CHECK(h.disc_fingerprint == in.header.disc_fingerprint && h.elf_fingerprint == 0);
  CHECK(h.settings_hash == in.header.settings_hash);
  CHECK(h.port_count == 2 && h.record_size == 3 && h.tick_record_size == 1);
  CHECK(h.build_id == "abc" && h.gpu_name == "GPU" && h.driver_name.empty());
  CHECK(h.race_start == in.header.race_start && h.controls == in.header.controls);
  CHECK(out.value.inputs == in.inputs);
  CHECK(out.value.tickCount() == 2);
  CHECK(out.value.record(1, 0)[0] == 7 && out.value.record(1, 1)[2] == 12);
  CHECK(out.value.tickRecord(0)[0] == 0x0A && out.value.tickRecord(1)[0] == 0x0B && out.value.tickBytes() == 7);

  Replay empty = sample();
  empty.inputs.clear();
  const auto none = decodeReplay(encodeReplay(empty).value);
  CHECK(none.ok() && none.value.tickCount() == 0);
}

static void test_encode_refuses_bad_input() {
  Replay r = sample();
  r.header.port_count = 0;
  CHECK(!encodeReplay(r).ok());
  r = sample();
  r.header.record_size = 0;
  CHECK(!encodeReplay(r).ok());
  r = sample();
  r.inputs.pop_back();  // not a whole number of ticks
  CHECK(!encodeReplay(r).ok());
  r = sample();
  r.header.gpu_name = std::string(257, 'x');
  const auto refused = encodeReplay(r);
  CHECK(!refused.ok() && refused.error.find("gpu_name is 257 bytes") != std::string::npos);
  r.header.gpu_name = std::string(256, 'x');
  CHECK(encodeReplay(r).ok());
  r = sample();
  r.header.race_start.assign(kReplayMaxBlobBytes + 1, 1);
  CHECK(!encodeReplay(r).ok());
  r.header.race_start.assign(kReplayMaxBlobBytes, 1);
  CHECK(encodeReplay(r).ok());
  r.header.controls.assign(kReplayMaxBlobBytes + 1, 1);
  CHECK(!encodeReplay(r).ok());
}

// The refusals of REPLAY.md section 3, one by one. A file damaged anywhere is stopped by the checksum, so
// each of these carries a correct checksum and must be refused for its own reason.
static void test_decode_refuses_bad_files() {
  const auto good = encodeReplay(sample()).value;

  CHECK(decodeFails({}, "too short"));
  auto wrongMagic = good;
  wrongMagic[0] = 'X';
  CHECK(decodeFails(wrongMagic, "wrong magic"));

  auto newer = good;
  newer[kVersionAt] = 6;   // version 5 is the extra chase camera's (PR 616): the next one is refused
  CHECK(decodeFails(reseal(newer), "version 6 is not supported"));
  auto four = good;
  four[kVersionAt] = 4;   // version 4 is the volume steps' (the same layout): read, and its header says so
  const auto readFour = decodeReplay(reseal(four));
  CHECK(readFour.ok() && readFour.value.header.version == 4);
  auto previous = good;
  previous[kVersionAt] = 2;   // version 2 had no tick record and a shorter start block: refused, not read as 3
  CHECK(decodeFails(reseal(previous), "version 2 is not supported (this build reads versions 3, 4 and 5)"));
  auto older = good;
  older[kVersionAt] = 1;
  CHECK(decodeFails(reseal(older), "version 1 is not supported"));

  // Every shorter prefix and every single-byte change is refused.
  for (std::size_t n = 0; n < good.size(); ++n) {
    CHECK(!decodeReplay(std::span<const std::uint8_t>(good).first(n)).ok());
  }
  for (std::size_t i = 0; i < good.size(); ++i) {
    auto damaged = good;
    damaged[i] ^= 0x10;
    CHECK(!decodeReplay(damaged).ok());
  }
  auto longer = good;
  longer.push_back(0);
  CHECK(!decodeReplay(longer).ok());

  // A header cut short: magic, version, then a few fields and a valid checksum.
  auto cut = std::vector<std::uint8_t>(good.begin(), good.begin() + 20);
  cut.resize(cut.size() + 8);
  CHECK(decodeFails(reseal(cut), "header is truncated"));

  auto noPorts = good;
  noPorts[kPortCountAt] = 0;
  CHECK(decodeFails(reseal(noPorts), "port_count is 0"));
  auto noRecords = good;
  noRecords[kRecordSizeAt] = 0;
  noRecords[kRecordSizeAt + 1] = 0;
  CHECK(decodeFails(reseal(noRecords), "record_size is 0"));

  auto fewerTicks = good;
  fewerTicks[kTickCountAt] = 1;  // the inputs still hold two
  CHECK(decodeFails(reseal(fewerTicks), "promises 1 ticks"));
  auto moreTicks = good;
  moreTicks[kTickCountAt] = 9;
  CHECK(decodeFails(reseal(moreTicks), "promises 9 ticks"));

  // A block over the limit and a block that runs past the file, each with a correct checksum: handMade's two empty blocks are the last bytes of the header (u16 sizes).
  {
    ByteWriter w;
    w.raw(std::vector<std::uint8_t>{'K', 'R', 'P', 'L'});
    w.u32(3);
    for (int i = 0; i < 5; ++i) w.u64(0);
    w.u8(2);
    w.u16(3);
    w.u8(0);
    w.u32(0);
    w.string16("");
    w.string16("");
    w.string16("");
    w.u16(static_cast<std::uint16_t>(kReplayMaxBlobBytes + 1));
    w.raw(std::vector<std::uint8_t>(kReplayMaxBlobBytes + 1, 0));
    w.u16(0);
    w.u64(0);
    CHECK(decodeFails(reseal(w.release()), "race_start is 4097 bytes"));
    ByteWriter v;
    v.raw(std::vector<std::uint8_t>{'K', 'R', 'P', 'L'});
    v.u32(3);
    for (int i = 0; i < 5; ++i) v.u64(0);
    v.u8(2);
    v.u16(3);
    v.u8(0);
    v.u32(0);
    v.string16("");
    v.string16("");
    v.string16("");
    v.u16(200);  // a block of 200 bytes, and nothing follows
    v.u64(0);
    CHECK(decodeFails(reseal(v.release()), "header is truncated"));
  }

  const std::vector<std::uint8_t> twoTicks = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  CHECK(decodeReplay(handMade(2, 3, 2, "abc", twoTicks)).ok());
  CHECK(decodeFails(handMade(2, 3, 0xFFFFFFFFu, "abc", twoTicks), "promises 4294967295 ticks"));
  CHECK(decodeFails(handMade(2, 3, 2, std::string(257, 'x'), twoTicks), "build_id is 257 bytes"));
  CHECK(decodeReplay(handMade(2, 3, 2, std::string(256, 'x'), twoTicks)).ok());
}

static void test_mismatches() {
  ReplayHeader recorded = sample().header;
  RunIdentity now{recorded.maths_hash, recorded.disc_fingerprint, 0xdeadbeef};
  CHECK(replayMismatches(recorded, now).empty());  // elf fingerprint was not recorded: not compared

  now.maths_hash ^= 1;
  now.disc_fingerprint = 0;
  recorded.elf_fingerprint = 0xdeadbeef;
  const auto reasons = replayMismatches(recorded, now);
  CHECK(reasons.size() == 2);
  CHECK(reasons.size() == 2 && reasons[0].find("maths layer") == 0 && reasons[1].find("disc tables") == 0);

  recorded = sample().header;
  recorded.seed ^= 1;  // inputs of the run, not properties of the machine
  recorded.gpu_name = "another GPU";
  CHECK(replayMismatches(recorded, {recorded.maths_hash, recorded.disc_fingerprint, 0}).empty());
}

// `replay_test --emit <dir>` writes the files the kamatatool CLI test reads:
// one recorded by this build, one by a build with another maths layer, one damaged.
static bool emit(const std::string& dir) {
  const auto write = [&](const char* name, const std::vector<std::uint8_t>& bytes) {
    std::ofstream out(dir + "/" + name, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    return static_cast<bool>(out);
  };
  Replay mine = sample();
  mine.header.maths_hash = mathsFingerprint();
  const Replay other = sample();
  auto damaged = encodeReplay(mine).value;
  damaged[60] ^= 0x10;
  return write("mine.krpl", encodeReplay(mine).value) && write("other.krpl", encodeReplay(other).value) &&
         write("damaged.krpl", damaged);
}

int main(int argc, char** argv) {
  if (argc == 3 && std::string(argv[1]) == "--emit") return emit(argv[2]) ? 0 : 1;
  test_layout_is_fixed();
  test_round_trip();
  test_encode_refuses_bad_input();
  test_decode_refuses_bad_files();
  test_mismatches();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all checks passed\n");
  return 0;
}

// The byte writer and reader (src/core/byte_io.h): little-endian fields, and a
// reader that fails once and stays failed instead of reading past the end.
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "core/byte_io.h"

using namespace kamata::core;

int g_failures = 0;

static void test_fields_round_trip() {
  ByteWriter w;
  w.u8(0xAB);
  w.u16(0x1234);
  w.u32(0x89ABCDEF);
  w.u64(0x0123456789ABCDEFull);
  w.string16("hi");
  const std::vector<std::uint8_t> expected = {0xAB, 0x34, 0x12, 0xEF, 0xCD, 0xAB, 0x89, 0xEF, 0xCD, 0xAB,
                                              0x89, 0x67, 0x45, 0x23, 0x01, 2,    0,    'h',  'i'};
  CHECK(w.bytes() == expected);
  CHECK(w.ok());

  ByteReader r(w.bytes());
  CHECK(r.u8() == 0xAB && r.u16() == 0x1234 && r.u32() == 0x89ABCDEFu && r.u64() == 0x0123456789ABCDEFull);
  CHECK(r.string16() == "hi" && r.ok() && r.remaining() == 0);
}

static void test_reader_fails_once_and_stays_failed() {
  const std::vector<std::uint8_t> bytes = {1, 2, 3};
  ByteReader r(bytes);
  CHECK(r.raw(2).size() == 2 && r.ok() && r.remaining() == 1);
  CHECK(r.raw(2).empty() && !r.ok());  // overrun: nothing returned, flag down
  CHECK(r.u8() == 0 && !r.ok());       // a byte was left, but the reader stays failed
  CHECK(r.u32() == 0 && !r.ok());

  // A string whose length promises more than the buffer holds.
  const std::vector<std::uint8_t> shortString = {5, 0, 'a', 'b'};
  ByteReader s(shortString);
  CHECK(s.string16().empty() && !s.ok());
}

static void test_writer_refuses_a_string_that_does_not_fit() {
  ByteWriter w;
  w.string16(std::string(0xFFFF, 'x'));
  CHECK(w.ok() && w.bytes().size() == 2 + 0xFFFF);
  ByteWriter tooLong;
  tooLong.string16(std::string(0x10000, 'x'));
  CHECK(!tooLong.ok() && tooLong.bytes().empty());
}

static void test_little_endian_words_of_a_buffer() {
  const std::vector<std::uint8_t> bytes = {0x78, 0x56, 0x34, 0x12, 0xF0, 0xDE, 0xBC, 0x9A, 0x01};
  CHECK(readLe32(bytes, 0) == 0x12345678u);
  CHECK(readLe32(bytes, 4) == 0x9ABCDEF0u);
  CHECK(readLe64(bytes, 0) == 0x9ABCDEF012345678ull);
  std::uint32_t word = 0;
  CHECK(readLe32(bytes, 5, word) && word == 0x01'9ABCDEu);   // the last four bytes of the nine
  CHECK(!readLe32(bytes, 6, word) && !readLe32(bytes, 100, word));   // past the end, and far past it: no word
}

int main() {
  test_little_endian_words_of_a_buffer();
  test_fields_round_trip();
  test_reader_fails_once_and_stays_failed();
  test_writer_refuses_a_string_that_does_not_fit();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all checks passed\n");
  return 0;
}

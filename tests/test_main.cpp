// Disc-free synthetic tests. No framework: each check reports, and the exit
// code says whether any failed.
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "core/freelist.h"
#include "core/hash.h"
#include "rhi/error.h"
#include "rhi/layout.h"
#include "fp_probe.h"
#include "check.h"

int g_failures = 0;

static void test_hash() {
  using kamata::core::fnv1a64;
  CHECK(fnv1a64("", 0) == 0xcbf29ce484222325ull);
  CHECK(fnv1a64("a", 1) == 0xaf63dc4c8601ec8cull);
  CHECK(fnv1a64("foobar", 6) == 0x85944171f73967e8ull);
}

static float from_bits(std::uint32_t bits) {
  float f;
  std::memcpy(&f, &bits, sizeof f);
  return f;
}

// a = 1 + 2^-23, b = 1 - 2^-23, so a*b = 1 - 2^-46 exactly. Rounded to float
// that is 1.0f, and adding -1 gives 0. A fused multiply-add keeps the exact
// product and gives -2^-46. The probe lives in another translation unit, so
// nothing is folded at compile time.
static void test_no_fma_contraction() {
  const float a = from_bits(0x3F800001u);
  const float b = from_bits(0x3F7FFFFEu);
  const float r = kamata::tests::mul_add_probe(a, b, -1.0f);
  std::printf("mul_add_probe = %a (0 when unfused)\n", static_cast<double>(r));
  CHECK(r == 0.0f);
}

static void test_freelist() {
  kamata::core::FreeList f(16);
  std::uint32_t a = 99, b = 99, c = 99;
  CHECK(f.alloc(4, a) && a == 0);
  CHECK(f.alloc(4, b) && b == 4);
  CHECK(f.alloc(8, c) && c == 8);
  CHECK(f.freeElements() == 0);
  std::uint32_t d = 0;
  CHECK(!f.alloc(1, d));
  f.release(4, 4);
  f.release(0, 4);  // joins the range after it
  CHECK(f.freeElements() == 8 && f.ranges.size() == 1);
  CHECK(f.alloc(8, d) && d == 0);
  CHECK(!f.alloc(0, d));
}

// A layout must be valid before the device builds a root signature from it, and two layouts that bind the same registers the
// same way are one root signature whatever their names or where they were made.
namespace rhi = kamata::rhi;

static void test_layout_validity() {
  using rhi::makeLayout, rhi::constantsParam, rhi::bufferParam, rhi::rwBufferParam;
  CHECK(rhi::valid(makeLayout("good", false, {constantsParam(0, 4), bufferParam(0), rwBufferParam(0)})));
  CHECK(!rhi::valid(makeLayout("twice", false, {constantsParam(1, 1), constantsParam(1, 1)})));  // register b1 twice
  CHECK(!rhi::valid(makeLayout("toobig", false, {constantsParam(0, 40), constantsParam(1, 40)})));  // 80 DWORDs of root constants
  CHECK(!rhi::valid(makeLayout("highreg", false, {bufferParam(32)})));  // register 32
  CHECK(rhi::valid(makeLayout("classes", true, {bufferParam(0), rwBufferParam(0), bufferParam(1)})));  // t0, u0, t1: one of each class
  CHECK(!rhi::valid(makeLayout("samesrv", true, {bufferParam(2), bufferParam(2)})));  // register t2 twice
  const rhi::Layout full = makeLayout("full", true, {bufferParam(0),  bufferParam(1),  bufferParam(2),  bufferParam(3),
                                                    bufferParam(4),  bufferParam(5),  bufferParam(6),  bufferParam(7),
                                                    bufferParam(8),  bufferParam(9),  bufferParam(10), bufferParam(11),
                                                    bufferParam(12), bufferParam(13), bufferParam(14), bufferParam(15)});
  CHECK(full.paramCount == 16);
  CHECK(rhi::valid(full));  // 16 root parameters, 32 DWORDs
  CHECK(!rhi::valid(makeLayout("17", true, {bufferParam(0), bufferParam(1), bufferParam(2), bufferParam(3), bufferParam(4),
                                            bufferParam(5), bufferParam(6), bufferParam(7), bufferParam(8), bufferParam(9),
                                            bufferParam(10), bufferParam(11), bufferParam(12), bufferParam(13), bufferParam(14),
                                            bufferParam(15), bufferParam(16)})));  // one parameter too many

  const rhi::Layout a = makeLayout("a", true, {constantsParam(0, 2), bufferParam(1)});
  CHECK(rhi::sameBindings(a, makeLayout("another name", true, {constantsParam(0, 2), bufferParam(1)})));
  CHECK(!rhi::sameBindings(a, makeLayout("a", false, {constantsParam(0, 2), bufferParam(1)})));  // compute, not graphics
  CHECK(!rhi::sameBindings(a, makeLayout("a", true, {constantsParam(0, 3), bufferParam(1)})));   // three words
  CHECK(!rhi::sameBindings(a, makeLayout("a", true, {constantsParam(0, 2)})));                    // one parameter fewer
  CHECK(!rhi::sameBindings(a, makeLayout("a", true, {constantsParam(0, 2), bufferParam(1, rhi::StagePixel)})));  // another stage
  CHECK(!rhi::sameBindings(a, makeLayout("a", true, {constantsParam(0, 2), bufferParam(2)})));    // another register
  CHECK(!rhi::sameBindings(a, makeLayout("a", true, {constantsParam(0, 2), rwBufferParam(1)})));  // another kind
}

static void test_error() {
  bool thrown = false;
  try {
    char message[64];
    std::snprintf(message, sizeof message, "thing %d", 7);  // a stack string: Error must copy it
    rhi::fail(rhi::kLimitExceeded, message, "file.cpp", 12);
  } catch (const rhi::Error& e) {
    thrown = true;
    CHECK(e.code == rhi::kLimitExceeded);
    CHECK(!e.deviceLost);
    CHECK(std::strstr(e.what(), "thing 7 failed") != nullptr);
    CHECK(std::strstr(e.what(), "file.cpp:12") != nullptr);
  }
  CHECK(thrown);
  bool lost = false;
  try {
    rhi::fail(static_cast<long>(0x887A0005), "a call", "file.cpp", 3, true);
  } catch (const rhi::Error& e) {
    lost = e.deviceLost;
  }
  CHECK(lost);
}

int main() {
  test_hash();
  test_freelist();
  test_layout_validity();
  test_error();
  test_no_fma_contraction();
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("all checks passed\n");
  return 0;
}

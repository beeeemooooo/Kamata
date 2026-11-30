// Unit test of the V0 execution layer (tests/v0/ee). The layer is the
// reference the ports are compared with, so every operation it defines is
// checked here against values worked out by hand from the instruction set
// and plan 6.1. Needs no Fukami and no disc.
#include <climits>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "ps2_runtime_macros.h"
#include "ps2_stubs.h"
#include "check.h"

int g_failures = 0;

static uint32_t bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }
static float flt(uint32_t u) { float f; std::memcpy(&f, &u, 4); return f; }
static uint64_t lo64(__m128i v) { return static_cast<uint64_t>(_mm_cvtsi128_si64(v)); }
static uint64_t hi64(__m128i v) { return static_cast<uint64_t>(_mm_cvtsi128_si64(_mm_srli_si128(v, 8))); }
static bool same(__m128i a, __m128i b) { return _mm_movemask_epi8(_mm_cmpeq_epi8(a, b)) == 0xFFFF; }
static bool samef(__m128 a, __m128 b) { return same(_mm_castps_si128(a), _mm_castps_si128(b)); }

static void test_registers() {
  R5900Context c;
  // r0 reads zero and drops writes.
  SET_GPR_U64(&c, 0, 5);
  SET_GPR_S32(&c, 0, -1);
  SET_GPR_VEC(&c, 0, _mm_set1_epi32(7));
  CHECK(GPR_U64(&c, 0) == 0 && GPR_U32(&c, 0) == 0 && same(GPR_VEC(&c, 0), _mm_setzero_si128()));

  // 32-bit results sign-extend into the low 64 bits and keep the upper 64.
  c.r[3] = _mm_set_epi64x(0x1111222233334444ll, 0x5555);
  SET_GPR_S32(&c, 3, static_cast<int32_t>(0x80000000u));
  CHECK(lo64(c.r[3]) == 0xFFFFFFFF80000000ull && hi64(c.r[3]) == 0x1111222233334444ull);
  SET_GPR_S32(&c, 3, 0x7FFFFFFF);
  CHECK(lo64(c.r[3]) == 0x7FFFFFFFull);
  SET_GPR_U32(&c, 3, 0x80000000u);  // mfc1 sign-extends
  CHECK(lo64(c.r[3]) == 0xFFFFFFFF80000000ull && hi64(c.r[3]) == 0x1111222233334444ull);
  SET_GPR_U64(&c, 3, 0x0123456789ABCDEFull);
  CHECK(lo64(c.r[3]) == 0x0123456789ABCDEFull && hi64(c.r[3]) == 0x1111222233334444ull);
  SET_GPR_S64(&c, 3, -2);
  CHECK(lo64(c.r[3]) == 0xFFFFFFFFFFFFFFFEull);
  SET_GPR_VEC(&c, 3, _mm_set_epi64x(0x0A, 0x0B));
  CHECK(lo64(c.r[3]) == 0x0B && hi64(c.r[3]) == 0x0A);
  // Readers.
  c.r[4] = _mm_set_epi64x(0, static_cast<long long>(0xFFFFFFFF00000005ull));
  CHECK(GPR_U32(&c, 4) == 5u && GPR_S32(&c, 4) == 5 && GPR_U64(&c, 4) == 0xFFFFFFFF00000005ull &&
        GPR_S64(&c, 4) == static_cast<int64_t>(0xFFFFFFFF00000005ull));
  c.r[5] = _mm_cvtsi32_si128(static_cast<int>(0x80000001u));
  CHECK(GPR_S32(&c, 5) == INT_MIN + 1 && getRegU32(&c, 5) == 0x80000001u && getRegU32(&c, 0) == 0u);
}

static void test_integer() {
  CHECK(ADD32(0xFFFFFFFFu, 2) == 1u);
  CHECK(ADD32(5u, 4294967200ll) == 4294967205u && ADD32(100u, 4294967200ll) == 4u);  // wide immediates wrap
  CHECK(SUB32(1u, 2u) == 0xFFFFFFFFu);
  CHECK(SLL32(1u, 33) == 2u);                       // count masked to 5 bits
  CHECK(SLL32(0xFFFFFFFFu, 4) == 0xFFFFFFF0u);
  CHECK(SRL32(0x80000000u, 31) == 1u && SRL32(0x80000000u, 32) == 0x80000000u);
  CHECK(SRA32(0x80000000u, 4) == 0xF8000000u);      // arithmetic
  CHECK(SRA32(0x7FFFFFFFu, 4) == 0x07FFFFFFu);
  CHECK(SRA32(0xFFFFFFF0u, 33) == 0xFFFFFFF8u);     // 33 & 31 = 1

  uint32_t r; bool ov;
  SUB32_OV(INT_MIN, 1, r, ov);        CHECK(ov && r == 0x7FFFFFFFu);
  SUB32_OV(0, INT_MIN, r, ov);        CHECK(ov && r == 0x80000000u);
  SUB32_OV(INT_MAX, -1, r, ov);       CHECK(ov && r == 0x80000000u);
  SUB32_OV(5, 3, r, ov);              CHECK(!ov && r == 2u);
  SUB32_OV(-5, -3, r, ov);            CHECK(!ov && r == 0xFFFFFFFEu);
  SUB32_OV(INT_MIN, INT_MIN, r, ov);  CHECK(!ov && r == 0u);
  SUB32_OV(INT_MIN, -1, r, ov);       CHECK(!ov && r == 0x80000001u);

  CHECK(Ps2SignExt32ToU64(0x80000000u) == 0xFFFFFFFF80000000ull && Ps2SignExt32ToU64(0x7FFFFFFFu) == 0x7FFFFFFFull);
  CHECK(Ps2HiLoToU64(0xFFFFFFFFFFFFFFFFull, 0x100000002ull) == 0xFFFFFFFF00000002ull);
  CHECK(Ps2HiLoToU64(0x12345678ull, 0xAABBCCDDull) == 0x12345678AABBCCDDull);
}

static void test_memory() {
  std::vector<uint8_t> ram(PS2_RAM_SIZE, 0);
  uint8_t* rdram = ram.data();
  PS2Runtime rt;
  PS2Runtime* runtime = &rt;

  // Round trips through the three mirrors, little endian.
  WRITE32(0x00100000u, 0x11223344u);
  CHECK(READ32(0x80100000u) == 0x11223344u && READ32(0xA0100000u) == 0x11223344u);
  CHECK(READ8(0x00100000u) == 0x44 && READ8(0x00100003u) == 0x11);
  CHECK(READ16(0x00100002u) == 0x1122);
  WRITE8(0x00100010u, 0x1FF);              // truncated to 8 bits
  CHECK(READ8(0x00100010u) == 0xFF);
  WRITE16(0x00100012u, 0x12345);           // truncated to 16 bits
  CHECK(READ16(0x00100012u) == 0x2345);
  WRITE64(0x80100020u, 0x0102030405060708ull);
  CHECK(READ64(0x00100020u) == 0x0102030405060708ull && READ32(0x00100024u) == 0x01020304u);
  const __m128i q = _mm_set_epi64x(0x1122334455667788ll, 0x99AABBCCDDEEFF00ull);
  WRITE128(0xA0100030u, q);
  CHECK(same(READ128(0x00100030u), q) && READ64(0x00100038u) == 0x1122334455667788ull);
  CHECK(rt.violations.count == 0);

  // Addresses below 256 MiB wrap in the 32 MiB block.
  WRITE32(0x00100040u + PS2_RAM_SIZE, 0xCAFEBABEu);
  CHECK(READ32(0x00100040u) == 0xCAFEBABEu);
  CHECK(rt.violations.count == 0);

  // Misaligned and outside main RAM: not performed, counted.
  const uint32_t before = READ32(0x00100000u);
  CHECK(READ32(0x00100002u) == 0 && rt.violations.count == 1);
  CHECK(READ16(0x00100001u) == 0 && rt.violations.count == 2);
  CHECK(READ64(0x00100004u) == 0 && rt.violations.count == 3);
  CHECK(same(READ128(0x00100008u), _mm_setzero_si128()) && rt.violations.count == 4);
  CHECK(READ32(0x10001000u) == 0 && rt.violations.count == 5);        // device space
  CHECK(READ32(0x70000000u) == 0 && rt.violations.count == 6);        // scratchpad
  CHECK(READ8(0xF0000000u) == 0 && rt.violations.count == 7);
  WRITE32(0x00100002u, 0xFFFFFFFFu);                                  // dropped
  WRITE32(0x12000000u, 0xFFFFFFFFu);
  CHECK(rt.violations.count == 9 && READ32(0x00100000u) == before);
  CHECK(rt.violations.first_what != nullptr && rt.violations.first_address == 0x00100002u);

  // Calls the layer does not perform are violations too.
  const unsigned n = rt.violations.count;
  R5900Context c;
  rt.handleBreak(rdram, &c);
  SET_GPR_U32(&c, 3, 3);
  rt.handleSyscall(rdram, &c, 0);
  SET_GPR_U32(&c, 3, 100);
  rt.handleSyscall(rdram, &c, 0);  // the cache flush: allowed, no violation
  rt.SignalException(&c, EXCEPTION_INTEGER_OVERFLOW);
  rt.Store32(rdram, &c, 0x10000000u, 1);
  CHECK(!rt.hasFunction(0x2045E8u));
  rt.lookupFunction(0x2045E8u);  // a computed call to an address nobody registered
  CHECK(rt.violations.count == n + 5);
  CHECK(EXCEPTION_INTEGER_OVERFLOW == 12);

  // A registered function is found; memset (the one stub) fills the guest bytes and returns the destination.
  rt.registerFunction(0x2045E8u, &ps2_stubs::memset);
  CHECK(rt.hasFunction(0x2045E8u) && rt.lookupFunction(0x2045E8u) == &ps2_stubs::memset);
  SET_GPR_U32(&c, 4, 0x00100100u);
  SET_GPR_U32(&c, 5, 0x1A5u);  // only the low byte is stored
  SET_GPR_U32(&c, 6, 5);
  WRITE8(0x00100105u, 0x77u);
  ps2_stubs::memset(rdram, &c, runtime);
  CHECK(READ8(0x00100100u) == 0xA5u && READ8(0x00100104u) == 0xA5u && READ8(0x00100105u) == 0x77u);
  CHECK(GPR_U32(&c, 2) == 0x00100100u && rt.violations.count == n + 5);

  // The scratchpad is reached only when the harness provides one.
  static std::uint8_t scratch[0x4000];
  rt.setScratchpad(scratch);
  WRITE32(0x70003FFCu, 0x11223344u);
  CHECK(READ32(0x70003FFCu) == 0x11223344u && scratch[0x3FFC] == 0x44u && rt.violations.count == n + 5);
  CHECK(READ32(0x70004000u) == 0 && rt.violations.count == n + 6);  // one word past the 16 KiB window
}

static void test_float() {
  // COP1 through the plan's rules.
  CHECK(bits(FPU_ADD_S(flt(0x00000001u), 1.0f)) == bits(1.0f));             // denormal operand reads as 0
  CHECK(bits(FPU_MUL_S(flt(0x7F800000u), 2.0f)) == 0x7F7FFFFFu);            // Inf operand -> Fmax, saturated result
  CHECK(bits(FPU_SUB_S(1.0f, 3.0f)) == bits(-2.0f));
  CHECK(bits(FPU_SQRT_S(-4.0f)) == bits(2.0f));
  CHECK(bits(FPU_MOV_S(-0.0f)) == 0x80000000u);
  CHECK(bits(FPU_NEG_S(0.0f)) == 0x80000000u && bits(FPU_NEG_S(flt(0x7FC00000u))) == 0xFFC00000u);  // exact sign flip
  CHECK(FPU_C_OLT_S(1.0f, 2.0f) && !FPU_C_OLT_S(2.0f, 2.0f) && FPU_C_OLE_S(2.0f, 2.0f) && FPU_C_EQ_S(2.0f, 2.0f));
  CHECK(FPU_C_EQ_S(flt(1u), 0.0f));                                         // flush on compare
  // The int register's bits are converted as an integer (the generated code
  // passes the bits it copied out of the FPR).
  CHECK(bits(FPU_CVT_S_W(static_cast<int32_t>(-7))) == bits(-7.0f));
  CHECK(bits(FPU_CVT_S_W(16777217)) == bits(16777216.0f));                   // ties to even
  CHECK(bits(FPU_CVT_S_W(16777219)) == bits(16777220.0f));
  CHECK(FPU_CVT_W_S(2.9f) == 2 && FPU_CVT_W_S(-2.9f) == -2 && FPU_CVT_W_S(3.0e9f) == INT_MAX && FPU_CVT_W_S(-3.0e9f) == INT_MIN);
  // The divide does not touch fcr31 (flag bits not modelled; nothing reads them).
  uint32_t fcr31 = 0x00800000u;
  CHECK(bits(ps2FpuDivS(1.0f, 0.0f, fcr31)) == 0x7F7FFFFFu && fcr31 == 0x00800000u);
  CHECK(bits(ps2FpuDivS(-6.0f, 3.0f, fcr31)) == bits(-2.0f) && fcr31 == 0x00800000u);

  // COP2 lanes.
  const __m128 inf = _mm_set1_ps(flt(0x7F800000u));
  CHECK(samef(PS2_VADD(inf, _mm_set1_ps(1.0f)), _mm_set1_ps(flt(0x7F7FFFFFu))));
  CHECK(samef(PS2_VSUB(_mm_setr_ps(5, 6, 7, 8), _mm_setr_ps(1, 2, 3, 4)), _mm_setr_ps(4, 4, 4, 4)));
  CHECK(samef(PS2_VMUL(_mm_setr_ps(1, 2, 3, 4), _mm_setr_ps(2, 2, 2, 2)), _mm_setr_ps(2, 4, 6, 8)));
  // MAX and MINI order the bit patterns as signed integers: two negatives the other way round, a negative below a positive.
  CHECK(samef(ps2VuMax(_mm_setr_ps(1, -1, -2, -1), _mm_setr_ps(2, -2, 3, 0)), _mm_setr_ps(2, -1, 3, 0)));
  CHECK(samef(ps2VuMin(_mm_setr_ps(1, -1, -2, -1), _mm_setr_ps(2, -2, 3, 0)), _mm_setr_ps(1, -2, -2, -1)));
  CHECK(bits(_mm_cvtss_f32(PS2_VADD(_mm_set1_ps(flt(1u)), _mm_set1_ps(0.0f)))) == 1u);  // no denormal flush in COP2
  const __m128 ft = ps2VuFtoi(_mm_setr_ps(1.5f, -1.5f, 3.0e9f, -3.0e9f), 1.0f);
  const __m128i fti = _mm_castps_si128(ft);
  CHECK(_mm_cvtsi128_si32(fti) == 1 && _mm_cvtsi128_si32(_mm_srli_si128(fti, 4)) == -1 &&
        _mm_cvtsi128_si32(_mm_srli_si128(fti, 8)) == INT_MAX && _mm_cvtsi128_si32(_mm_srli_si128(fti, 12)) == INT_MIN);

  // Blend: the lane comes from b where the mask sign bit is set.
  const __m128 a = _mm_setr_ps(1, 2, 3, 4), b = _mm_setr_ps(10, 20, 30, 40);
  const __m128 mask = _mm_castsi128_ps(_mm_set_epi32(-1, 0, 0, -1));  // lanes 3 and 0
  CHECK(samef(PS2_VBLEND(a, b, mask), _mm_setr_ps(10, 2, 3, 40)));
  CHECK(samef(PS2_VBLEND(a, b, _mm_setzero_ps()), a));

  // pextlh rd, rs, rt: rt in the even halfwords, rs in the odd ones, low halves.
  const __m128i rs = _mm_setr_epi16(1, 2, 3, 4, 5, 6, 7, 8);
  const __m128i rt = _mm_setr_epi16(0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18);
  CHECK(same(PS2_PEXTLH(rs, rt), _mm_setr_epi16(0x11, 1, 0x12, 2, 0x13, 3, 0x14, 4)));
  // The sign-extend idiom: pextlh with rt = 0, then psraw 16.
  const __m128i h = _mm_setr_epi16(-1, 2, -3, 4, 0, 0, 0, 0);
  CHECK(same(_mm_srai_epi32(PS2_PEXTLH(h, _mm_setzero_si128()), 16), _mm_setr_epi32(-1, 2, -3, 4)));
}

int main() {
  test_registers();
  test_integer();
  test_memory();
  test_float();
  if (g_failures) { std::printf("%d check(s) failed\n", g_failures); return 1; }
  std::printf("V0 execution layer tests passed\n");
  return 0;
}

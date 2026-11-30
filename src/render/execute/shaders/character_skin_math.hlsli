// The skin shader's one division, on its own so that a test can run it over the whole of its domain (tests/render/reciprocal_sweep_gpu_test.cpp bakes it into a shader of its own).

// The IEEE 1.0f / w (round to nearest even), for every float, in integer arithmetic only (the GPUs' float divide is not IEEE). A finite non-zero w is M * 2^E with M of 24 bits (a denormal's mantissa shifted up), so
// 1 / w = (2^47 / M) * 2^(-E - 47): the quotient of 2^47 by M (a restoring division, 47 steps) has 24 bits (25 when M is 2^23) and the biased exponent of the result is `er = 103 - E`; its remainder says whether to
// round up (there is never a tie: M is not a power of two unless the remainder is zero). A result below the normals (`er` under 1: w above 2^126) is a denormal with fewer bits of quotient (the division is
// stopped there, so that the rounding is done once); above them (w a denormal) it is infinity when `er` reaches 255. Zero gives an infinity of its sign, an infinity zero, a NaN the NaN quieted (x86's divide).
float softReciprocal(float w) {
  const uint bits = asuint(w);
  const uint sign = bits & 0x80000000u;
  const uint ew = (bits >> 23) & 255u;
  const uint fraction = bits & 0x7FFFFFu;
  if (ew == 255u) return asfloat(fraction != 0 ? (bits | 0x400000u) : sign);
  if (ew == 0u && fraction == 0u) return asfloat(sign | 0x7F800000u);
  uint m = fraction | 0x800000u;
  int er = 253 - (int)ew;
  if (ew == 0u) {
    const uint s = 23u - firstbithigh(fraction);
    m = fraction << s;
    er = 252 + (int)s;
  }
  const uint steps = er >= 1 ? 47u : (uint)(46 + er);
  uint r = 1, q = 0;
  for (uint i = 0; i < steps; ++i) {
    r <<= 1;
    q <<= 1;
    if (r >= m) {
      r -= m;
      q |= 1;
    }
  }
  if ((r << 1) > m) q += 1;
  if (er < 1) return asfloat(sign | q);   // a denormal (q of 2^23 is the smallest normal)
  if (q == 0x1000000u) {
    q = 0x800000u;
    er += 1;
  }
  if (er >= 255) return asfloat(sign | 0x7F800000u);
  return asfloat(sign | ((uint)er << 23) | (q & 0x7FFFFFu));
}

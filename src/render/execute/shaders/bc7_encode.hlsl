// Kamata. The BC7 encoder on the GPU: one thread per 4 x 4 block of an RGBA8 level, the colour only (every block written here decodes to an alpha of exactly 255: the scene's
// textures keep their alpha in a plane of their own, render/frontend/scene.h). Written for Kamata after the approach of Fukami's GS-X encoder (rrv-recomp src/gsx/shaders/bc_encode.hlsl,
// commit 0512bf73, by Dani Sandoval; design 3.23 there): a few modes over a few partitions chosen by an estimate, principal-axis endpoints, an exhaustive index search and a least-squares
// refinement. No text of that file is used; the tables are generated from the vendored bc7decomp (bc7_tables.hlsli).
//
// Modes tried, the least RGB squared error kept:
//  - mode 6: one subset, 7-bit RGBA endpoints with a p-bit each, 4-bit indices. Its p-bits are also the alpha's lowest bit, so both are 1 and the alpha endpoints 127: the alpha is 255.
//  - modes 1 and 3: two subsets (no alpha: it decodes to 255), over the BC7_PARTITIONS two-subset partitions whose subsets lie closest to their means (all 64 estimated). Mode 1: 6-bit
//    RGB endpoints with a p-bit shared by a subset's two, 3-bit indices; mode 3: 7-bit RGB endpoints with a p-bit each, 2-bit indices.
// Texels of a level smaller than a block repeat its last row and column (the decoder's samples there are never read).
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/execute/bc7_encode_layout.h"
#include "bc7_tables.hlsli"

cbuffer Root : register(b0) {
  uint heapBase;
  uint width;       // the level's texels
  uint height;
  uint srcWord;     // where the level's texels start in the source (a word a texel, rows packed)
  uint dstByte;     // where the level's blocks go in the destination (16 bytes a block, rows of blocks packed)
  uint blocksWide;
  uint blockCount;
};

#ifndef BC7_PARTITIONS
#define BC7_PARTITIONS 3
#endif

// Mode kinds of an endpoint pair's quantization.
#define EP_MODE6 0   // 7 bits + a p-bit fixed at 1: odd values
#define EP_MODE3 1   // 7 bits + a p-bit of its own
#define EP_MODE1 2   // 6 bits + a p-bit shared by the subset's two endpoints, expanded to 8 bits

struct Fit {
  uint3 q0, q1;    // the endpoints' codes (7 or 6 bits)
  uint p0, p1;     // their p-bits
  uint idxLo, idxHi;   // the texels' indices, 4 bits each (texels 0-7, 8-15); only the subset's texels are set
  float err;
};

uint interp(uint e0, uint e1, uint w) { return (e0 * (64 - w) + e1 * w + 32) >> 6; }

uint weightOf(uint bits, uint i) { return bits == 2 ? kBc7Weights2[i] : bits == 3 ? kBc7Weights3[i] : kBc7Weights4[i]; }

// The 8-bit value an endpoint code decodes to.
uint3 decodeEndpoint(uint3 q, uint p, uint epMode) {
  if (epMode == EP_MODE1) {
    const uint3 v7 = (q << 1) | p;
    return (v7 << 1) | (v7 >> 6);
  }
  return (q << 1) | p;
}

// The code of `v` (0 to 255) for the p-bit `p`: the nearest decodable value.
uint3 quantize(float3 v, uint p, uint epMode) {
  if (epMode == EP_MODE1) {
    // v8 = (v7 << 1) | (v7 >> 6) with v7 = 2q + p: try the two codes either side of v / 4.
    const float3 q = clamp(floor((v * (127.0 / 255.0) - p) * 0.5), 0.0, 63.0);
    const uint3 qa = (uint3)q, qb = min(qa + 1, 63u);
    const float3 da = abs((float3)decodeEndpoint(qa, p, epMode) - v), db = abs((float3)decodeEndpoint(qb, p, epMode) - v);
    return uint3(db.x < da.x ? qb.x : qa.x, db.y < da.y ? qb.y : qa.y, db.z < da.z ? qb.z : qa.z);
  }
  return (uint3)clamp(round((v - p) * 0.5), 0.0, 127.0);
}

// The endpoints' codes and p-bits nearest to `a` and `b`.
void quantizePair(float3 a, float3 b, uint epMode, out uint3 q0, out uint3 q1, out uint p0, out uint p1) {
  if (epMode == EP_MODE6) {
    p0 = 1;
    p1 = 1;
  } else if (epMode == EP_MODE3) {
    float best0 = 1e30, best1 = 1e30;
    p0 = 0;
    p1 = 0;
    [unroll] for (uint p = 0; p < 2; ++p) {
      const float3 d0 = (float3)decodeEndpoint(quantize(a, p, epMode), p, epMode) - a;
      const float3 d1 = (float3)decodeEndpoint(quantize(b, p, epMode), p, epMode) - b;
      if (dot(d0, d0) < best0) { best0 = dot(d0, d0); p0 = p; }
      if (dot(d1, d1) < best1) { best1 = dot(d1, d1); p1 = p; }
    }
  } else {
    float best = 1e30;
    p0 = 0;
    [unroll] for (uint p = 0; p < 2; ++p) {
      const float3 d0 = (float3)decodeEndpoint(quantize(a, p, epMode), p, epMode) - a;
      const float3 d1 = (float3)decodeEndpoint(quantize(b, p, epMode), p, epMode) - b;
      if (dot(d0, d0) + dot(d1, d1) < best) { best = dot(d0, d0) + dot(d1, d1); p0 = p; }
    }
    p1 = p0;
  }
  q0 = quantize(a, p0, epMode);
  q1 = quantize(b, p1, epMode);
}

// The indices of the subset's texels against the quantized endpoints (nearest palette entry), and their error.
void assignIndices(float3 px[16], uint mask, uint subset, uint indexBits, uint epMode, inout Fit f) {
  const uint3 e0 = decodeEndpoint(f.q0, f.p0, epMode), e1 = decodeEndpoint(f.q1, f.p1, epMode);
  const uint entries = 1u << indexBits;
  float3 palette[16];
  [unroll] for (uint k = 0; k < 16; ++k) {
    const uint w = weightOf(indexBits, min(k, entries - 1));
    palette[k] = float3(interp(e0.x, e1.x, w), interp(e0.y, e1.y, w), interp(e0.z, e1.z, w));
  }
  f.idxLo = 0;
  f.idxHi = 0;
  f.err = 0;
  [unroll] for (uint i = 0; i < 16; ++i) {
    if (((mask >> i) & 1u) != subset) continue;
    float best = 1e30;
    uint bestK = 0;
    [unroll] for (uint k = 0; k < 16; ++k) {
      if (k >= entries) break;
      const float3 d = palette[k] - px[i];
      const float e = dot(d, d);
      if (e < best) { best = e; bestK = k; }
    }
    f.err += best;
    if (i < 8) f.idxLo |= bestK << (i * 4);
    else f.idxHi |= bestK << ((i - 8) * 4);
  }
}

uint indexOf(Fit f, uint i) { return i < 8 ? (f.idxLo >> (i * 4)) & 15u : (f.idxHi >> ((i - 8) * 4)) & 15u; }

// The subset's endpoints and indices: principal axis and extent, then one least-squares refinement of the endpoints over the indices found; the better of the two kept.
Fit fitSubset(float3 px[16], uint mask, uint subset, uint indexBits, uint epMode) {
  float3 mean = 0;
  float n = 0;
  [unroll] for (uint i = 0; i < 16; ++i) {
    if (((mask >> i) & 1u) != subset) continue;
    mean += px[i];
    n += 1;
  }
  mean /= max(n, 1.0);
  float3 c0 = 0, c1 = 0;   // the covariance: xx yy zz, xy xz yz
  [unroll] for (uint i = 0; i < 16; ++i) {
    if (((mask >> i) & 1u) != subset) continue;
    const float3 d = px[i] - mean;
    c0 += d * d;
    c1 += float3(d.x * d.y, d.x * d.z, d.y * d.z);
  }
  float3 axis = float3(0.57735, 0.57735, 0.57735);
  [unroll] for (uint it = 0; it < 6; ++it) {
    const float3 v = float3(c0.x * axis.x + c1.x * axis.y + c1.y * axis.z, c1.x * axis.x + c0.y * axis.y + c1.z * axis.z, c1.y * axis.x + c1.z * axis.y + c0.z * axis.z);
    const float len = length(v);
    axis = len > 1e-6 ? v / len : axis;
  }
  float tMin = 1e30, tMax = -1e30;
  [unroll] for (uint i = 0; i < 16; ++i) {
    if (((mask >> i) & 1u) != subset) continue;
    const float t = dot(px[i] - mean, axis);
    tMin = min(tMin, t);
    tMax = max(tMax, t);
  }
  Fit f;
  quantizePair(clamp(mean + axis * tMin, 0.0, 255.0), clamp(mean + axis * tMax, 0.0, 255.0), epMode, f.q0, f.q1, f.p0, f.p1);
  assignIndices(px, mask, subset, indexBits, epMode, f);

  // Least squares: the endpoints a and b that minimise the error of (1 - t) a + t b over the indices' weights t.
  float sAA = 0, sAB = 0, sBB = 0;
  float3 xA = 0, xB = 0;
  [unroll] for (uint i = 0; i < 16; ++i) {
    if (((mask >> i) & 1u) != subset) continue;
    const float t = weightOf(indexBits, indexOf(f, i)) / 64.0;
    const float u = 1.0 - t;
    sAA += u * u;
    sAB += u * t;
    sBB += t * t;
    xA += u * px[i];
    xB += t * px[i];
  }
  const float det = sAA * sBB - sAB * sAB;
  if (abs(det) > 1e-4) {
    const float3 a = (sBB * xA - sAB * xB) / det, b = (sAA * xB - sAB * xA) / det;
    Fit g;
    quantizePair(clamp(a, 0.0, 255.0), clamp(b, 0.0, 255.0), epMode, g.q0, g.q1, g.p0, g.p1);
    assignIndices(px, mask, subset, indexBits, epMode, g);
    if (g.err < f.err) f = g;
  }
  return f;
}

// Bits written from the lowest, as BC7 reads them.
void put(inout uint4 b, inout uint pos, uint v, uint n) {
  v &= (1u << n) - 1u;
  const uint w = pos >> 5, s = pos & 31u;
  const uint lo = v << s, hi = s != 0 ? v >> (32u - s) : 0u;
  b.x |= w == 0 ? lo : 0u;
  b.y |= w == 1 ? lo : (w == 0 ? hi : 0u);
  b.z |= w == 2 ? lo : (w == 1 ? hi : 0u);
  b.w |= w == 3 ? lo : (w == 2 ? hi : 0u);
  pos += n;
}

// A subset whose anchor texel's index has its top bit set swaps its endpoints and inverts its indices (BC7 stores the anchor's index one bit short).
void anchor(inout Fit f, uint mask, uint subset, uint anchorTexel, uint indexBits) {
  const uint top = 1u << (indexBits - 1), maxIndex = (1u << indexBits) - 1;
  if ((indexOf(f, anchorTexel) & top) == 0) return;
  const uint3 q = f.q0;
  f.q0 = f.q1;
  f.q1 = q;
  const uint p = f.p0;
  f.p0 = f.p1;
  f.p1 = p;
  uint lo = 0, hi = 0;
  [unroll] for (uint i = 0; i < 16; ++i) {
    uint k = indexOf(f, i);
    if (((mask >> i) & 1u) == subset) k = maxIndex - k;
    if (i < 8) lo |= k << (i * 4);
    else hi |= k << ((i - 8) * 4);
  }
  f.idxLo = lo;
  f.idxHi = hi;
}

uint4 packMode6(Fit f) {
  anchor(f, 0u, 0u, 0u, 4u);
  uint4 b = 0;
  uint pos = 0;
  put(b, pos, 1u << 6, 7);
  put(b, pos, f.q0.x, 7); put(b, pos, f.q1.x, 7);
  put(b, pos, f.q0.y, 7); put(b, pos, f.q1.y, 7);
  put(b, pos, f.q0.z, 7); put(b, pos, f.q1.z, 7);
  put(b, pos, 127u, 7); put(b, pos, 127u, 7);
  put(b, pos, f.p0, 1); put(b, pos, f.p1, 1);
  [unroll] for (uint i = 0; i < 16; ++i) put(b, pos, indexOf(f, i), i == 0 ? 3u : 4u);
  return b;
}

// Modes 1 and 3: the two subsets' fits merged (each holds its own texels' indices).
uint4 packTwoSubsets(uint mode, uint partition, Fit s0, Fit s1, uint indexBits) {
  const uint mask = kBc7Partition2[partition], anchor1 = kBc7Anchor2[partition];
  anchor(s0, mask, 0u, 0u, indexBits);
  anchor(s1, mask, 1u, anchor1, indexBits);
  const uint idxLo = s0.idxLo | s1.idxLo, idxHi = s0.idxHi | s1.idxHi;
  const uint epBits = mode == 1 ? 6u : 7u;
  uint4 b = 0;
  uint pos = 0;
  put(b, pos, 1u << mode, mode + 1);
  put(b, pos, partition, 6);
  put(b, pos, s0.q0.x, epBits); put(b, pos, s0.q1.x, epBits); put(b, pos, s1.q0.x, epBits); put(b, pos, s1.q1.x, epBits);
  put(b, pos, s0.q0.y, epBits); put(b, pos, s0.q1.y, epBits); put(b, pos, s1.q0.y, epBits); put(b, pos, s1.q1.y, epBits);
  put(b, pos, s0.q0.z, epBits); put(b, pos, s0.q1.z, epBits); put(b, pos, s1.q0.z, epBits); put(b, pos, s1.q1.z, epBits);
  if (mode == 1) {
    put(b, pos, s0.p0, 1);
    put(b, pos, s1.p0, 1);
  } else {
    put(b, pos, s0.p0, 1); put(b, pos, s0.p1, 1);
    put(b, pos, s1.p0, 1); put(b, pos, s1.p1, 1);
  }
  [unroll] for (uint i = 0; i < 16; ++i) {
    const uint k = i < 8 ? (idxLo >> (i * 4)) & 15u : (idxHi >> ((i - 8) * 4)) & 15u;
    put(b, pos, k, (i == 0 || i == anchor1) ? indexBits - 1 : indexBits);
  }
  return b;
}

[numthreads(BC7_GROUP_SIZE, 1, 1)] void main_cs(uint3 id : SV_DispatchThreadID) {
  const uint block = id.x;
  if (block >= blockCount) return;
  const ByteAddressBuffer src = KAMATA_HEAP(ByteBuffer, heapBase + BC7_SET_SOURCE);
  const RWByteAddressBuffer dst = KAMATA_HEAP(RwByteBuffer, heapBase + BC7_SET_BLOCKS);
  const uint bx = block % blocksWide, by = block / blocksWide;
  float3 px[16];
  [unroll] for (uint i = 0; i < 16; ++i) {
    const uint x = min(bx * 4 + (i & 3u), width - 1), y = min(by * 4 + (i >> 2), height - 1);
    const uint rgba = src.Load((srcWord + y * width + x) * 4);
    px[i] = float3(rgba & 255u, (rgba >> 8) & 255u, (rgba >> 16) & 255u);
  }

  Fit one = fitSubset(px, 0u, 0u, 4u, EP_MODE6);
  float bestErr = one.err;
  uint4 best = packMode6(one);

  if (bestErr > 0) {
    // The partitions estimated: the squared distance of the texels from their subset's mean, over every two-subset partition; the BC7_PARTITIONS least kept.
    float3 total = 0, totalSq = 0;
    [unroll] for (uint i = 0; i < 16; ++i) {
      total += px[i];
      totalSq += px[i] * px[i];
    }
    uint chosen[BC7_PARTITIONS];
    float chosenErr[BC7_PARTITIONS];
    [unroll] for (uint c = 0; c < BC7_PARTITIONS; ++c) {
      chosen[c] = 0;
      chosenErr[c] = 1e30;
    }
    for (uint p = 0; p < 64; ++p) {
      const uint mask = kBc7Partition2[p];
      float3 s1 = 0, q1 = 0;
      [unroll] for (uint i = 0; i < 16; ++i) {
        if (((mask >> i) & 1u) != 0) {
          s1 += px[i];
          q1 += px[i] * px[i];
        }
      }
      const float n1 = countbits(mask), n0 = 16 - n1;
      const float3 s0 = total - s1, q0 = totalSq - q1;
      const float3 v = (q0 - s0 * s0 / max(n0, 1.0)) + (q1 - s1 * s1 / max(n1, 1.0));
      float e = v.x + v.y + v.z;
      uint ep = p;
      [unroll] for (uint c = 0; c < BC7_PARTITIONS; ++c) {   // insert, keeping the list sorted
        if (e < chosenErr[c]) {
          const float te = chosenErr[c];
          const uint tp = chosen[c];
          chosenErr[c] = e;
          chosen[c] = ep;
          e = te;
          ep = tp;
        }
      }
    }
    [unroll] for (uint c = 0; c < BC7_PARTITIONS; ++c) {
      const uint partition = chosen[c], mask = kBc7Partition2[partition];
      const Fit a1 = fitSubset(px, mask, 0u, 3u, EP_MODE1), b1 = fitSubset(px, mask, 1u, 3u, EP_MODE1);
      if (a1.err + b1.err < bestErr) {
        bestErr = a1.err + b1.err;
        best = packTwoSubsets(1u, partition, a1, b1, 3u);
      }
      const Fit a3 = fitSubset(px, mask, 0u, 2u, EP_MODE3), b3 = fitSubset(px, mask, 1u, 2u, EP_MODE3);
      if (a3.err + b3.err < bestErr) {
        bestErr = a3.err + b3.err;
        best = packTwoSubsets(3u, partition, a3, b3, 2u);
      }
    }
  }
  dst.Store4(dstByte + block * 16, best);
}

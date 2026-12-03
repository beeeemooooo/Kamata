// The opening cinematic's character skinned on the GPU: `ui::skinPositions` with `normalizeByW`, `skinColours` with the poser's lit colour over 128, and `skinEnvironment` with the divide by the reflection picture's size
// (src/ui/cinematic/character_skin.cpp, src/host/cinematic_character.cpp), one thread a vertex, into the tick's table (render::CharacterVertexGpu). The results are bit for bit the CPU functions': every float operation is
// written out in the CPU's order, and what could make the GPU's differ is closed:
//  - no fused multiply-add and no reordering: the pipeline is baked with DXC's -Gis (IEEE strictness) and every local float is `precise`;
//  - no division: the one divide, 1 / w, is `softReciprocal`, a correctly rounded reciprocal in integer arithmetic (the GPUs' float divide is not IEEE: measured 2026-11-24); the divide by the picture's size is the multiply
//    by its exact reciprocal (the loader refuses a size that is not a power of two);
//  - selects are ternaries, never max / min / saturate (they differ for NaN and -0), the conversions to integers are written out with their saturation, and the constants are written as bit patterns.
// This shader is the one sanctioned second copy of `ui::skinPositions`, `skinColours` and `skinEnvironment` (D2000): `host_character_skin_gpu`, `kamatatool character-skin-check` and the start-up check
// (`host::live::chooseCharacterSkinning`) compare every float with the CPU's. docs/BASELINES.md, "K8 character skinning on the GPU", has the measurements (which variants of it were exact on which GPU).
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/execute/character_skin_layout.h"

cbuffer Root : register(b0) { uint heapBase; };

#define F precise float

static const float kInverse255 = asfloat(0x3B808081u);   // the game's word at 0x332F9C
static const float kInverse4096 = asfloat(0x39800000u);  // 2^-12: a normal's integer over 4096
static const float kOneOver128 = asfloat(0x3C000000u);   // 2^-7: the lit colour's byte over 128

#include "character_skin_math.hlsli"   // softReciprocal

// `core::truncateToInt32`: cut towards zero, held at the ends of the range for a float that is out of it.
int truncateToInt32(float value) {
  const uint bits = asuint(value);
  if ((bits & 0x7F800000u) > 0x4E800000u) return (bits & 0x80000000u) != 0 ? -2147483647 - 1 : 2147483647;
  return (int)value;
}

float4 matrixRow(ByteAddressBuffer matrices, uint matrix, uint row) { return asfloat(matrices.Load4((matrix * 16 + row * 4) * 4)); }

// ((r0 * x + r1 * y) + r2 * z) + r3 * w, as `core::transform` takes each lane
float lane(float r0, float r1, float r2, float r3, float x, float y, float z, float w) {
  F t0 = r0 * x;
  F t1 = r1 * y;
  F s = t0 + t1;
  F t2 = r2 * z;
  s = s + t2;
  F t3 = r3 * w;
  s = s + t3;
  return s;
}

float4 transform(ByteAddressBuffer matrices, uint matrix, float x, float y, float z, float w) {
  const float4 m0 = matrixRow(matrices, matrix, 0), m1 = matrixRow(matrices, matrix, 1), m2 = matrixRow(matrices, matrix, 2), m3 = matrixRow(matrices, matrix, 3);
  return float4(lane(m0.x, m1.x, m2.x, m3.x, x, y, z, w), lane(m0.y, m1.y, m2.y, m3.y, x, y, z, w), lane(m0.z, m1.z, m2.z, m3.z, x, y, z, w), lane(m0.w, m1.w, m2.w, m3.w, x, y, z, w));
}

// ((r0 * w0 + r1 * w1) + r2 * w2) + r3 * w3
float blend(float r0, float r1, float r2, float r3, float w0, float w1, float w2, float w3) {
  F t0 = r0 * w0;
  F t1 = r1 * w1;
  F s = t0 + t1;
  F t2 = r2 * w2;
  s = s + t2;
  F t3 = r3 * w3;
  s = s + t3;
  return s;
}

int3 unpack3(ByteAddressBuffer b, uint vertex) {
  const uint2 w = b.Load2(vertex * 8);
  return int3((int)(w.x << 16) >> 16, (int)w.x >> 16, (int)(w.y << 16) >> 16);
}

struct Job {
  uint positionA, positionB, normalA, normalB, weightBase, weightCount, runFirst, runCount, vertexCount, flags, worldMatrix, lightMatrix, environmentMatrix, outBase;
  float weightA, weightB, positionScale, environmentHalfWidth, environmentHalfHeight, inverseWidth, inverseHeight;
};

Job loadJob(ByteAddressBuffer jobs, uint j) {
  const uint at = j * SKIN_JOB_WORDS * 4;
  const uint4 a = jobs.Load4(at), b = jobs.Load4(at + 16), c = jobs.Load4(at + 32), d = jobs.Load4(at + 48), e = jobs.Load4(at + 64), f = jobs.Load4(at + 80);
  Job o;
  o.positionA = a.x; o.positionB = a.y; o.normalA = a.z; o.normalB = a.w;
  o.weightBase = b.x; o.weightCount = b.y; o.runFirst = b.z; o.runCount = b.w;
  o.vertexCount = c.x; o.flags = c.y; o.worldMatrix = c.z; o.lightMatrix = c.w;
  o.environmentMatrix = d.x; o.outBase = d.y; o.weightA = asfloat(d.z); o.weightB = asfloat(d.w);
  o.positionScale = asfloat(e.x); o.environmentHalfWidth = asfloat(e.y); o.environmentHalfHeight = asfloat(e.z); o.inverseWidth = asfloat(e.w);
  o.inverseHeight = asfloat(f.x);
  return o;
}

// The bones of vertex v's run, whether it is skinned, and whether its weights are the file's (`ui::skinPositions`' runs).
void findRun(ByteAddressBuffer runs, Job job, uint v, out uint4 bones, out bool skinned, out bool weighted) {
  bones = 0;
  skinned = false;
  weighted = false;
  for (uint r = 0; r < job.runCount; ++r) {
    const uint at = (job.runFirst + r) * 20;
    const uint begin = runs.Load(at), count = runs.Load(at + 4);
    if (v >= begin && v < begin + count) {
      const uint b01 = runs.Load(at + 8), b23 = runs.Load(at + 12), flags = runs.Load(at + 16);
      bones = uint4(b01 & 0xFFFF, b01 >> 16, b23 & 0xFFFF, b23 >> 16);
      skinned = (flags & 1) != 0;
      weighted = (flags & 2) != 0;
      return;
    }
  }
}

// The bytes of the vertex's four weights as floats (zero when the run is not the file's or the file has none), times 1/255 for the normals' programs.
float4 weightsOf(ByteAddressBuffer weights, Job job, uint v, bool weighted, bool over255) {
  float4 w = 0;
  if (weighted && v < job.weightCount) {
    const uint packed = weights.Load((job.weightBase + v) * 4);
    w = float4((float)(packed & 0xFF), (float)((packed >> 8) & 0xFF), (float)((packed >> 16) & 0xFF), (float)(packed >> 24));
  }
  if (over255) {
    F a = w.x * kInverse255;
    F b = w.y * kInverse255;
    F c = w.z * kInverse255;
    F d = w.w * kInverse255;
    w = float4(a, b, c, d);
  }
  return w;
}

// The turned and blended vector of the input (x, y, z, w) through the matrices from `matrixBase` (one bone's for a rigid run, the four bones' blended by the weights for a skinned one).
float4 turned(ByteAddressBuffer matrices, uint matrixBase, uint4 bones, bool skinned, float4 weight, float x, float y, float z, float w) {
  if (!skinned) return transform(matrices, matrixBase + bones.x, x, y, z, w);
  const float4 r0 = transform(matrices, matrixBase + bones.x, x, y, z, w), r1 = transform(matrices, matrixBase + bones.y, x, y, z, w), r2 = transform(matrices, matrixBase + bones.z, x, y, z, w),
               r3 = transform(matrices, matrixBase + bones.w, x, y, z, w);
  return float4(blend(r0.x, r1.x, r2.x, r3.x, weight.x, weight.y, weight.z, weight.w), blend(r0.y, r1.y, r2.y, r3.y, weight.x, weight.y, weight.z, weight.w),
                blend(r0.z, r1.z, r2.z, r3.z, weight.x, weight.y, weight.z, weight.w), blend(r0.w, r1.w, r2.w, r3.w, weight.x, weight.y, weight.z, weight.w));
}

// The vertex's normal (a frame's integers over 4096, or the morph of two frames), turned through the matrices from `matrixBase` (w zero).
float3 turnedNormal(ByteAddressBuffer normals, ByteAddressBuffer matrices, ByteAddressBuffer weights, Job job, uint v, uint4 bones, bool skinned, bool weighted, uint matrixBase) {
  const int3 a = unpack3(normals, job.normalA + v);
  F nx = (float)a.x * kInverse4096;
  F ny = (float)a.y * kInverse4096;
  F nz = (float)a.z * kInverse4096;
  if ((job.flags & 1) != 0) {
    const int3 b = unpack3(normals, job.normalB + v);
    F bx = (float)b.x * kInverse4096;
    F by = (float)b.y * kInverse4096;
    F bz = (float)b.z * kInverse4096;
    F ax = nx * job.weightA;
    F ay = ny * job.weightA;
    F az = nz * job.weightA;
    F cx = bx * job.weightB;
    F cy = by * job.weightB;
    F cz = bz * job.weightB;
    nx = ax + cx;
    ny = ay + cy;
    nz = az + cz;
  }
  const float4 weight = skinned ? weightsOf(weights, job, v, weighted, true) : (float4)0;
  return turned(matrices, matrixBase, bones, skinned, weight, nx, ny, nz, 0.0f).xyz;
}

[numthreads(SKIN_GROUP_SIZE, 1, 1)]
void main_cs(uint3 group : SV_GroupID, uint index : SV_GroupIndex) {
  ByteAddressBuffer positions = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_POSITIONS);
  ByteAddressBuffer normals = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_NORMALS);
  ByteAddressBuffer weights = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_WEIGHTS);
  ByteAddressBuffer runs = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_RUNS);
  ByteAddressBuffer jobs = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_JOBS);
  ByteAddressBuffer matrices = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_MATRICES);
  ByteAddressBuffer groups = KAMATA_HEAP(ByteBuffer, heapBase + SKIN_SET_GROUPS);
  RWByteAddressBuffer table = KAMATA_HEAP(RwByteBuffer, heapBase + SKIN_SET_TABLE);

  const uint2 g = groups.Load2(group.x * 8);
  const Job job = loadJob(jobs, g.x);
  const uint v = g.y + index;
  if (v >= job.vertexCount) return;
  const uint entry = (job.outBase + v) * CHARACTER_VERTEX_BYTES;

  uint4 bones;
  bool skinned, weighted;
  findRun(runs, job, v, bones, skinned, weighted);

  if ((job.flags & 2) != 0) {   // skinPositions, then normalizeByW (the world position of each vertex)
    const int3 a = unpack3(positions, job.positionA + v);
    F px, py, pz;
    if ((job.flags & 1) != 0) {
      const int3 b = unpack3(positions, job.positionB + v);
      F ax = (float)a.x * job.weightA;
      F ay = (float)a.y * job.weightA;
      F az = (float)a.z * job.weightA;
      F bx = (float)b.x * job.weightB;
      F by = (float)b.y * job.weightB;
      F bz = (float)b.z * job.weightB;
      F sx = ax + bx;
      F sy = ay + by;
      F sz = az + bz;
      px = sx * job.positionScale;
      py = sy * job.positionScale;
      pz = sz * job.positionScale;
    } else {
      px = (float)a.x * job.positionScale;
      py = (float)a.y * job.positionScale;
      pz = (float)a.z * job.positionScale;
    }
    const float4 weight = skinned ? weightsOf(weights, job, v, weighted, false) : (float4)0;
    const float4 p = turned(matrices, job.worldMatrix, bones, skinned, weight, px, py, pz, 1.0f);
    F inverse = softReciprocal(p.w);
    F wx = p.x * inverse;
    F wy = p.y * inverse;
    F wz = p.z * inverse;
    table.Store4(entry, asuint(float4(wx, wy, wz, 0.0)));
  }

  if ((job.flags & 4) != 0) {   // skinColours, then the poser's colourOf (the lit colour's integers over 128)
    const float3 n = turnedNormal(normals, matrices, weights, job, v, bones, skinned, weighted, job.lightMatrix);
    F x = n.x > 0.0f ? n.x : 0.0f;
    F y = n.y > 0.0f ? n.y : 0.0f;
    F z = n.z > 0.0f ? n.z : 0.0f;
    F sx = x * x;
    F sy = y * y;
    F sz = z * z;
    const float4 l0 = matrixRow(matrices, SKIN_MATRIX_COUNT - 1, 0), l1 = matrixRow(matrices, SKIN_MATRIX_COUNT - 1, 1), l2 = matrixRow(matrices, SKIN_MATRIX_COUNT - 1, 2), l3 = matrixRow(matrices, SKIN_MATRIX_COUNT - 1, 3);
    F lr = lane(l0.x, l1.x, l2.x, l3.x, sx, sy, sz, 1.0f);
    F lg = lane(l0.y, l1.y, l2.y, l3.y, sx, sy, sz, 1.0f);
    F lb = lane(l0.z, l1.z, l2.z, l3.z, sx, sy, sz, 1.0f);
    F la = lane(l0.w, l1.w, l2.w, l3.w, sx, sy, sz, 1.0f);
    F cr = lr * 255.0f;
    F cg = lg * 255.0f;
    F cb = lb * 255.0f;
    F ca = la * 2048.0f;
    cr = cr > 0.0f ? cr : 0.0f;
    cg = cg > 0.0f ? cg : 0.0f;
    cb = cb > 0.0f ? cb : 0.0f;
    cr = cr < 255.0f ? cr : 255.0f;
    cg = cg < 255.0f ? cg : 255.0f;
    cb = cb < 255.0f ? cb : 255.0f;
    ca = ca > 255.0f ? ca : 255.0f;
    F fr = (float)truncateToInt32(cr) * kOneOver128;
    F fg = (float)truncateToInt32(cg) * kOneOver128;
    F fb = (float)truncateToInt32(cb) * kOneOver128;
    F fa = (float)truncateToInt32(ca) * kOneOver128;
    table.Store4(entry + 16, asuint(float4(fr, fg, fb, fa)));
  }

  if ((job.flags & 8) != 0) {   // skinEnvironment, then the divide by the picture's size
    const float3 n = turnedNormal(normals, matrices, weights, job, v, bones, skinned, weighted, job.environmentMatrix);
    F ex = n.x + 1.0f;
    F ey = n.y + 1.0f;
    F u = ex * job.environmentHalfWidth;
    F w = ey * job.environmentHalfHeight;
    F du = u * job.inverseWidth;   // (a power-of-two size: the reciprocal is exact, so the multiply is the division)
    F dv = w * job.inverseHeight;
    table.Store2(entry + 32, asuint(float2(du, dv)));
  }
}

// The skin shader's one division on its own (tests/render/reciprocal_sweep_gpu_test.cpp): thread i of a dispatch takes the float whose bits are `first + i` and stores the bits of softReciprocal of it.
#include "rhi/shaders/rhi_heap.hlsli"
#include "character_skin_math.hlsli"

cbuffer Root : register(b0) { uint heapBase; uint first; };

[numthreads(256, 1, 1)]
void main_cs(uint3 id : SV_DispatchThreadID) {
  RWByteAddressBuffer result = KAMATA_HEAP(RwByteBuffer, heapBase);
  result.Store(id.x * 4, asuint(softReciprocal(asfloat(first + id.x))));
}

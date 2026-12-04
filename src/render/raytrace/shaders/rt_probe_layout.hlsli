// RT lighting L3: the probe a lit object's transform gets (rt_probe.hlsl writes it, rt_object_light.hlsli reads it); RT_PROBE_BYTES (rt_layout.h) is its size.
#ifndef RT_PROBE_LAYOUT_HLSLI
#define RT_PROBE_LAYOUT_HLSLI

#include "rhi/shaders/rhi_heap.hlsli"

struct RtProbeGpu
{
    float4 cube[6];   // the light from +x, -x, +y, -y, +z, -z
    uint4 lamps;      // the nearest lamps' indices (0xFFFFFFFF: none)
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtProbeGpu);
KAMATA_HEAP_DECLARE_RW_STRUCTURED(RtProbeGpu);

#endif

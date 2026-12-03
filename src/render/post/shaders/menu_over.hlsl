// A picture over an output (docs/behaviour/race-flow-host.md 4): the picture times the constant alpha, blended by the pipeline (one, one minus source alpha). A premultiplied picture (a designed menu's layer) is scaled as it is;
// an opaque one (a scene picture: its own alpha is not a coverage, the status report's dissolve between two car shots) is taken as alpha one first, so the result is picture * alpha over output * (1 - alpha).
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    float gAlpha;
    uint gOpaque;
};

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> over = KAMATA_HEAP(Tex2DFloat4, gHeapBase + OVERLAY_SLOT_PICTURE);
    float4 colour = over.Load(int3(int2(position.xy), 0));
    if (gOpaque != 0) colour.a = 1.0;
    return colour * gAlpha;
}

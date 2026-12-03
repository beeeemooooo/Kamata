// A premultiplied picture over the scene's colour (render-post.md 4a): the pipeline's blend is (one, one minus source alpha), so the colour the picture holds is added to what it lets through; the shader only reads it.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
};

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> over = KAMATA_HEAP(Tex2DFloat4, gHeapBase + OVERLAY_SLOT_PICTURE);
    return over.Load(int3(int2(position.xy), 0));
}

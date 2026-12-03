// The glow of the logo's field (docs/behaviour/render-logo.md 2, D505): the nine copies of the picture before, laid over the black picture one after another, each keeping `floor(difference * weight / 128)`.
// It is `foldGlow` of src/render/logo_pass/plan/logo_glow.h written again for the GPU: the same offsets and order (logo_layout.h), the same conversions (`gameAlphaOfChannel`, `channelOfGameAlpha`, `byteOfUnit`),
// a shift that rounds down. Nothing is blended by the pipeline: the pixel is the fold, and `render_logo_pass_gpu` compares it with the CPU's exactly.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/logo_pass/logo_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gPicture;       // descriptor set entry of the picture before
    uint gScaleX;        // picture pixels per field pixel across
    uint gScaleY;        // and down
    uint gWidth;         // the picture's size
    uint gHeight;
    uint gVertexAlpha;   // the copies' vertex alpha byte
    uint gPadding;
};

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    static const int kOffset[2 * LOGO_GLOW_COPIES] = LOGO_GLOW_OFFSETS;
    Texture2D<float4> before = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + gPicture));
    const int2 pixel = int2(position.xy);
    int3 colour = int3(0, 0, 0);
    int weight = 0;
    [unroll]
    for (int copy = 0; copy < LOGO_GLOW_COPIES; ++copy) {
        const int2 source = pixel - int2(kOffset[2 * copy], kOffset[2 * copy + 1]) * int2(gScaleX, gScaleY);
        if (any(source < 0) || any(source >= int2(gWidth, gHeight))) continue;   // the copy is a whole field shifted: it does not cover the edge
        const int4 texel = int4(floor(before.Load(int3(source, 0)) * 255.0 + 0.5));   // `byteOfUnit`
        const int alpha = (texel.a * LOGO_ALPHA_ONE + 127) / 255;                      // `gameAlphaOfChannel`: the picture's alpha channel holds 0x80 as 255
        weight = min(LOGO_ALPHA_ONE, (alpha * int(gVertexAlpha)) >> LOGO_ALPHA_SHIFT);
        colour = clamp(colour + (((texel.rgb - colour) * weight) >> LOGO_ALPHA_SHIFT), 0, 255);   // an arithmetic shift: a negative difference rounds down
    }
    return float4(float3(colour) / 255.0, float((weight * 255 + LOGO_ALPHA_ONE / 2) / LOGO_ALPHA_ONE) / 255.0);   // `channelOfGameAlpha`, written as the byte nearest it
}

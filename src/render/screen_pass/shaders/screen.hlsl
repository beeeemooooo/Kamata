// The picture of a screen outside the race (docs/behaviour/render-screen.md): one instance per primitive of a `ScreenDraw`, six vertices each (two triangles of a strip of four corners), read from a
// structured buffer. The corners are in the game's screen of 640 x 448; the picture drawn into is that screen times a whole number. The pixel shader gives the straight colour and alpha the game's
// draw would; the blend state is the game's.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/screen_pass/screen_layout.h"

struct GpuCorner {
    float4 place;    // x, y on the screen; s, t of the texture coordinate
    float4 depth;    // q of the texture coordinate; the rest unused
    float4 colour;   // straight colour and alpha (1 is the chip's 0x80)
};
struct GpuQuad {
    GpuCorner corners[4];
    uint image;      // descriptor set entry of the picture to read, or SCREEN_NO_IMAGE
    uint flags;
    uint pad0, pad1;
};

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gFirstItem;
    float gScale;    // picture pixels per screen pixel
    float gPictureWidth;
    float gPictureHeight;
};
StructuredBuffer<GpuQuad> gQuads : register(t0);

struct VsOut {
    float4 position : SV_Position;
    noperspective float3 stq : TEXCOORD0;
    noperspective float4 colour : COLOR0;
    nointerpolation uint image : IMAGE0;
    nointerpolation uint flags : FLAGS0;
};

VsOut main_vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    static const uint kCorner[6] = {0, 1, 2, 2, 1, 3};
    const GpuQuad quad = gQuads[gFirstItem + instance];
    const GpuCorner corner = quad.corners[kCorner[vertex]];
    const float2 pixel = corner.place.xy * gScale;
    VsOut o;
    o.position = float4(pixel.x / gPictureWidth * 2.0 - 1.0, 1.0 - pixel.y / gPictureHeight * 2.0, 0.0, 1.0);
    o.stq = float3(corner.place.zw, corner.depth.x);
    o.colour = corner.colour;
    o.image = quad.image;
    o.flags = quad.flags;
    return o;
}

float4 main_ps(VsOut i) : SV_Target0
{
    float4 colour = i.colour;
    if (i.image != SCREEN_NO_IMAGE) {
        Texture2D<float4> picture = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + i.image));
        const float2 uv = i.stq.xy / i.stq.z;
        const bool smooth = (i.flags & SCREEN_FLAG_LINEAR) != 0;
        const bool tiled = (i.flags & SCREEN_FLAG_REPEAT) != 0;
        float4 texel;
        if (smooth) {
            texel = tiled ? picture.SampleLevel(gLinearWrap, uv, 0) : picture.SampleLevel(gLinearClamp, uv, 0);
        } else {
            texel = tiled ? picture.SampleLevel(gPointWrap, uv, 0) : picture.SampleLevel(gPointClamp, uv, 0);
        }
        if (i.image == SCREEN_SLOT_DRAWN) texel.a = 1.0;   // the bars' texture alpha is not used (the register's TCC is 0): the primitive's alpha alone
        colour *= texel;
    }
    if ((i.flags & SCREEN_FLAG_MULTIPLY) != 0) {
        // What is under the primitive times the alpha, which may be above one: the blend is (under * colour + under * alpha), so the part above one rides in the colour.
        const float factor = colour.a;
        return float4(saturate(factor - 1.0).xxx, saturate(factor));
    }
    return colour;
}

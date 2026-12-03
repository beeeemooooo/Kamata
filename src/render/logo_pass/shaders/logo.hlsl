// The Namco logo's picture (docs/behaviour/render-logo.md): one instance per primitive (a rectangle or a triangle), six vertices each, read from a structured buffer.
// The logo is drawn in the game's field of 640 x 224 pixels; the picture it is drawn into is the 640 x 448 screen times a whole number k (each field pixel is k columns and 2k rows), so
// the root constants carry the factors that take a field place to the picture's pixels. The pixel shader gives the straight colour and alpha the game's draw would; the blend state is the
// game's (added by the alpha, or over by it) and the alpha channel is replaced by the source's, as the chip writes it.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/logo_pass/logo_layout.h"

struct GpuPrim {
    float2 p0, p1;
    float4 uv;       // u0, v0, u1, v1 across the rectangle (a rectangle with an image)
    float4 colour;   // straight colour and alpha: a texture's colour is multiplied by it
    float spare0;    // fills the record to 64 bytes, unread
    uint kind;
    uint image;      // descriptor set entry of the picture to sample, or LOGO_NO_IMAGE
    uint spare1;
};

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gFirstItem;
    float gScaleX;   // picture pixels per field pixel across
    float gScaleY;   // and down (two rows of the screen for a field line)
    float gPictureWidth;
    float gPictureHeight;
};
StructuredBuffer<GpuPrim> gPrims : register(t0);

struct VsOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float4 colour : COLOR0;
    nointerpolation uint image : IMAGE0;
};

float4 toClip(float2 field)
{
    const float2 pixel = field * float2(gScaleX, gScaleY);
    return float4(pixel.x / gPictureWidth * 2.0 - 1.0, 1.0 - pixel.y / gPictureHeight * 2.0, 0.0, 1.0);
}

VsOut main_vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    static const float2 kCorner[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 0), float2(1, 1), float2(0, 1)};
    const GpuPrim p = gPrims[gFirstItem + instance];
    const float2 corner = kCorner[vertex];
    float2 at;
    if (p.kind == LOGO_KIND_TRIANGLE) {
        at = vertex == 0 ? p.p0 : (vertex == 1 ? p.p1 : float2(p.uv.x, p.uv.y));   // the other three vertices repeat the last: no area
    } else {
        at = lerp(p.p0, p.p1, corner);
    }
    VsOut o;
    o.position = toClip(at);
    o.uv = (p.kind == LOGO_KIND_TRIANGLE) ? float2(0.0, 0.0) : float2(lerp(p.uv.x, p.uv.z, corner.x), lerp(p.uv.y, p.uv.w, corner.y));
    o.colour = p.colour;
    o.image = p.image;
    return o;
}

float4 main_ps(VsOut i) : SV_Target0
{
    float4 colour = i.colour;
    if (i.image != LOGO_NO_IMAGE) {
        Texture2D<float4> picture = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + i.image));
        const float4 texel = picture.SampleLevel(gPointClamp, i.uv, 0);
        colour *= texel;   // the texture function is a modulate of the colour and of the alpha
    }
    return colour;
}

// The Namco logo's model (docs/behaviour/render-logo.md 4): the five parts of the wordmark as plate, drawn into the logo's picture with the game's own camera and its ambient light (the lights have no effect, D504).
// One instance of the draw is a part's triangles; the vertices are read from a structured buffer (three to a triangle, no index). The base pass lays black at alpha one over the plate and writes the depth (the
// game's strips sample a black patch); the environment pass adds the glass sphere's picture, read at the vertex's normal in the world and multiplied by the ambient weight, where the plate is the nearest thing
// (the depth test is "greater or equal" on the base's depth).
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/logo_pass/logo_layout.h"

struct ModelVertex {   // 24 bytes, `LogoModelVertex`
    float3 position;
    float3 normal;
};

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gFirstVertex;
    uint gImage;       // descriptor set entry of the sphere's picture
    uint gPadding;
    float gSin;        // the part's turn about the x axis
    float gCos;
    float gTranslateY;
    float gTranslateZ;
    float gScaleX;     // picture pixels per field pixel across and down, as logo.hlsl
    float gScaleY;
    float gPictureWidth;
    float gPictureHeight;
    float gFocal;
    float gYScale;
    float gCameraZ;
    uint gAmbientWeight;   // the vertex colour over 0x80: the game's light matrix is zero, so the light is the ambient alone (a whole weight: logo_model_draw.cpp refuses any other)
};
StructuredBuffer<ModelVertex> gVertices : register(t0);

struct VsOut {
    float4 position : SV_Position;
    float2 reflection : TEXCOORD0;
    float farSide : TEXCOORD1;   // 1 at a vertex whose normal does not face the camera: its triangle reads outside the picture (the game's per-vertex rule, interpolated)
};

VsOut main_vs(uint vertex : SV_VertexID)
{
    const ModelVertex v = gVertices[gFirstVertex + vertex];
    float3 p = float3(v.position.x, v.position.y * gCos - v.position.z * gSin, v.position.y * gSin + v.position.z * gCos);
    float3 n = float3(v.normal.x, v.normal.y * gCos - v.normal.z * gSin, v.normal.y * gSin + v.normal.z * gCos);
    p.y += gTranslateY;
    p.z += gTranslateZ;
    n = normalize(n);
    const float depth = max(p.z - gCameraZ, 1.0);   // the plate is 78 to 108 from the camera: the clamp only keeps a vertex behind it from dividing by zero or flipping
    const float2 field = float2(LOGO_FIELD_CENTRE_X + gFocal * p.x / depth, LOGO_FIELD_CENTRE_Y + gFocal * gYScale * p.y / depth);
    const float2 pixel = field * float2(gScaleX, gScaleY);
    VsOut o;
    o.position = float4(pixel.x / gPictureWidth * 2.0 - 1.0, 1.0 - pixel.y / gPictureHeight * 2.0, 1.0 / depth, 1.0);
    o.reflection = n.xy;
    o.farSide = n.z < 0.0 ? 0.0 : 1.0;
    return o;
}

float4 main_base_ps(VsOut i) : SV_Target0
{
    return float4(0, 0, 0, 1);   // the base list lays the patch's black texel over the plate at alpha 0x80 (ALPHA 0x44) and writes the depth
}

float4 main_environment_ps(VsOut i) : SV_Target0
{
    Texture2D<float4> sphere = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + gImage));
    const float2 at = i.farSide > 0.0 ? float2(0.0, 0.0) : (i.reflection + 1.0) * 0.5;
    const float4 texel = sphere.SampleLevel(gLinearClamp, at, 0);
    // The texel times the vertex colour is rounded down to the byte (D505: the glow keeps what this adds, so the level the plate settles at depends on it); the alpha written is the texel's (the vertex alpha is 0x80).
    return float4(float3((uint3(floor(texel.rgb * 255.0 + 0.5)) * gAmbientWeight) >> LOGO_ALPHA_SHIFT) / 255.0, texel.a);   // `modulateByte`
}

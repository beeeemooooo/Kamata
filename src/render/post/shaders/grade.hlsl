// The opening cinematic's colour grade (docs/behaviour/cinematic.md 3.6; the game's 0x2478C0): each colour channel goes through the tone curve (the game reads the frame's bytes as an 8-bit picture through a 256-entry
// palette), then three colour words mix the curved channels into the output, added and held to one. `grade_ps` draws the graded colour into the scratch picture; `copy_ps` puts it back over the scene colour,
// leaving the alpha as it is (the pipeline's write mask).
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gCurveOn;
    float gCurveA;
    float gCurveB;
    float4 gMix0;    // what the curved red adds to the output's red, green and blue
    float4 gMix1;
    float4 gMix2;
    float gFlashAdd;   // the cinematic's flashes, in the picture before the curve: added white, then the lerp towards white
    float gFlashMix;
    float2 gPad;
};

// The game's table: the cubic of the byte over 255, times 255, cut to a whole number (0x247DE0). The picture's channel is rounded to a byte first, as the original's was one.
float curved(float value)
{
    const float index = floor(saturate(value) * 255.0 + 0.5);
    if (gCurveOn == 0) return index / 255.0;
    const float s = index / 255.0;
    const float r = 1.0 - s;
    const float v = s * s * s + gCurveA * s * r * r + gCurveB * s * s * r;
    return clamp(floor(v * 255.0), 0.0, 255.0) / 255.0;
}

float4 grade_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> colour = KAMATA_HEAP(Tex2DFloat4, gHeapBase + GRADE_SLOT_COLOUR);
    float4 c = colour.Load(int3(int2(position.xy), 0));
    c.rgb = saturate(c.rgb + gFlashAdd);
    c.rgb = c.rgb + (1.0 - c.rgb) * gFlashMix;
    const float3 mixed = curved(c.r) * gMix0.xyz + curved(c.g) * gMix1.xyz + curved(c.b) * gMix2.xyz;
    return float4(saturate(mixed), c.a);
}

float4 copy_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> scratch = KAMATA_HEAP(Tex2DFloat4, gHeapBase + GRADE_SLOT_SCRATCH);
    return scratch.Load(int3(int2(position.xy), 0));
}

// The depth of field of the race-start flyover and the cinematics (docs/behaviour/depth-of-field.md 4): the pixel shaders of the one pass. `mask_ps` writes the alpha of the scene colour: the alpha of the last
// band the pixel's depth passes (the far bands' pass where the depth is below theirs, the near bands' where it is at least theirs; the depth is reversed: 1 at the near plane). Each round trip then blurs the
// picture as the original does, **on the original's grid**: `down_ps` averages the picture into a small picture whose texel is one pixel of the original's field (`gCell`, in render pixels, at least one),
// `blur_ps` blurs that by the original's kernel (3 x 3 taps, weights 1 2 1 in each axis over 16, at `gStep` of its texels: one texel, or the original's spacing when that is below one render pixel, read
// bilinearly), and `up_ps` reads it back at the picture's size, bilinearly, and blends it over the picture by the mask: `blur * mask + picture * (1 - mask)` (the pipeline's blend: destination alpha), the alpha
// left as it is. The blur's own cost does not grow with the resolution (the down and up draws still touch every pixel), and a picture many times the original's size is blurred as the original's is, not
// copied (playtest 4, 4). On an axis whose cell is one pixel (a column at most 480 rows high, a field row at most 224: at 448 rows only the columns) the grid is the picture along it and the kernel is the
// original's three bilinear taps at its spacing (the same arithmetic; the rounding to the 16-bit picture between the axes of the old two-pass kernel is not kept). An empty cell (a last cell of less than half
// a pixel) holds the pixel at its start, clamped to the picture (dof_grid.h).
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gFarCount;
    uint gNearCount;
    uint gPad;
    float4 gFarDepth;
    float4 gNearDepth;
    float4 gFarAlpha;
    float4 gNearAlpha;
    float4 gCellStep;   // x, y: one texel of the small picture in render pixels (gCell); z, w: the kernel's spacing in its texels (gStep)
    uint4 gSmall;       // x, y: the small picture's size in texels (it is drawn into the top-left of its textures); z, w: unused
};

float4 mask_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + DOF_SLOT_DEPTH);
    const float d = depth.Load(int3(int2(position.xy), 0));
    float alpha = 0.0;
    for (uint i = 0; i < gFarCount; ++i) {
        if (d < gFarDepth[i]) alpha = gFarAlpha[i];
    }
    for (uint j = 0; j < gNearCount; ++j) {
        if (d >= gNearDepth[j]) alpha = gNearAlpha[j];
    }
    return float4(0.0, 0.0, 0.0, alpha);
}

// A bilinear read of `picture` at `at` (texel units, the centre of texel (x, y) at (x + 0.5, y + 0.5)), the edge clamped to `last`.
float3 bilinear(Texture2D<float4> picture, float2 at, int2 last)
{
    const float2 f = at - 0.5;
    const int2 base = int2(floor(f));
    const float2 t = f - float2(base);
    const float3 a = picture.Load(int3(clamp(base, int2(0, 0), last), 0)).rgb;
    const float3 b = picture.Load(int3(clamp(base + int2(1, 0), int2(0, 0), last), 0)).rgb;
    const float3 c = picture.Load(int3(clamp(base + int2(0, 1), int2(0, 0), last), 0)).rgb;
    const float3 e = picture.Load(int3(clamp(base + int2(1, 1), int2(0, 0), last), 0)).rgb;
    return lerp(lerp(a, b, t.x), lerp(c, e, t.x), t.y);
}

// The small picture's texel: the mean of the render pixels whose centres fall in its cell.
float4 down_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> colour = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_SLOT_COLOUR);
    uint w, h;
    colour.GetDimensions(w, h);
    const float2 cell = gCellStep.xy;
    const float2 from = floor(position.xy - 0.5) * cell, to = from + cell;
    const int2 first = int2(ceil(from - 0.5)), end = min(int2(ceil(to - 0.5)), int2(w, h));
    float3 sum = float3(0.0, 0.0, 0.0);
    float count = 0.0;
    for (int y = first.y; y < end.y; ++y) {
        for (int x = first.x; x < end.x; ++x) {
            sum += colour.Load(int3(x, y, 0)).rgb;
            count += 1.0;
        }
    }
    return float4(count > 0.0 ? sum / count : colour.Load(int3(clamp(first, int2(0, 0), int2(w, h) - 1), 0)).rgb, 1.0);
}

float4 blur_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> grid = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_SLOT_GRID);
    const int2 last = int2(gSmall.xy) - 1;
    const float weights[3] = {0.25, 0.5, 0.25};
    float3 sum = float3(0.0, 0.0, 0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) sum += weights[x + 1] * weights[y + 1] * bilinear(grid, position.xy + float2(x, y) * gCellStep.zw, last);
    }
    return float4(sum, 1.0);
}

float4 up_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> blurred = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_SLOT_BLURRED);
    return float4(bilinear(blurred, position.xy / gCellStep.xy, int2(gSmall.xy) - 1), 0.0);
}

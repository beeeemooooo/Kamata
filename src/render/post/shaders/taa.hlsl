// The temporal resolve (docs/behaviour/render-post.md 3): this frame's jittered samples and the last resolved picture, reprojected by the motion vectors
// and held inside the current neighbourhood, blended with a weight the reactive mask lowers. Display-encoded colour throughout (PLAN 6.2: the blends are
// done in the game's space), the neighbourhood in YCoCg so that the clip follows the picture's luma.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gWidth;
    uint gHeight;
    uint gHistoryValid;
    uint gHistoryRead;
    float gJitterX;
    float gJitterY;
    float gFeedback;
    float gClipSigma;
};

float3 toYCoCg(float3 c)
{
    return float3(0.25 * c.r + 0.5 * c.g + 0.25 * c.b, 0.5 * c.r - 0.5 * c.b, -0.25 * c.r + 0.5 * c.g - 0.25 * c.b);
}

float3 fromYCoCg(float3 c)
{
    const float t = c.x - c.z;
    return float3(t + c.y, c.x + c.z, t - c.y);
}

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> colour = KAMATA_HEAP(Tex2DFloat4, gHeapBase + TAA_SLOT_COLOUR);
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + TAA_SLOT_DEPTH);
    Texture2D<float2> motion = KAMATA_HEAP(Tex2DFloat2, gHeapBase + TAA_SLOT_MOTION);
    Texture2D<float> reactive = KAMATA_HEAP(Tex2DFloat, gHeapBase + TAA_SLOT_REACTIVE);

    const int2 size = int2(gWidth, gHeight);
    const int2 pixel = int2(position.xy);
    if (gHistoryValid == 0)
        return float4(colour.Load(int3(pixel, 0)).rgb, 1.0);   // nothing to blend: the picture is what was drawn

    // The 3 x 3 neighbourhood: the colour's mean and spread (for the clip), the colour filtered to where the unjittered pixel's centre is (a surface that
    // would sit at P unjittered was drawn at P + jitter, so a neighbour at offset d is that far from the centre), the nearest surface (the largest depth:
    // reversed-Z) whose vector is the pixel's, and the mask's largest value.
    const float2 jitter = float2(gJitterX, gJitterY);
    float3 sum = 0.0, mean = 0.0, meanSquare = 0.0;
    float weightSum = 0.0, reactiveMax = 0.0;
    float nearest = depth.Load(int3(pixel, 0));   // a tie keeps the pixel's own vector
    int2 nearestAt = pixel;
    [unroll] for (int dy = -1; dy <= 1; ++dy) {
        [unroll] for (int dx = -1; dx <= 1; ++dx) {
            const int2 at = clamp(pixel + int2(dx, dy), int2(0, 0), size - 1);
            const float3 c = colour.Load(int3(at, 0)).rgb;
            const float3 y = toYCoCg(c);
            mean += y;
            meanSquare += y * y;
            const float2 d = float2(dx, dy) - jitter;
            const float w = exp(-2.29 * dot(d, d));
            sum += c * w;
            weightSum += w;
            const float z = depth.Load(int3(at, 0));
            if (z > nearest) {
                nearest = z;
                nearestAt = at;
            }
            reactiveMax = max(reactiveMax, reactive.Load(int3(at, 0)));
        }
    }
    const float3 current = sum / weightSum;
    mean /= 9.0;
    const float3 spread = sqrt(max(meanSquare / 9.0 - mean * mean, 0.0));

    const float2 uv = (float2(pixel) + 0.5) / float2(size);
    const float2 historyUv = uv + motion.Load(int3(nearestAt, 0));
    const bool inside = all(historyUv >= 0.0) && all(historyUv <= 1.0);
    Texture2D<float4> history = KAMATA_HEAP(Tex2DFloat4, gHeapBase + TAA_SLOT_HISTORY + gHistoryRead);
    float3 past = toYCoCg(history.SampleLevel(gLinearClamp, historyUv, 0).rgb);

    // Held inside the box of mean +- sigma * spread: towards the mean along the line from it, so the hue is kept.
    const float3 extent = max(gClipSigma * spread, 1.0e-4);
    const float3 offset = past - mean;
    const float3 ratio = abs(offset) / extent;
    past = mean + offset / max(max(ratio.x, max(ratio.y, ratio.z)), 1.0);

    const float weight = inside ? gFeedback * (1.0 - reactiveMax) : 0.0;
    return float4(max(lerp(current, fromYCoCg(past), weight), 0.0), 1.0);
}

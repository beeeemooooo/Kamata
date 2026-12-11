// The depth of field's round trips folded onto the grid (ours, K13 round 9; every backend since the PC's A/B, owner 2026-12-09; docs/behaviour/depth-of-field.md 4.1). The game's round trip
// is `P' = P + m (U(B(D(P))) - P)` at every pixel: D the mean over a grid cell, B the blur, U the bilinear read back, m the pixel's mask, the same in every trip. A trip of 2 to 4 is two full-screen draws each.
// Here the picture is read once and written once, whatever the trips:
//   * `fold_down_ps` (the first trip's down draw): the cell's mean D(P0), and in its alpha the cell's mask when every pixel of the cell has that one mask (-1 when they differ, or the cell is empty);
//   * `fold_blur_ps`: the blur of a grid picture (`gSmall.z` its slot) by the game's 1 2 1 / 4 kernel;
//   * `fold_ps` (trips 2 on, on the grid): the mean of the picture the trips before left, D(P_k). For a cell of one mask it is `(1 - m) D(P_k-1) + m D(U(G_k-1))` (the mean and U are linear: D(U(G)) is the
//     cell's sum of U's bilinear weights, by axis, over the three texels around it). For any other cell it is worked out at its pixels: P_k from the picture, the mask and the blurred grids of the trips before
//     (each step held to the 16-bit float the picture keeps), then their mean;
//   * `fold_band_ps` (once a band, on the grid): S_b = sum over j of m (1 - m)^(N-1-j) G_j with the band's mask m (U is linear and the factors are the pixel's: U(S_b) is the trips' sum at a pixel of the band);
//   * `fold_up_ps`: P_N = (1 - m)^N P0 + U(S_b) for the pixel's band b, drawn with the blend `source + picture * source alpha`, the alpha left (1 - m)^N (nothing after the depth of field reads it); a pixel of
//     no band (the mask 0) keeps its colour.
// Not the same arithmetic as the round trips: the picture between trips is not held to 16 bits (in the one-mask cells' means and in the last draw), and S_b is.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/post/dof_fold_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gFarCount;
    uint gNearCount;
    uint gTrip;         // fold_ps: the trip whose mean is worked out (1 on); fold_up_ps: the number of trips
    float4 gFarDepth;
    float4 gNearDepth;
    float4 gFarAlpha;
    float4 gNearAlpha;
    float4 gCellStep;   // x, y: one texel of the grid in render pixels; z, w: the kernel's spacing in its texels
    uint4 gSmall;       // x, y: the grid's size in texels; z: the slot the draw reads (fold_blur_ps: the grid to blur; fold_ps: the trip before's mean); w: fold_band_ps's band (1 to 8)
};

// The band whose mask a depth takes (the game's mask, depth-of-field.md 4: the last far band it is below, then the last near band it reaches): 0 for none, 1 to 4 the far bands, 5 to 8 the near ones.
uint bandOf(float d)
{
    uint band = 0;
    for (uint i = 0; i < gFarCount; ++i) {
        if (d < gFarDepth[i]) band = 1 + i;
    }
    for (uint j = 0; j < gNearCount; ++j) {
        if (d >= gNearDepth[j]) band = 5 + j;
    }
    return band;
}

// A band's mask, held to the 16-bit float the picture's alpha keeps (0 for none).
float alphaOf(uint band)
{
    const float alpha = band == 0 ? 0.0 : band <= 4 ? gFarAlpha[band - 1] : gNearAlpha[band - 5];
    return f16tof32(f32tof16(alpha));
}

float maskOf(float d) { return alphaOf(bandOf(d)); }

// Whether a band's edge lies between two depths (`lo` <= `hi`): a depth at or above the edge and one below it.
bool edgeBetween(float lo, float hi)
{
    bool edge = false;
    for (uint i = 0; i < gFarCount; ++i) edge = edge || (lo < gFarDepth[i] && gFarDepth[i] <= hi);
    for (uint j = 0; j < gNearCount; ++j) edge = edge || (lo < gNearDepth[j] && gNearDepth[j] <= hi);
    return edge;
}

float3 round16(float3 v) { return f16tof32(f32tof16(v)); }

// The bilinear read of a grid picture at `at` (its texels), the edge clamped to `last`.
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

// The render pixels of the cell of grid texel `position` : [first, end).
void cellOf(float2 position, uint w, uint h, out int2 first, out int2 end)
{
    const float2 from = floor(position - 0.5) * gCellStep.xy, to = from + gCellStep.xy;
    first = int2(ceil(from - 0.5));
    end = min(int2(ceil(to - 0.5)), int2(w, h));
}

Texture2D<float4> blurredOf(uint trip) { return KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_FOLD_SLOT_BLURRED + trip); }

// down_lean_ps's mean (the same sum in the same order), and the cell's one mask or -1.
float4 fold_down_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> colour = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_FOLD_SLOT_COLOUR);
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + DOF_FOLD_SLOT_DEPTH);
    uint w, h;
    colour.GetDimensions(w, h);
    int2 first, end;
    cellOf(position.xy, w, h, first, end);
    float3 sum = float3(0.0, 0.0, 0.0);
    float count = 0.0;
    if (end.x - first.x <= 8) {
        for (int y = first.y; y < end.y; y += 4) {
            float3 v[32];
            [unroll] for (int r = 0; r < 4; ++r) {
                [unroll] for (int k = 0; k < 8; ++k) v[r * 8 + k] = colour.Load(int3(min(first.x + k, end.x - 1), min(y + r, end.y - 1), 0)).rgb;
            }
            [unroll] for (int r = 0; r < 4; ++r) {
                [unroll] for (int k = 0; k < 8; ++k) {
                    const bool inside = first.x + k < end.x && y + r < end.y;
                    sum = inside ? sum + v[r * 8 + k] : sum;
                    count = inside ? count + 1.0 : count;
                }
            }
        }
    } else {
        for (int y = first.y; y < end.y; ++y) {
            for (int xb = first.x; xb < end.x; xb += 8) {
                float3 v[8];
                [unroll] for (int k = 0; k < 8; ++k) v[k] = colour.Load(int3(min(xb + k, end.x - 1), y, 0)).rgb;
                [unroll] for (int k = 0; k < 8; ++k) {
                    const bool inside = xb + k < end.x;
                    sum = inside ? sum + v[k] : sum;
                    count = inside ? count + 1.0 : count;
                }
            }
        }
    }
    // The cell's depths' least and most (eight loads at a time, as the colour's): one mask when no band's edge lies between them.
    float lo = 1e30, hi = -1e30;
    for (int my = first.y; my < end.y; ++my) {
        for (int mb = first.x; mb < end.x; mb += 8) {
            float d[8];
            [unroll] for (int k = 0; k < 8; ++k) d[k] = depth.Load(int3(min(mb + k, end.x - 1), my, 0));
            [unroll] for (int k = 0; k < 8; ++k) {
                lo = min(lo, d[k]);
                hi = max(hi, d[k]);
            }
        }
    }
    const float one = count > 0.0 && !edgeBetween(lo, hi) ? maskOf(lo) : -1.0;
    return float4(count > 0.0 ? sum / count : colour.Load(int3(clamp(first, int2(0, 0), int2(w, h) - 1), 0)).rgb, one);
}

float4 fold_blur_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> grid = KAMATA_HEAP(Tex2DFloat4, gHeapBase + gSmall.z);
    const int2 last = int2(gSmall.xy) - 1;
    const float weights[3] = {0.25, 0.5, 0.25};
    float3 sum = float3(0.0, 0.0, 0.0);
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) sum += weights[x + 1] * weights[y + 1] * bilinear(grid, position.xy + float2(x, y) * gCellStep.zw, last);
    }
    return float4(sum, 1.0);
}

// The weights U's bilinear read gives the texels c - 1, c and c + 1 of one axis, summed over the cell's pixels [first, end) of that axis (the texel indices clamped to [0, last]).
float3 axisWeights(int first, int end, int c, int last, float cell)
{
    float3 w = float3(0.0, 0.0, 0.0);
    for (int x = first; x < end; ++x) {
        const float f = (float(x) + 0.5) / cell - 0.5;
        const int base = int(floor(f));
        const float t = f - float(base);
        const int i0 = clamp(clamp(base, 0, last) - c + 1, 0, 2), i1 = clamp(clamp(base + 1, 0, last) - c + 1, 0, 2);
        w += float3(i0 == 0, i0 == 1, i0 == 2) * (1.0 - t) + float3(i1 == 0, i1 == 1, i1 == 2) * t;
    }
    return w;
}

float4 fold_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> colour = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_FOLD_SLOT_COLOUR);
    Texture2D<float4> down = KAMATA_HEAP(Tex2DFloat4, gHeapBase + DOF_FOLD_SLOT_DOWN);
    uint w, h;
    colour.GetDimensions(w, h);
    const int2 c = int2(position.xy);
    const int2 last = int2(gSmall.xy) - 1;
    int2 first, end;
    cellOf(position.xy, w, h, first, end);
    const float one = down.Load(int3(c, 0)).a;
    if (one >= 0.0) {
        Texture2D<float4> before = KAMATA_HEAP(Tex2DFloat4, gHeapBase + gSmall.z);
        Texture2D<float4> blurred = blurredOf(gTrip - 1);
        const float3 wx = axisWeights(first.x, end.x, c.x, last.x, gCellStep.x), wy = axisWeights(first.y, end.y, c.y, last.y, gCellStep.y);
        float3 sum = float3(0.0, 0.0, 0.0);
        [unroll] for (int b = 0; b < 3; ++b) {
            [unroll] for (int a = 0; a < 3; ++a) sum += wx[a] * wy[b] * blurred.Load(int3(clamp(c + int2(a - 1, b - 1), int2(0, 0), last), 0)).rgb;
        }
        const float3 du = sum / (float(end.x - first.x) * float(end.y - first.y));
        return float4(before.Load(int3(c, 0)).rgb * (1.0 - one) + du * one, 1.0);
    }
    // A cell of more than one mask (or an empty one: the pixel at its start): the trips' pictures at its pixels.
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + DOF_FOLD_SLOT_DEPTH);
    const bool empty = end.x <= first.x || end.y <= first.y;
    const int2 from = empty ? clamp(first, int2(0, 0), int2(w, h) - 1) : first, to = empty ? from + 1 : end;
    float3 sum = float3(0.0, 0.0, 0.0);
    for (int y = from.y; y < to.y; ++y) {
        for (int x = from.x; x < to.x; ++x) {
            const float m = maskOf(depth.Load(int3(x, y, 0)));
            float3 p = colour.Load(int3(x, y, 0)).rgb;
            const float2 at = (float2(x, y) + 0.5) / gCellStep.xy;
            for (uint j = 0; j < gTrip; ++j) p = round16(bilinear(blurredOf(j), at, last) * m + p * (1.0 - m));
            sum += p;
        }
    }
    return float4(sum / (float(to.x - from.x) * float(to.y - from.y)), 1.0);
}

float4 fold_band_ps(float4 position : SV_Position) : SV_Target0
{
    const int2 c = int2(position.xy);
    const float m = alphaOf(gSmall.w);
    float3 sum = float3(0.0, 0.0, 0.0);
    for (uint j = 0; j < gTrip; ++j) sum = sum * (1.0 - m) + blurredOf(j).Load(int3(c, 0)).rgb * m;
    return float4(sum, 1.0);
}

float4 fold_up_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float> depth = KAMATA_HEAP(Tex2DFloat, gHeapBase + DOF_FOLD_SLOT_DEPTH);
    const uint band = bandOf(depth.Load(int3(int2(position.xy), 0)));
    if (band == 0) return float4(0.0, 0.0, 0.0, 1.0);   // the mask 0: the picture as it is
    const float m = alphaOf(band);
    float keep = 1.0;
    for (uint j = 0; j < gTrip; ++j) keep *= 1.0 - m;
    Texture2D<float4> sums = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + DOF_FOLD_SLOT_BAND + band - 1));
    return float4(bilinear(sums, position.xy / gCellStep.xy, int2(gSmall.xy) - 1), keep);
}

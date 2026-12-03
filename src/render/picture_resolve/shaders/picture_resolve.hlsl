// A picture of the game's screen to the output (docs/behaviour/render-screen.md 2): the box resample of the whole 640 x 448 screen times k (`boxResolve`), shown 4:3 and centred (letterboxed on an output narrower than 4:3, D202), black outside.
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/picture_resolve/picture_resolve_layout.h"
#define BOX_MAX_TAPS PICTURE_MAX_BOX_TAPS
#define BOX_LAYER_ROWS PICTURE_LAYER_ROWS
#define BOX_SHOWN_ROWS PICTURE_SHOWN_ROWS
#include "render/post/shaders/box_resolve.hlsli"

cbuffer Root : register(b0) {
    uint gPicture;        // the picture's place in the descriptor heap
    float gOutputWidth;
    float gOutputHeight;
    float gZoom;          // the screen fill (render/frontend/screen_fill.h): 1 and the middle line for the game's picture
    float gCentreLine;
};

float4 main_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> picture = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gPicture));
    // A filled picture is the resample onto an output `gZoom` times the size, of which this output is the part about the fill's centre line: the box filter stays the size of an output pixel.
    const float2 virtualSize = float2(gOutputWidth, gOutputHeight) * gZoom;
    const float2 offset = float2((virtualSize.x - gOutputWidth) * 0.5, virtualSize.y * (0.5 + (gCentreLine - PICTURE_LAYER_ROWS * 0.5) / PICTURE_LAYER_ROWS) - gOutputHeight * 0.5);
    const float4 shown = boxResolve(picture, position.xy + offset, virtualSize.x, virtualSize.y, PICTURE_WIDTH);
    return float4(shown.rgb, 1.0);
}

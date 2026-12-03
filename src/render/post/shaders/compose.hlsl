// The HUD over the resolved picture (docs/behaviour/render-post.md 4): the HUD target is premultiplied (its colour already holds its alpha), so the
// picture is the HUD's colour plus what it lets through of the scene. The scene is clamped to the display's range here, once.
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/post/post_layout.h"

cbuffer Root : register(b0) {
    uint gHeapBase;
    uint gPicture;    // 0 or 1: which of the two pictures; 0x100 set: read it left to right reversed (the rear mirror's view)
    uint gOriginX;    // where the picture sits in the target (a split screen's second view is below the first: K6 H1a); 0 and 0 for a picture that fills it
    uint gOriginY;
};

float4 main_ps(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> scene = KAMATA_HEAP(Tex2DFloat4, gHeapBase + COMPOSE_SLOT_PICTURE + (gPicture & COMPOSE_PICTURE_MASK));
    Texture2D<float4> hud = KAMATA_HEAP(Tex2DFloat4, gHeapBase + COMPOSE_SLOT_HUD);
    const int3 at = int3(int2(position.xy) - int2(gOriginX, gOriginY), 0);
    const float4 over = hud.Load(at);
    int3 from = at;
    if ((gPicture & COMPOSE_FLAG_MIRRORED) != 0) {
        uint width, height;
        scene.GetDimensions(width, height);
        from.x = int(width) - 1 - at.x;
    }
    return float4(saturate(over.rgb + saturate(scene.Load(from).rgb) * (1.0 - over.a)), 1.0);
}

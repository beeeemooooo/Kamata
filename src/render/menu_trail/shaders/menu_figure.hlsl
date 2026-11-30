// The main menu's silhouette (`0x2364F0`; render/frontend/menu_figure_draw.h): the posed figure's triangles drawn flat white into a picture cleared to transparent, a coverage mask. Every write is the same
// value, so the game's "first write of a pixel wins" needs no test here; the layer's quad composites the mask in the motion's colour at the fade's alpha, once per pixel.
cbuffer Root : register(b0) {
    float gScale;       // picture pixels per game screen pixel
    float gWidth;       // the picture's size in pixels
    float gHeight;
    float gOffsetX;     // added to every corner's x on the game's scale (the layer's margin)
};

StructuredBuffer<float2> gCorners : register(t0);

float4 figure_vs(uint id : SV_VertexID) : SV_Position
{
    const float2 pixel = (gCorners[id] + float2(gOffsetX, 0.0)) * gScale;
    return float4(pixel.x / gWidth * 2.0 - 1.0, 1.0 - pixel.y / gHeight * 2.0, 0.0, 1.0);
}

float4 figure_ps() : SV_Target0
{
    return float4(1.0, 1.0, 1.0, 1.0);
}

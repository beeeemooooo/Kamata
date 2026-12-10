// The 2D layer on the HUD target (docs/behaviour/render-layer2d.md): one instance per quad, two triangles each, read from a structured buffer by instance. The layer's space is
// the game's 640 x 448 screen; its height is the output's and its width four thirds of that, centred in the output's width (render-layer2d.md 2). A quad is turned about its pivot, clockwise on the
// screen (y down). The pixel shader gives the straight colour and alpha; the blend state premultiplies (render-post.md 4).
#include "rhi/shaders/rhi_heap.hlsli"
#include "rhi/shaders/rhi_samplers.hlsli"
#include "render/hud_pass/hud_pass_layout.h"
#define BOX_MAX_TAPS HUDPASS_MAX_BOX_TAPS
#define BOX_LAYER_ROWS HUDPASS_LAYER_HEIGHT
#define BOX_SHOWN_ROWS HUDPASS_SHOWN_ROWS
#include "render/post/shaders/box_resolve.hlsli"

struct GpuQuad {
    float x, y, width, height;
    float u0, v0, u1, v1;
    float angle, pivotX, pivotY;
    uint texture;
    float4 colour;
    uint filter;
    float alphaRef;   // Layer2d version 7: pixels whose alpha (in the chip's steps, 0x80 opaque) exceeds it are discarded; negative, no test
    float pad1, pad2;
};

cbuffer Root : register(b0) {
    uint gHeapBase;
    float gOutputWidth;
    float gOutputHeight;
    uint gFirstItem;
    float gLayerWidth;   // the layer's virtual width (Layer2d::width)
};
StructuredBuffer<GpuQuad> gQuads : register(t0);

struct GpuTriangle {
    float2 p0, p1, p2;
    float4 colour0, colour1, colour2;
    float2 uv0, uv1, uv2;
    uint texture;   // HUDPASS_NO_TEXTURE: the corner colours alone
    uint filter;
    float pad0, pad1;
};
StructuredBuffer<GpuTriangle> gTriangles : register(t1);

struct VsOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    nointerpolation float4 colour : COLOR0;
    nointerpolation uint texture : TEXTURE0;
    nointerpolation uint filter : FILTER0;
    nointerpolation float alphaRef : ALPHAREF0;
};

// The layer's space (its width by 448) to the clip space of the layer target, which is the layer's own picture (a whole multiple of the space's size, rounded up in width: the pass draws the
// layer at the game's resolution, as the graphics chip did, and `main_ps_resolve` scales that picture to the output).
float4 toClip(float2 layer)
{
    const float scale = gOutputHeight / HUDPASS_LAYER_HEIGHT;
    const float2 pixel = layer * scale;
    return float4(pixel.x / gOutputWidth * 2.0 - 1.0, 1.0 - pixel.y / gOutputHeight * 2.0, 0.0, 1.0);
}

VsOut main_vs(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    static const float2 kCorner[6] = {float2(0, 0), float2(1, 0), float2(0, 1), float2(1, 0), float2(1, 1), float2(0, 1)};
    const GpuQuad q = gQuads[gFirstItem + instance];
    const float2 corner = kCorner[vertex];
    const float2 at = float2(q.x + corner.x * q.width, q.y + corner.y * q.height);
    const float2 d = at - float2(q.pivotX, q.pivotY);
    const float s = sin(q.angle), c = cos(q.angle);
    const float2 turned = float2(q.pivotX + d.x * c - d.y * s, q.pivotY + d.x * s + d.y * c);
    VsOut o;
    o.position = toClip(turned);
    o.uv = float2(lerp(q.u0, q.u1, corner.x), lerp(q.v0, q.v1, corner.y));
    o.colour = q.colour;
    o.texture = q.texture;
    o.filter = q.filter;
    o.alphaRef = q.alphaRef;
    return o;
}

float4 main_ps(VsOut i) : SV_Target0
{
    float4 colour = i.colour;
    if (i.texture != HUDPASS_NO_TEXTURE) {
        Texture2D<float4> sheet = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + HUDPASS_SLOT_TEXTURE + i.texture));
        colour *= (i.filter == HUDPASS_FILTER_POINT) ? sheet.SampleLevel(gPointClamp, i.uv, 0) : sheet.SampleLevel(gLinearClamp, i.uv, 0);   // one mip, and no derivative in a branch
    }
    // The chip's alpha test, "at most the reference", failing pixels discarded (Layer2d version 7): the alpha in the chip's steps.
    if (i.alphaRef >= 0.0 && round(colour.a * 128.0) > i.alphaRef) discard;
    return colour;
}

float4 main_ps_opaque(VsOut i) : SV_Target0
{
    return float4(main_ps(i).rgb, 1.0);
}

// The triangles of the layer (Triangle2d): one instance each, three vertices, the layer's space mapped as the quads are, the corners' colours shaded across (straight alpha). A textured triangle
// (layer version 4) multiplies its sheet, sampled at the interpolated corner coordinates, by that colour, as a quad does; an untextured one is the shaded colour as it was.
struct TriOut {
    float4 position : SV_Position;
    float4 colour : COLOR0;
    float2 uv : TEXCOORD0;
    nointerpolation uint texture : TEXTURE0;
    nointerpolation uint filter : FILTER0;
};

TriOut main_vs_triangle(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    const GpuTriangle t = gTriangles[gFirstItem + instance];
    const float2 at = vertex == 0 ? t.p0 : (vertex == 1 ? t.p1 : t.p2);
    TriOut o;
    o.position = toClip(at);
    o.colour = vertex == 0 ? t.colour0 : (vertex == 1 ? t.colour1 : t.colour2);
    o.uv = vertex == 0 ? t.uv0 : (vertex == 1 ? t.uv1 : t.uv2);
    o.texture = t.texture;
    o.filter = t.filter;
    return o;
}

float4 main_ps_triangle(TriOut i) : SV_Target0
{
    float4 colour = i.colour;
    if (i.texture != HUDPASS_NO_TEXTURE) {
        Texture2D<float4> sheet = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + HUDPASS_SLOT_TEXTURE + i.texture));
        colour *= (i.filter == HUDPASS_FILTER_POINT) ? sheet.SampleLevel(gPointClamp, i.uv, 0) : sheet.SampleLevel(gLinearClamp, i.uv, 0);   // one mip, and no derivative in a branch
    }
    return colour;
}

float4 main_ps_triangle_opaque(TriOut i) : SV_Target0
{
    return float4(main_ps_triangle(i).rgb, 1.0);
}

// Blend2d::Scale (layer version 6): under * (2 * a), a = the colour's alpha times the texture's. The pipeline's blend is source * under + under * source on the colour channels, so the colour written is a
// in all three (at most 1: the factor reaches 2) and the alpha channel is left as it is (its factors are zero and one).
float4 main_ps_scale(VsOut i) : SV_Target0
{
    const float a = saturate(main_ps(i).a);
    return float4(a, a, a, 0.0);
}

float4 main_ps_triangle_scale(TriOut i) : SV_Target0
{
    const float a = saturate(main_ps_triangle(i).a);
    return float4(a, a, a, 0.0);
}

// Blend2d::AddColour (layer version 7): colour + under with the alpha not in the blend (the chip's fixed factor of one); the colour (texture times the quad's) goes out as it is and the pipeline's
// blend is one, one on the colour channels with the alpha channel left as it was.
float4 main_ps_add(VsOut i) : SV_Target0
{
    return float4(main_ps(i).rgb, 0.0);
}

float4 main_ps_triangle_add(TriOut i) : SV_Target0
{
    return float4(main_ps_triangle(i).rgb, 0.0);
}

// The layer's picture to the HUD target (hud_scale.h): the picture (set entry 0) is the layer drawn at a whole multiple k of its grid, shown at the target's height with the width the layer's
// space has (`gLayerWidth / 480` of the height, the 640-wide screen being 4:3: the whole target for a layer built for the output's aspect, 4:3 in the middle for a 640 one), centred. Each
// output pixel takes the **box average** of the picture pixels it covers (the sharp-bilinear result for block-aligned art: a block border is one blend across the output pixel that
// straddles it, and no source pixel is skipped, so no seam appears at a ratio that is not a whole number). The picture is premultiplied as it was drawn, so the average is the
// right one; the target is cleared first and outside the shown width the footprint is outside the picture and counts as transparent. Here gOutputWidth and gOutputHeight are the
// HUD target's. `boxTaps` is `hudBoxTaps` of hud_scale.cpp.
float4 main_vs_resolve(uint id : SV_VertexID) : SV_Position
{
    const float2 corner = float2((id << 1) & 2, id & 2);
    return float4(corner * 2.0 - 1.0, 0.0, 1.0);
}

// The resample itself: `boxResolveShownLean`, the box resample with no array of weights.
float4 main_ps_resolve_lean(float4 position : SV_Position) : SV_Target0
{
    Texture2D<float4> layerPicture = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + HUDPASS_SLOT_TEXTURE));
    return boxResolveShownLean(layerPicture, position.xy, gOutputWidth, gOutputHeight, gLayerWidth, hudShownHeight(gOutputWidth, gOutputHeight, gLayerWidth));
}

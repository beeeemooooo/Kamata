// RAY-TRACED REFLECTIONS (K9 RT3, docs/status/k9/rt3.md). Included by scene.hlsl only when it is compiled with KAMATA_RT_REFLECT (the executor's own variant of the scene pipelines for the two environment passes, made only
// when ray-traced reflections are on): the off path's shader is not changed. In the environment pass of a car (paint and the window glass: both are the pass's surfaces) and of a scenery object, one mirror ray from the
// surface; on a hit the hit's colour as the game would draw it (below), on a miss the game's strip map, which the caller passes in. Needs scene.hlsl's MaterialGpu, LitGpu, `alphaTestPasses` and the samplers.
//
// What a hit is shaded as (the surface's own draw, the same arithmetic as scene.hlsl's main_ps, with the light and the fog at the hit):
//   - the course: the texel times the vertex colour (a decal: the texel), the fog of the game at the hit's depth;
//   - a car, a prop, a scenery part: the same, the vertex colour first multiplied by the object's own light (`LitGpu` of the instance: ambient plus the n.L of its lights) where the material is lit, and the table colour
//     (the car's or the props' `tints`) where the block takes one;
//   - the animated chains' picture: the row's material goes through the frame's map (`RT_SLOT_MATERIAL_MAP`).
// The sun and the local lights of RT2 are not traced again at a hit.
//
// The texture is read at one level, chosen from a ray cone (the width of the beam where it lands): the pixel's angle and the curvature of the paint (how fast the normal turns from pixel to pixel; a reflection doubles it) spread
// the beam over the ray's length, and the width over the triangle's uv per world unit gives the texel footprint, so that a far wall is read from a small mip and not from a speckle of its finest texels. A texture that has
// no mips of its own got them at load when reflections are on (`render::extendTextureMips`).
#include "rhi/shaders/rhi_heap.hlsli"
#include "render/raytrace/rt_layout.h"

#define RT_REFLECT_BIAS 1.5            // the ray starts this far along the surface's normal (the world's units)
#define RT_REFLECT_LENGTH 60000.0      // and goes this far
#define RT_MIN_COSINE 0.2              // a hit surface seen more edge on than this is read as if it were (the footprint stretches by 1 / cosine)
#define RT_SHARP_CONE 0.03             // the beam spread (radians PER PIXEL, so the same at 1080p and 2160p: a pixel is smaller at 2160p and the same car shows the full ray over more of itself) up to which the hit is shown whole ...
#define RT_BLUR_CONE 0.12              // ... and from which it is the game's strip map alone
#define RT_MAX_CURVATURE 0.5           // the most a pixel's normal is allowed to turn (radians): a creased silhouette is not a curved mirror

struct RtRowGpu
{
    int baseVertex;
    uint firstIndex;
    uint material;
    uint mesh;   // the mesh id in the low 24 bits, the item's table type in the high 8
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtRowGpu);

struct RtShadeGpu
{
    uint lit;
    uint3 padding;
    float4 tint[7];   // the table colours of the types 10 to 16 as the game's bytes (alpha over 128)
};
KAMATA_HEAP_DECLARE_STRUCTURED(RtShadeGpu);

struct RtSurface
{
    float2 uv;
    float4 colour;
    float3 normal;       // in the instance's own space
    float uvPerWorld;    // the triangle's texture coordinate per world unit (the texel density of the hit)
#ifdef KAMATA_RT_LIGHTING_HITS
    uint3 vertexIndex;   // the hit triangle's vertices in the scene's shared vertex buffer (and so in the baked light's stream)
    float3 weights;      // and the hit's barycentric weights over them
#endif
};

#ifdef KAMATA_RT_LIGHTING_HITS
// RT lighting (L2b): the direction of the ray whose hit is being shaded (the baked light's side is the one that faces back along it); set by `rtMirror` before it shades its hit.
static float3 gRtRay = float3(0, 0, -1);
#endif

// The hit triangle's interpolated uv, vertex colour and normal. A geometry row says where its triangles are in the scene's index buffer; the indices are relative to the mesh's first vertex (the row's baseVertex).
RtSurface rtSurfaceAt(uint rtBase, RtRowGpu row, uint primitive, float2 barycentrics)
{
    ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, rtBase + RT_SLOT_VERTICES);
    ByteAddressBuffer indices = KAMATA_HEAP(ByteBuffer, rtBase + RT_SLOT_INDICES);
    const uint first = (row.firstIndex + primitive * 3u) * 4u;
    const uint3 index = uint3(indices.Load(first), indices.Load(first + 4u), indices.Load(first + 8u));
    const float3 w = float3(1.0 - barycentrics.x - barycentrics.y, barycentrics.x, barycentrics.y);
    RtSurface s;
    s.uv = float2(0, 0);
    s.colour = float4(0, 0, 0, 0);
    s.normal = float3(0, 0, 0);
    float3 position[3];
    float2 uv[3];
    [unroll] for (uint k = 0; k < 3; ++k)
    {
        const uint at = uint(row.baseVertex + int(index[k])) * RT_VERTEX_BYTES;
        position[k] = asfloat(vertices.Load3(at));
        s.normal += asfloat(vertices.Load3(at + 12u)) * w[k];
        uv[k] = asfloat(vertices.Load2(at + 40u));
        s.colour += asfloat(vertices.Load4(at + 24u)) * w[k];
        s.uv += uv[k] * w[k];
    }
#ifdef KAMATA_RT_LIGHTING_HITS
    s.vertexIndex = uint3(uint(row.baseVertex + int(index.x)), uint(row.baseVertex + int(index.y)), uint(row.baseVertex + int(index.z)));
    s.weights = w;
#endif
    const float2 e0 = uv[1] - uv[0], e1 = uv[2] - uv[0];
    const float uvArea = abs(e0.x * e1.y - e0.y * e1.x);
    const float worldArea = length(cross(position[1] - position[0], position[2] - position[0]));
    s.uvPerWorld = worldArea > 1e-6 ? sqrt(uvArea / worldArea) : 0.0;
    return s;
}

// sampleTexture's wrap, region and crop rules with an explicit level of detail (a hit has no derivatives), read with the linear filter between levels whatever the material's own filter is (the game's point-sampled
// course textures are what makes a mirror speckle).
// The material is the hit's, so the texture differs from lane to lane: the index is marked non-uniform (Shader Model 6.5's heap arrays; without it a GPU may read one lane's texture for all).
float4 rtTap(MaterialGpu m, float2 uv, float level)
{
    Texture2D<float4> t = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + SCENE_TEXTURE_COLOUR(m.texture)));
    Texture2D<float4> a = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + SCENE_TEXTURE_ALPHA(m.texture)));   // (scene.hlsl's tapLevel)
    uint width, height, levels;
    t.GetDimensions(0, width, height, levels);
    const float2 stored = float2(width, height);
    const bool cropped = m.fullSize != 0u;
    const float2 size = cropped ? float2(m.fullSize & 0xFFFFu, m.fullSize >> 16) : stored;
    const float2 corner = float2(m.cropOrigin & 0xFFFFu, m.cropOrigin >> 16);
    const uint wraps[2] = {m.wrapU, m.wrapV};
    const uint regions[2] = {m.regionU, m.regionV};
    const bool allRepeat = m.wrapU == 0 && m.wrapV == 0;
    float2 coord = uv;
    for (uint axis = 0; axis < 2; ++axis)
    {
        const uint wrapMode = wraps[axis];
        const float texel = coord[axis] * size[axis];
        const float lo = float(regions[axis] & 0xFFFFu);
        const float hi = float(regions[axis] >> 16);
        if (wrapMode == 0 && !allRepeat)
            coord[axis] = frac(coord[axis]);
        else if (wrapMode == 2)
            coord[axis] = clamp(texel, lo + 0.5, hi + 0.5) / size[axis];
        else if (wrapMode == 3)
        {
            const uint whole = (uint(int(floor(texel))) & uint(lo)) | uint(hi);
            coord[axis] = (float(whole) + frac(texel)) / size[axis];
        }
    }
    coord = cropped ? (coord * size - corner) / stored : coord;
    return allRepeat ? tapLevel(t, a, gLinearWrap, coord, level) : tapLevel(t, a, gLinearClamp, coord, level);
}

// The texture over a footprint of `footprint` world units on a surface of `uvPerWorld` uv per unit: one tap at the level that matches (the texture's last level at most: the course's got a full chain at load).
float4 rtSampleTexture(MaterialGpu m, float2 uv, float footprint, float uvPerWorld)
{
    Texture2D<float4> t = KAMATA_HEAP(Tex2DFloat4, NonUniformResourceIndex(gHeapBase + SCENE_TEXTURE_COLOUR(m.texture)));   // (the hit's material: see rtTap; its size only)
    uint width, height, levels;
    t.GetDimensions(0, width, height, levels);
    const float2 size = m.fullSize != 0u ? float2(m.fullSize & 0xFFFFu, m.fullSize >> 16) : float2(width, height);
    const float texels = footprint * uvPerWorld * max(size.x, size.y);
    const float level = clamp(log2(max(texels, 1.0)), 0.0, float(levels - 1u));
    return rtTap(m, uv, level);
}

// What a hit is: its colour (not yet faded or fogged) and its alpha (the alpha test's).
struct RtShaded
{
    float3 rgb;
    float alpha;
};

// The hit as the surface's own draw would colour it. `kind`: RtKind (course 0, car 1, prop 2, scenery 3). `normal`: in the world. `footprint`: the beam's width where it lands, in the world's units.
RtShaded rtShadeHit(uint rtBase, uint kind, uint instance, RtRowGpu row, RtSurface s, float3 worldNormal, float footprint)
{
    StructuredBuffer<MaterialGpu> materials = KAMATA_HEAP(MaterialGpu, gHeapBase + SCENE_SLOT_MATERIALS);
    StructuredBuffer<uint> materialMap = KAMATA_HEAP(StructUint, rtBase + RT_SLOT_MATERIAL_MAP);   // the animated chains: the picture the frame draws the row's material as
    const MaterialGpu m = materials[materialMap[row.material]];
    const bool textured = (m.flags & MAT_TEXTURED) != 0;
    float4 base = s.colour;
    if (!textured && (m.passShade & PASS_COLOUR_OVER_255) != 0)
        base.rgb *= 128.0 / 255.0;
    if (kind != 0u)
    {
        // A car's, a prop's or a scenery part's block: the table colour where it takes one, then its own light (as main_ps does for a lit draw).
        StructuredBuffer<RtShadeGpu> shade = KAMATA_HEAP(RtShadeGpu, rtBase + RT_SLOT_SHADE);
        const RtShadeGpu sh = shade[instance];
        const uint tableType = row.mesh >> 24;
        float4 tint = float4(1, 1, 1, 1);
        if (tableType >= 10u && tableType <= 16u)
        {
            const float4 raw = sh.tint[tableType - 10u];
            tint = float4(raw.rgb / (textured ? 128.0 : 255.0), raw.a / 128.0);
        }
        if ((m.flags & MAT_PAINT) != 0)
            base = tint;
        else if ((m.flags & MAT_LIT) != 0)
            base.rgb *= tint.rgb;
        if ((m.flags & MAT_LIT) != 0 && sh.lit != 0xFFFFFFFFu)
        {
            StructuredBuffer<LitGpu> lits = KAMATA_HEAP(LitGpu, gHeapBase + SCENE_SLOT_LIT);
            const LitGpu c = lits[sh.lit];
            const float3 n = normalize(worldNormal);
            float3 brightness = c.ambient.xyz;
            for (uint k = 0; k < min(c.lightCount, 4u); ++k)
                brightness += max(dot(n, c.lightDirection[k].xyz), 0.0) * c.lightColour[k].xyz;
            base.rgb *= brightness;
        }
    }
    RtShaded r;
    if (!textured)
    {
        r.rgb = saturate(base.rgb);
        r.alpha = saturate(base.a);
        return r;
    }
    const float4 texel = rtSampleTexture(m, s.uv, footprint, s.uvPerWorld);
    const bool decal = (m.passShade & PASS_DECAL) != 0;
    const bool hasTextureAlpha = (m.passShade & PASS_TEXTURE_ALPHA) != 0;
#ifdef KAMATA_RT_LIGHTING_HITS
    if (kind == 0u && !decal && footprint > 0.0)   // (the alpha test's call, footprint 0, needs no light)
    {
        // RT lighting: a hit on a course surface the course pipeline draws is the texel times the class factor times the baked light of the side that faces the ray (the same as the course draw), not the game's vertex colour.
        StructuredBuffer<float> factors = KAMATA_HEAP(StructFloat, rtBase + RT_SLOT_FACTORS);
        const float factor = factors[materialMap[row.material]];
        if (factor > 0.0)
        {
            ByteAddressBuffer stream = KAMATA_HEAP(ByteBuffer, rtBase + RT_SLOT_LIGHT);
            ByteAddressBuffer vertices = KAMATA_HEAP(ByteBuffer, rtBase + RT_SLOT_VERTICES);
            float3 light = float3(0, 0, 0);
            [unroll] for (uint k = 0; k < 3; ++k)
            {
                const uint v = s.vertexIndex[k];
                const float3 n = asfloat(vertices.Load3(v * RT_VERTEX_BYTES + 12u));
                const uint side = dot(n, -gRtRay) >= 0.0 ? 0u : 1u;
                light += asfloat(stream.Load3(v * RT_LIGHT_STREAM_BYTES + side * 12u)) * s.weights[k];
            }
            r.rgb = saturate(texel.rgb * factor * light);
            r.alpha = hasTextureAlpha ? saturate(texel.a * base.a) : saturate(base.a);
            return r;
        }
    }
#endif
    r.rgb = decal ? texel.rgb : saturate(texel.rgb * base.rgb);
    r.alpha = hasTextureAlpha ? (decal ? texel.a : saturate(texel.a * base.a)) : saturate(base.a);
    return r;
}

// The same fog the course uses (main_ps): from the depth the frame says it starts at to the far one, by the view depth of the point (clip w). 1 is no fog; a material the game does not fog is 1.
float rtFogAmount(float3 world, MaterialGpu m)
{
    ByteAddressBuffer fc = KAMATA_HEAP(ByteBuffer, gHeapBase + SCENE_SLOT_FRAME);
    const float4 fog = asfloat(fc.Load4(FC_FOG));
    if (fog.z <= 0.5 || (m.flags & MAT_FOGGED) == 0)
        return 1.0;
    const float depth = abs(mul(float4(world, 1.0), loadMatrix(fc, FC_VIEW_PROJECTION)).w);   // (a hit behind the camera is as far as it is in front of it)
    return saturate((fog.y - depth) / max(fog.y - fog.x, 1e-3));
}

// One mirror ray from `origin` along `direction`, from a surface owned by `owner` (`rtOwnerOf`: its own car, or scenery part, is not a hit). The beam's width at distance t from the surface is `width0 + spread * t`. true on a hit: the colour (unfaded) and the fog's amount at the hit.
bool rtMirror(uint rtBase, float3 origin, float3 direction, uint owner, float width0, float spread, out float3 colour, out float fogAmount)
{
    RaytracingAccelerationStructure tlas = KAMATA_HEAP(Tlas, rtBase + RT_SLOT_TLAS);
    StructuredBuffer<RtRowGpu> rows = KAMATA_HEAP(RtRowGpu, rtBase + RT_SLOT_ROWS);
    StructuredBuffer<MaterialGpu> materials = KAMATA_HEAP(MaterialGpu, gHeapBase + SCENE_SLOT_MATERIALS);
    StructuredBuffer<uint4> info = KAMATA_HEAP(StructUint4, rtBase + RT_SLOT_INFO);
    StructuredBuffer<uint> materialMap = KAMATA_HEAP(StructUint, rtBase + RT_SLOT_MATERIAL_MAP);
    const uint ownerKind = owner >> 30, ownerObject = owner & 0xFFFFu, ownerPart = (owner >> 16) & 0x3FFFu;
    RayDesc ray;
    ray.Origin = origin;
    ray.Direction = direction;
    ray.TMin = 0.0;
    ray.TMax = RT_REFLECT_LENGTH;
    // The course's opaque triangles are committed by the hardware; a car's instances are flagged non-opaque by the builder (so that its own can be skipped here) and so are the alpha-tested geometries (the alpha test is here).
    RayQuery<RAY_FLAG_NONE> q;
    q.TraceRayInline(tlas, 0, 0xFF, ray);
    while (q.Proceed())
    {
        if (q.CandidateType() != CANDIDATE_NON_OPAQUE_TRIANGLE)
            continue;
        const uint instance = q.CandidateInstanceIndex();
        const uint4 who = info[instance];   // kind, object, part, first row
        // A car is its object (the low half of the info's object word); a scenery part is its pool slot (the high half: unique among the frame's objects, two of one type are two) and its part.
        const uint whoObject = ownerKind == 3u ? (who.y >> 16) : (who.y & 0xFFFFu);
        if (who.x == ownerKind && whoObject == ownerObject && (ownerKind == 1u || who.z == ownerPart))
            continue;   // the car (or the scenery part) the ray comes from is never in its own reflection
        const RtRowGpu row = rows[q.CandidateInstanceID() + q.CandidateGeometryIndex()];
        const MaterialGpu m = materials[materialMap[row.material]];
        if ((m.passTest & PASS_TEST_ENABLED) != 0u)
        {
            const RtSurface s = rtSurfaceAt(rtBase, row, q.CandidatePrimitiveIndex(), q.CandidateTriangleBarycentrics());
            // (the alpha test reads the finest-footprint colour: it is the draw's own test, which a filtered level would blur into a different cut-out)
            if (!alphaTestPasses(m.passTest, rtShadeHit(rtBase, who.x, instance, row, s, float3(0, 0, 1), 0.0).alpha))
                continue;
        }
        q.CommitNonOpaqueTriangleHit();
    }
    colour = float3(0, 0, 0);
    fogAmount = 1.0;
    if (q.CommittedStatus() != COMMITTED_TRIANGLE_HIT)
        return false;
    const uint instance = q.CommittedInstanceIndex();
    const uint kind = info[instance].x;
    const RtRowGpu row = rows[q.CommittedInstanceID() + q.CommittedGeometryIndex()];
    const RtSurface s = rtSurfaceAt(rtBase, row, q.CommittedPrimitiveIndex(), q.CommittedTriangleBarycentrics());
    const float3x4 toWorld = q.CommittedObjectToWorld3x4();
    const float3 normal = float3(dot(toWorld[0].xyz, s.normal), dot(toWorld[1].xyz, s.normal), dot(toWorld[2].xyz, s.normal));
    const float t = q.CommittedRayT();
    // The beam's width where it lands, stretched by the surface's slant (a wall seen along its length is read over a longer stretch of texture).
    const float cosine = max(abs(dot(normalize(normal), direction)), RT_MIN_COSINE);
    const float footprint = (width0 + spread * t) / cosine;
#ifdef KAMATA_RT_LIGHTING_HITS
    gRtRay = direction;
#endif
    const RtShaded shaded = rtShadeHit(rtBase, kind, instance, row, s, normal, footprint);
    colour = shaded.rgb;
    fogAmount = rtFogAmount(origin + direction * t, materials[materialMap[row.material]]);
    return true;
}

// The environment pixel of a car's paint and glass or a scenery object: the game's strip map `strip` unless the mirror ray hits something, then the hit's colour under the game's own environment fade (`lit.map.y`), faded
// into the strip map by the game's fog at the hit (a far hit is the panorama of the strips: what the fog's own colour is in the game's picture). The executor wrote the ray-tracing set's heap index plus one into the
// lit constants (`rtSet`, 0: no ray) and the frontend the owner (`rtOwner`, 0: no ray: the menus' models and mirrored cars). `hit` says whether a ray hit, for the reactive mask. A surface that faces away from the map
// (`farSide`: the game reads the map's corner over the whole triangle) casts no ray, as the game's own rule leaves it.
float3 rtReflection(float3 worldPosition, float3 worldNormal, LitGpu lit, float3 strip, bool farSide, out bool hit)
{
    // The derivatives first, in uniform flow (the ray's loop and the returns below are not).
    const float3 dpx = ddx(worldPosition), dpy = ddy(worldPosition);
    const float3 unitNormal = normalize(worldNormal);
    const float3 dnx = ddx(unitNormal), dny = ddy(unitNormal);
    hit = false;
    if (lit.rtSet == 0u || lit.rtOwner == 0u || farSide)
        return strip;
    ByteAddressBuffer fc = KAMATA_HEAP(ByteBuffer, gHeapBase + SCENE_SLOT_FRAME);
    const float3 camera = asfloat(fc.Load3(FC_CAMERA));
    float3 n = unitNormal;
    const float3 toSurface = worldPosition - camera;
    const float dist = length(toSurface);
    const float3 v = toSurface / max(dist, 1e-3);
    if (dot(n, v) > 0.0)
        n = -n;
    const float3 r = reflect(v, n);
    // The ray cone: the pixel's angle at the surface, and the angle the reflected beam widens by from pixel to pixel (the pixel's own plus twice the normal's turn: a curved mirror spreads what it reflects).
    const float footprintAtSurface = max(length(dpx), length(dpy));
    const float pixelAngle = footprintAtSurface * max(abs(dot(n, v)), RT_MIN_COSINE) / max(dist, 1e-3);
    const float curvature = min(2.0 * max(length(dnx), length(dny)), RT_MAX_CURVATURE);
    const float width0 = pixelAngle * dist;
    const float spread = pixelAngle + curvature;
    float3 colour;
    float fogAmount;
    if (!rtMirror(lit.rtSet - 1u, worldPosition + n * RT_REFLECT_BIAS, r, lit.rtOwner, width0, spread, colour, fogAmount))
        return strip;
    // A beam that is wide (a small, strongly curved piece of paint: the normal turns by degrees from one pixel to the next) averages more of the world than one ray can say, and neighbouring pixels would hit different
    // things: the game's strip map is the prefiltered answer there, so the hit fades into it as the beam widens.
    const float sharp = 1.0 - smoothstep(RT_SHARP_CONE, RT_BLUR_CONE, spread);
    const float weight = fogAmount * sharp;
    hit = weight > 0.0;   // the reactive mask is raised only where the hit shows, not where the strip map alone does
    return lerp(strip, saturate(colour * lit.map.y), weight);
}

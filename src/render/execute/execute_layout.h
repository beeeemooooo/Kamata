// Shared by the executor's C++ and its HLSL: where things are in the descriptor set, the draw modes, the material flags and the byte offsets of the
// frame constants. Macros only, so both languages can include it. The C++ side checks the offsets against `FrameConstants` with `static_assert`s
// (executor.cpp), so a member moved in the command stream stops the build here.
#pragma once

// The scene's descriptor set: four buffers, the scene's depth (set for each frame), then the textures by their logical id.
#define SCENE_SLOT_MATERIALS 0   // StructuredBuffer<MaterialGpu>
#define SCENE_SLOT_TRANSFORMS 1  // StructuredBuffer<TransformGpu>
#define SCENE_SLOT_FRAME 2       // ByteAddressBuffer: the frame constants (offsets below)
#define SCENE_SLOT_LIT 3 // StructuredBuffer<LitGpu>: the lit constants (a car's, a prop's, a scenery part's): the light each draw is lit with and its environment (LitConstants of the command stream)
// The lit constants' layout (the C++ `LitConstants`, the shader's `LitGpu`), in bytes.
#define LG_BYTES 240
#define LG_LIGHT_COUNT 80
#define LG_RT_PADDING 84   // the lit constants' `rtSet` (K9 RT3: the heap index of the ray-tracing set plus one, written by the executor; 0: no mirror ray) and, at the next word, `rtOwner` (the frontend's)
#define LG_LIGHT_DIRECTION 96
#define LG_LIGHT_COLOUR 160
#define LG_AMBIENT 224
#define LG_PROP_MARK 1   // `LitConstants::padding` of the props' constants (`render::kLitPropMark`; executor.cpp checks it): RT lighting's object shader lights a prop like the course
#define LG_OWNER_KIND_SHIFT 30   // `LitConstants::rtOwner`'s top two bits are the owner's `RtKind` (`rtOwnerOf`; executor.cpp checks it): the object shader tells a car (kind 1) from a prop or a scenery part by it
#define LG_OWNER_CAR 1
#define SCENE_SLOT_DEPTH 4       // Texture2D<float>: the scene's depth (read by the halos and the glares, which are drawn without the depth attached)
#define SCENE_SLOT_CHARACTER 5   // StructuredBuffer<CharacterVertexGpu>: the tick's table of the opening cinematic's character, a slot an entry (CHARACTER_VERTEX_BYTES, CharacterVertexGpu of the command stream)
#define SCENE_FIRST_TEXTURE 6    // texture id i is two entries: its colour at SCENE_TEXTURE_COLOUR(i) and its alpha at SCENE_TEXTURE_ALPHA(i)
// A texture's two entries (render/texture_codec): a compressed texture's colour is BC7 decoding to an alpha of exactly 1 and its alpha is an R8 plane of every level; an RGBA8 texture's
// alpha entry is the scene's one-texel picture of 1 (`GpuScene::opaqueAlpha`). A read multiplies the colour by (1, 1, 1, alpha): exact either way, so every texture is read the same way.
#define SCENE_TEXTURE_COLOUR(id) (SCENE_FIRST_TEXTURE + 2u * (id))
#define SCENE_TEXTURE_ALPHA(id) (SCENE_FIRST_TEXTURE + 2u * (id) + 1u)
#define CHARACTER_VERTEX_BYTES 40
// What a character row's flags say the table gives (`render::kCharacterRowColour` and `kCharacterRowUv`; executor.cpp checks them): the row's slot and flags are in its normal's first two floats.
#define CHARACTER_ROW_COLOUR 1u
#define CHARACTER_ROW_UV 2u

// The root constants (register b0), in words: the set's heap base, the draw's material and transform, its mode, its tint (four floats), for a car's draws the index of its car's constants,
// the part of its alpha test the draw takes (PASS_VARIANT_*), and the shift of its texture coordinates (two floats).
#define ROOT_WORDS 12

// What a draw is for: the shader's few differences between the passes.
// The values are `render::PassShading`'s (executor.cpp checks them).
#define MODE_WORLD 0   // the course and the world's other surfaces: the draw's transform, the material's state alone
#define MODE_SKY 1     // the sky: its own matrices, depth at the far plane
#define MODE_CAR 2     // a car part: lit where it has normals, multiplied by the draw's tint
#define MODE_ENV 3     // a car's reflection (the environment pass): the map read by the reflected direction, added to the picture
#define MODE_SHADOW 4  // the shadow volume under a car: black at the draw's tint alpha, source over on the colour (the counting steps write no colour)
#define MODE_HALO 5    // a lit course's lamp glow: clip-space vertices, the disc evaluated against the scene's depth, added to the picture (docs/behaviour/course-lamps.md 2)
#define MODE_GLARE 6   // a lit course's glare: a clip-space textured sprite, tested against the scene's depth in the shader, added to the picture (course-lamps.md 3)
#define MODE_SWEEP 7  // the turntable sweep: the draw's transform, the texture coordinate (world . car row0, world . car row1) + 0.5 held to +-10000 (docs/behaviour/menus/status_report.md, "The turntable sweep")
#define MODE_CHARACTER 8   // the opening cinematic's character: MODE_WORLD with the vertex's position, and the colour and uv the row's flags name, read from the tick's table by the row's slot
#define MODE_MENU_FLOOR 9   // the menus' floor (K10 car selection): MODE_WORLD, and a corner the static mesh marks as fading (`colourB.x`) has the draw's tint alpha (the tile's step) taken off its alpha byte (`colourB.y`)

// The value of `LitConstants::mode` that reads the sky picture alone (`render::kSceneryEnvironmentMode`; executor.cpp checks it): the scenery objects' environment pass, whose map is the sky as the picture it is.
#define ENV_MODE_SKY_ONLY 3
// The values that read the cars' strips (`render::kTunnelEnvironmentMode`, `kOpenEnvironmentMode`; executor.cpp checks them): the tunnel's strips alone, and the sky under the open road's strips.
#define ENV_MODE_TUNNEL 1
#define ENV_MODE_OPEN 2

// The aspect of the game's picture at its 640 columns (`render::kReferenceAspect`, projection.h; executor.cpp checks it): the halo shader's columns are this many output heights over 640 wide.
#define REFERENCE_ASPECT (597.0 / 448.0)
#define REFERENCE_COLUMNS 640.0   // and the picture's frame lines (a field line is two of them)
#define REFERENCE_ROWS 448.0
// The ring of a lamp's disc (`render::kLampRing*`, lamp_tables.h; executor.cpp asserts them): points, the angle of the first and the step, and the factor of a point's y over its x (field lines).
#define LAMP_RING_POINTS 12
#define LAMP_RING_START (-3.1415927)
#define LAMP_RING_STEP 0.5235988
#define LAMP_RING_Y_SCALE 0.5

// MaterialGpu::flags
#define MAT_TEXTURED 1u
#define MAT_FOGGED 4u
#define MAT_LIT 8u
#define MAT_PAINT 16u
#define MAT_MAG_LINEAR 32u
#define MAT_MIN_LINEAR 64u
#define MAT_MIPMAPPED 128u
#define MAT_FRONT_ONLY 512u   // an environment surface of types 6 and 7: a triangle with a vertex facing away from the map reflects the map's corner over its whole extent
#define MAT_BLENDED 1024u     // the state blends (the executor reads it for the reactive mask)
#define MAT_BILLBOARD 2048u   // a billboard: the vertex shader turns each corner's offset to face the camera and blends the two colours by the frame's weight
#define MAT_ANISO 4096u       // the player's texture filtering (`Material::aniso`): the read is the 16x anisotropic sampler's at the hardware's gradient level of detail, over every level of the texture; the game's filter, bias and cap are ignored

// MaterialGpu::passTest (the pass state's alpha test, docs/behaviour/car-draw-passes.md 2, course-draw-passes.md 4): enabled in bit 0, the compare from PASS_TEST_COMPARE_SHIFT (3 bits, the PASS_COMPARE_* values), the
// reference from PASS_TEST_REF_SHIFT (8 bits). gpu_scene.cpp asserts the compare values against `render::Compare`.
#define PASS_TEST_ENABLED 1u
#define PASS_TEST_COMPARE_SHIFT 1u
#define PASS_TEST_REF_SHIFT 8u
#define PASS_COMPARE_NEVER 0
#define PASS_COMPARE_ALWAYS 1
#define PASS_COMPARE_LESS 2
#define PASS_COMPARE_LESS_EQUAL 3
#define PASS_COMPARE_EQUAL 4
#define PASS_COMPARE_GREATER_EQUAL 5
#define PASS_COMPARE_GREATER 6
#define PASS_COMPARE_NOT_EQUAL 7
// MaterialGpu::passShade: the texture function, the texture's alpha, the unit of an untextured colour, whether the blend's factor is the fixed value (the shader scales the colour by it), and that
// value from PASS_FIXED_SHIFT (8 bits; 128 is one). The mark and its test are the pipeline's stencil state, not read here.
#define PASS_DECAL 1u
#define PASS_TEXTURE_ALPHA 2u
#define PASS_COLOUR_OVER_255 4u
#define PASS_FACTOR_FIXED 8u
#define PASS_FIXED_SHIFT 8u

// What part of its alpha test a draw takes: all of its pixels (no test), the pixels that pass it, or the ones that fail it (the pipeline writes what the failure action says), and one side of the alpha's top bit.
#define PASS_VARIANT_ALL 0
#define PASS_VARIANT_PASSING 1
#define PASS_VARIANT_FAILING 2
// ... and, in bits 2 and 3, the pixels whose alpha is one or more (the top bit of the byte is set) or below one: the draws the stencil mark's value splits (pipelines.cpp).
#define PASS_VARIANT_BAND_HIGH 4
#define PASS_VARIANT_BAND_LOW 8
// The stencil bit the picture's alpha mark owns (`render::kMarkStencilBit`; step_plan.cpp checks it): the reference a shader that writes its own (`KAMATA_STENCIL_REF`) gives the pixels of alpha one or more.
#define MARK_STENCIL_BIT 0x80

// MaterialGpu wrap modes: 0 repeat, 1 clamp, 2 region clamp, 3 region repeat (the game's)

// Byte offsets in the frame constants (FrameConstants of render/frontend/command_stream.h).
#define FC_VIEW_PROJECTION 0
#define FC_UNJITTERED 64
#define FC_PREVIOUS_UNJITTERED 128
#define FC_SKY 192
#define FC_UNJITTERED_SKY 256
#define FC_PREVIOUS_UNJITTERED_SKY 320
#define FC_CAMERA 384
#define FC_JITTER 400
#define FC_FOG 416
#define FC_FOG_COLOUR 432
#define FC_BACKGROUND 596
#define FC_RENDER_WIDTH 612
#define FC_BILLBOARD_AXES 628     // the camera's right and forward axes in the ground plane (x, z, x, z)
#define FC_BILLBOARD_WEIGHT 644   // the weight of the billboards' second colour
#define FC_PREVIOUS_BILLBOARD_AXES 648   // the axes of the last frame the executor drew (the billboards' motion vectors)

// A texel or vertex of alpha at least this is "alpha one" (the reactive mask and the alpha band of a pass state read it).
#define ALPHA_ONE 0.999
// The reactive mask's value on a ray-traced reflection hit (the temporal resolve lowers the history's weight by it; 1 would drop all history on the paint and, through the 3 x 3 maximum, on the car's edge
// too). 0.5 was measured to calm the paint's flicker more than FSR's 0.9 with no ghosting seen (K9 gate, docs/status/k9/gate-reactive.md).
#define RT_REFLECTION_REACTIVE 0.5
// A texel or vertex of alpha below this (one in 255, rounded) changes nothing when it is blended.
#define ALPHA_NONE 0.002

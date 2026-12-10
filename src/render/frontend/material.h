#pragma once
// The renderer's own model of how a surface is drawn (K3 plan 3.6, register D56): what the pictures need, in named values, not the register-shaped
// fields the model data states them in (assets/geometry/material.h). The conversion is `convertMaterial` (docs/behaviour/render-frontend.md 2).
#include <cstddef>
#include <cstdint>

#include "assets/geometry/material.h"
#include "core/outcome.h"
#include "render/frontend/mip_rule.h"
#include "render/frontend/pass_state.h"
#include "render/frontend/texture_id.h"

namespace kamata::render {

enum class Filter : std::uint8_t { Nearest, Linear };
enum class Wrap : std::uint8_t { Repeat, Clamp, RegionClamp, RegionRepeat };

struct Material {
  TextureId texture = kNoTexture;       // kNoTexture: the vertex colour alone
  bool fogged = false;
  bool lit = false;                     // the vertex normals light it (the cars' blocks that have normals)
  bool paintColour = false;             // the draw's tint replaces the vertex colour (the blocks that take their colour from the car's table: `view::CarFacts::tableColours`, which the frame builder puts in the draw's tint)
  Filter magnify = Filter::Linear;
  Filter minify = Filter::Nearest;
  bool mipmapped = false;               // the minifying filter reads the levels below the first
  std::uint8_t maxMipLevel = 0;
  bool billboard = false;               // a billboard (the course's roadside trees): the vertex shader turns its corners to face the camera and blends its two colours (docs/behaviour/course-draw-passes.md 8)
  bool frontOnly = false;               // an environment surface of types 6 and 7: a triangle with a vertex whose reflected direction points away from the map reflects the map's corner over its whole extent (docs/behaviour/car-draw-passes.md 2.3)
  PassState state;                      // the state every draw of the material is made with (pass_state.h): the executor draws each draw with the steps the state names (K3b W3, docs/K3B_GATE_PLAN.md U1)
  float lodBias = 0.0f;                 // added to the level of detail the slope gives, in levels
  Wrap wrapU = Wrap::Repeat;
  Wrap wrapV = Wrap::Repeat;
  std::uint16_t regionMinU = 0, regionMaxU = 0, regionMinV = 0, regionMaxV = 0;  // texels, of the region wrap modes
  // Anisotropic filtering (`enableAnisotropicFiltering`, texture_filtering.h): the surface is read through the 16x anisotropic sampler at the hardware's gradient level of detail, over every level its texture holds
  // (`maxMipLevel` is then the last level); the game's own filter, level bias and cap are ignored. Set only by the player's "Texture filtering" choice, at the load; never by the game's data.
  bool aniso = false;

  bool operator==(const Material&) const = default;
};

// The value-by-value hash of a material (every member; the same on every compiler).
std::uint64_t hashMaterial(const Material& material);

// What the conversion needs besides the material: the picture's id and whether anything in it is translucent.
struct MaterialContext {
  TextureId texture = kNoTexture;
  bool translucent = false;
  MipRule mipRule = MipRule::Lifted;   // the level the picture is read at (mip_rule.h)
};

// The renderer's material for a lifted course surface (docs/behaviour/render-frontend.md 2): the sampling and wrap of the lifted material and its fog, and its state from the game's behaviour
// (`pass_behaviour.h`, docs/behaviour/course-draw-passes.md 4) merged over what the stream states. A surface the stream blends (and the stream's own "replace", the colour of the source whatever
// the alpha, is not blending) runs under the game's alpha test with the blend equation the stream gives it, when anything in its picture or its vertices is translucent (a surface the stream adds is always added); every other surface
// is drawn as it is, with no blend and no test. The course leaves the picture's alpha and its mark alone (a state that writes neither), except the batches a window redraw covers (`convertRedrawnCourseMaterial`). An untextured surface's colour is over 255. Fails, saying so, for a blend equation that is neither source over, add nor replace (D103).
core::Outcome<Material> convertCourseMaterial(const assets::geometry::Material& lifted, const MaterialContext& context);

// The material of a blinking strip (program 0x60). The program sets the strips' state itself (the stream states none: the lifted blend is the zero equation), so it is the game's: added (ALPHA 0x48), under the
// strips' own alpha test `behaviour::kBlinkStripTest` (TEST 0x5164D: reference 0x64, not the race's 0x40), with the depth test and the depth write (only a pixel whose alpha is over 0x64 writes its depth).
Material convertBlinkStripMaterial(const assets::geometry::Material& lifted, const MaterialContext& context);

// The material of a course surface that a window glass's redraw covers (`convertGlassMaterial`): the course's own (`convertCourseMaterial`) that also writes the picture's alpha, which the redraw reads
// as its mark. The alpha written is the pixel's own (the texel's alpha times the vertex's), so the pixels of a glass texel (alpha below 0x80) leave the mark clear.
core::Outcome<Material> convertRedrawnCourseMaterial(const assets::geometry::Material& lifted, const MaterialContext& context);

// The material of a window glass's redraw (program 0xA0, docs/behaviour/course-draw-passes.md 6): `lifted` is the redrawn batch's material with the reflection picture in place of its own (the
// sampling and the fog stay the batch's; the wrap is the panorama's own: repeat in u, clamp in v, observed, D364), drawn modulated by a vertex colour of 1.0 under source over, the alpha test
// `behaviour::kGlassTest` and the mark test that passes only where the mark is clear. It writes no alpha (ours, assumed: the game's frame mask for these primitives was not read) and no depth (the base's depth is equal where this draws).
Material convertGlassMaterial(const assets::geometry::Material& lifted, const MaterialContext& context);

// Which record of the game's sky a surface belongs to (docs/behaviour/course-draw-passes.md 1.1): the index in the lifted course's sky, which names the blend its call is made under.
// The sky is drawn first, behind everything: it tests the depth against the far plane's and writes none, and leaves the picture's alpha alone.
Material convertSkyMaterial(const assets::geometry::Material& lifted, const MaterialContext& context, std::size_t record);

// Which draw of a model (a car, a scenery object, a menus' model) a material belongs to (docs/behaviour/car-draw-passes.md 2). `Ordinary`: the body's usual draw. `Colour` and `AlphaOnly`: the wheels' group drawn twice at the
// levels that play two hub-face chains, the first writing colour and marking the alpha, the second writing the alpha alone. `EnvBody` and `EnvWheel`: the reflection pass of the
// body set and of the wheel set. `SceneryBase` and `SceneryEnvironment`: a scenery object's two passes (docs/behaviour/scenery-objects.md 6): the base replaces the picture (no blend, the alpha test always passes) and the
// environment pass adds the sky picture, as the body set's does, under the alpha test that never passes. `MenuBase`: the base draw of a menus' model whose host chose
// `assets::MenuModelBase::Blended` under the menus' own context, ALPHA 0x44 and TEST 0x5140D (prim 0x27C: blended; the GS streams `pt3-w1-cap2` field 2347, the car select's engines; `rs-trialcap-a` field
// 5701, the awards; `pt4-w7-cap` field 1725, the turntable's engine): the texel over what lies behind by its alpha, the race's test (docs/status/k8/results-scenes.md 6.1); its environment pass is the scenery's.
enum class ModelPass : std::uint8_t { Ordinary, Colour, AlphaOnly, EnvBody, EnvWheel, SceneryBase, SceneryEnvironment, MenuBase };

// The fixed alpha the added reflection passes (`EnvBody`, `SceneryEnvironment`: ALPHA 0x68) add the map at: the whole map (0x80 is one).
inline constexpr std::uint8_t kWholeReflection = 0x80;

// The reflection pass of a car part at a level of detail (`0x227298`, docs/behaviour/car-draw-passes.md 3.1): the body set's is `EnvBody` (the whole add, ALPHA 0x68); the wheel set's is `EnvWheel` (weighted by
// the picture's alpha, ALPHA 0x58 under TEST 0x55001) only at the levels 1 and 2, where the game sets that blend for the wheels' group (`0x333B88` is 0x58 while `level - 1 < 2`), and the whole add at the others.
constexpr ModelPass carEnvironmentPass(bool bodySet, unsigned level) { return !bodySet && (level == 1 || level == 2) ? ModelPass::EnvWheel : ModelPass::EnvBody; }

// What a car's surface needs besides the lifted material and its pass: the picture the car's paint made for it (kNoTexture for an untextured block), whether the block's normals
// light it and whether its colour is the car's table's (a placeholder of ours until the table is read).
struct CarSurface {
  TextureId texture = kNoTexture;
  bool lit = false;
  bool paintColour = false;
};

// The renderer's material for a car block drawn in `pass` (docs/behaviour/render-frontend.md 5, docs/behaviour/car-draw-passes.md 2): the sampling and wrap of the lifted material and
// its fog, `Replace` (a car part has no alpha split), no mip levels (a car's texture is one level), and the state of the pass (`Material::state`): the blend equation the
// stream states (the game's default, source over, when it states none) for the ordinary, colour and alpha-only passes, the pass's own for the two reflection passes; the alpha
// test, depth, masks, mark and mark test the pass sets; the texture function the stream states; an untextured part's colour in units of 255.
// Fails, saying so, for a block whose stream states a blend equation that is neither source over (explicit or never written), add nor replace, when the pass draws the stream's blend (D103: the 18 car models hold none).
core::Outcome<Material> convertCarMaterial(const assets::geometry::Material& lifted, const CarSurface& surface, ModelPass pass);

}  // namespace kamata::render

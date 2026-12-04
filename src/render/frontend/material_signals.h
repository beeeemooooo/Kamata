#pragma once
// The game's own hints about what a texture is made of (RT plan, piece M0, docs/status/rt/m0.md): the draw kinds of the prepared scene say a few things for certain (a sky mesh is sky, a window glass's redraw is glass,
// a glare is a light) and a few things weakly (a cut-out alpha, an additive blend). This module reads those and gives each texture of the scene a material class, the rule that fired and a confidence. It does
// not look at what a picture shows: a texture no rule reaches is left, for the labels (M1, M2). Plain data in and out, no graphics API, built under the frontend's float rules. The classes are a fixed set (the RT plan's, section 4 M);
// adding one is the owner's decision. Textures are named by their id in the scene (the course's by the ascending order of their keys, so the tool prints the key); animated variants take their base's class.
//
// How the rules combine (the precedence, fixed):
//   Tier A, rules of an exclusive context (a texture drawn there is that thing): SkyMesh, GlassRedraw, CarGlass, BillboardTree, GlareSprite, BlinkStrip, in that order.
//   Tier B, rules of a hint: EnvMapped, GlassRedrawnBase, AdditiveBlend, CutoutAlpha, in that order.
//   A texture with a rule of tier A fired takes the first one by the order above. Two tier-A rules of different classes, or two tier-B rules of different classes with no tier-A rule, make it `Mixed` at
//   `kConflictConfidence`, rule `Conflict`. A tier-A class beats a tier-B one. The confidence of a rule is `ruleConfidence`; it is cut to `kPartialCoverage` times itself when the texture is also drawn somewhere the
//   rule did not reach (a texture that is a tree in one draw and a wall in another), except for `EnvMapped`, which is a second pass over the same surface and has no "elsewhere".
#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render {

enum class MaterialClass : std::uint8_t { Asphalt, RoadPaint, Concrete, MetalPainted, MetalBare, Glass, Foliage, RockSoil, Grass, Water, Signage, Cloth, Emissive, Sky, Mixed };
inline constexpr std::size_t kMaterialClasses = 15;

// Which signal settled a texture, in the order of precedence (`None` first: the texture is left; `Conflict` last: the rules disagree).
enum class SignalRule : std::uint8_t {
  None,
  SkyMesh,           // a surface of a sky record (the gradient, the clouds, the added piece)
  GlassRedraw,       // the picture of a window glass's redraw (program 0xA0)
  CarGlass,          // a car part of the window glass's pass (the underbody, type 8)
  BillboardTree,     // a billboard of the course (the roadside trees)
  GlareSprite,       // a glare of a lit course (pass 3, a light's additive sprite)
  BlinkStrip,        // a blinking strip (pass 3, program 0x60)
  EnvMapped,         // a surface whose block has the environment pass, types 6 and 7 (a car's or a scenery object's paint)
  GlassRedrawnBase,  // the batch a window glass's redraw covers (a facade: panes in a wall, so `Mixed`, not `Glass`)
  AdditiveBlend,     // a course or prop surface drawn added to the picture (the stream's blend, destination plus source by alpha)
  CutoutAlpha,       // a course or prop texture whose alpha is only clear or opaque, drawn under the alpha test
  Conflict,          // two rules of different classes fired
  DrivableSurface,   // not from the scene's draws: the key is drawn on the drivable surface, a fact of the compiled-in rows `material_table.h` reads (M5); gives `Asphalt`, tier A
};
inline constexpr std::size_t kSignalRules = 13;
static_assert(static_cast<std::size_t>(MaterialClass::Mixed) + 1 == kMaterialClasses && static_cast<std::size_t>(SignalRule::DrivableSurface) + 1 == kSignalRules, "the counts follow the enums (the name tables and the evidence array are sized by them)");

struct MaterialSignal {
  MaterialClass classId = MaterialClass::Mixed;   // meaningful only when `settled()`
  SignalRule rule = SignalRule::None;
  float confidence = 0.0f;                        // 0 to 1 (Kamata's, `ruleConfidence`)
  bool settled() const { return rule != SignalRule::None; }
  bool operator==(const MaterialSignal&) const = default;
};

// What the walk of the scene saw of one texture: how many draws name it, and how many of those each rule fired for (a draw counts for the first rule that applies to it, in the order above; `EnvMapped` is counted
// in addition, as the surface's second pass).
struct TextureEvidence {
  std::array<std::uint32_t, kSignalRules> hits{};
  std::uint32_t uses = 0;
};

// Kamata's numbers (not the game's): the confidence of each rule, the cut when a texture is used elsewhere too, and the confidence of a conflict.
float ruleConfidence(SignalRule rule);
inline constexpr float kPartialCoverage = 0.6f;
inline constexpr float kConflictConfidence = 0.3f;

// The class a rule gives (`Mixed` for `None` and `Conflict`).
MaterialClass ruleClass(SignalRule rule);

// The signal of one texture from its evidence: the precedence above. A texture with no hits is left (`None`).
MaterialSignal resolveSignal(const TextureEvidence& evidence);

// What the alpha of a texture's first level says (the scene's texels have the game's 0x80 as 255): all opaque, only clear and opaque texels (a cut-out), or some texel between (a blend).
enum class AlphaProfile : std::uint8_t { Opaque, CutOut, Blended, Unknown };
AlphaProfile alphaProfileOf(const SceneTexture& texture);

// What the scene's draws say of every texture, by `TextureId` (the size of `scene.textures`). The draws are walked in a fixed order; nothing is read of any picture but the alpha of the first level (the rules use it for the course's and props' textures only).
std::vector<TextureEvidence> collectEvidence(const Scene& scene);

// The signal of every texture of the scene: `resolveSignal` of `collectEvidence`.
std::vector<MaterialSignal> classifyScene(const Scene& scene);

std::string_view className(MaterialClass c);
std::string_view ruleName(SignalRule r);

}  // namespace kamata::render

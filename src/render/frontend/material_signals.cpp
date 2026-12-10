#include "render/frontend/material_signals.h"

#include "core/contract.h"

namespace kamata::render {

namespace {

constexpr std::size_t at(SignalRule r) { return static_cast<std::size_t>(r); }

// Tier A: SkyMesh to BlinkStrip; tier B: EnvMapped to CutoutAlpha (the order of the enum is the precedence).
constexpr SignalRule kFirstExclusive = SignalRule::SkyMesh, kLastExclusive = SignalRule::BlinkStrip;
constexpr SignalRule kFirstHint = SignalRule::EnvMapped, kLastHint = SignalRule::CutoutAlpha;
static_assert(at(kFirstExclusive) == 1 && at(kLastExclusive) + 1 == at(kFirstHint) && at(kLastHint) + 1 == at(SignalRule::Conflict), "the tiers are the enum's order: A, then B, then Conflict");

// The signal of one tier, or `None` when no rule of it fired. A draw the fired rules did not reach lowers the confidence (the environment pass is a second pass over the same surface: no such cut).
MaterialSignal resolveTier(const TextureEvidence& e, SignalRule first, SignalRule last) {
  SignalRule winner = SignalRule::None;
  bool conflict = false;
  std::uint32_t reached = 0;
  for (std::size_t r = at(first); r <= at(last); ++r) {
    const auto rule = static_cast<SignalRule>(r);
    if (e.hits[r] == 0) continue;
    if (winner == SignalRule::None) winner = rule;
    else if (ruleClass(rule) != ruleClass(winner)) conflict = true;
    if (rule != SignalRule::EnvMapped) reached += e.hits[r];
  }
  if (winner == SignalRule::None) return {};
  if (conflict) return {MaterialClass::Mixed, SignalRule::Conflict, kConflictConfidence};
  float confidence = ruleConfidence(winner);
  if (winner != SignalRule::EnvMapped && e.uses > reached) confidence *= kPartialCoverage;
  return {ruleClass(winner), winner, confidence};
}

bool isAdditive(const BlendState& b) { return b.enabled && b.a == BlendTerm::Source && b.b == BlendTerm::Zero && b.factor == BlendFactor::SourceAlpha && b.d == BlendTerm::Destination; }

// The walk of a scene: the evidence of each texture, and the alpha profile of each texture the course and the props can name.
class Walker {
 public:
  explicit Walker(const Scene& scene) : scene_(scene), evidence_(scene.textures.size()), alpha_(scene.textures.size(), AlphaProfile::Unknown) {
    for (std::size_t t = 0; t < scene.textures.size(); ++t) alpha_[t] = alphaProfileOf(scene.textures[t]);
  }

  std::vector<TextureEvidence> run() {
    for (const auto& passes : scene_.courseBlocks)
      for (const MeshDraws& pass : passes) walk(pass, Context::Course);
    for (const MeshDraws& record : scene_.sky) walk(record, Context::Sky);
    for (const MeshDraws& part : scene_.props.parts) walk(part, Context::Prop);
    for (const SceneBlockLamps& block : scene_.courseLamps) {
      for (const SceneGlare& glare : block.glares) hit(textureOf(glare.material), SignalRule::GlareSprite);
      for (const SceneBlinkStrips& strips : block.strips) hit(textureOf(strips.material), SignalRule::BlinkStrip);
    }
    for (const SceneCar& car : scene_.cars)
      for (const auto& level : car.levels)
        for (const SceneCarPart& part : level) {
          walk(part.draws, part.pass == SceneCarPartPass::Glass ? Context::CarGlass : Context::Model);
          markEnvironment(part.draws, part.environment);
        }
    for (const SceneSceneryType& type : scene_.scenery.types)
      for (const SceneSceneryPart& part : type.parts) {
        walk(part.draws, Context::Model);
        markEnvironment(part.draws, part.environment);
      }
    inheritVariants();
    return std::move(evidence_);
  }

 private:
  enum class Context : std::uint8_t { Course, Sky, Prop, CarGlass, Model };

  const Material& materialOf(MaterialId id) const { return scene_.materials[static_cast<std::size_t>(id)]; }
  TextureId textureOf(MaterialId id) const { return materialOf(id).texture; }
  // A material naming a texture the scene does not hold is a broken scene, not a case to skip.
  bool valid(TextureId t) const {
    if (t == kNoTexture) return false;
    if (static_cast<std::size_t>(t) >= evidence_.size()) core::contractViolation("material_signals: a material names a texture outside the scene's table");
    return true;
  }

  // A draw of texture `t` that rule `r` applies to (`None`: no rule reaches it).
  void hit(TextureId t, SignalRule r) {
    if (!valid(t)) return;
    TextureEvidence& e = evidence_[static_cast<std::size_t>(t)];
    ++e.uses;
    ++e.hits[at(r)];
  }

  SignalRule ruleOf(Context context, const MeshItem& item, const Material& m) const {
    switch (context) {
      case Context::Sky: return SignalRule::SkyMesh;
      case Context::CarGlass: return SignalRule::CarGlass;
      case Context::Model: return SignalRule::None;
      case Context::Course:
      case Context::Prop: break;
    }
    if (context == Context::Course) {   // the props are models: their materials write the alpha as the cars' do, and they have no billboards or redraws
      if (item.glass) return SignalRule::GlassRedraw;
      if (m.billboard) return SignalRule::BillboardTree;
      if (m.state.output.write.alpha) return SignalRule::GlassRedrawnBase;   // only the batches a window redraw covers write the picture's alpha (`convertRedrawnCourseMaterial`)
    }
    if (isAdditive(m.state.output.blend)) return SignalRule::AdditiveBlend;
    if (valid(m.texture) && alpha_[static_cast<std::size_t>(m.texture)] == AlphaProfile::CutOut && m.state.output.alphaTest.enabled) return SignalRule::CutoutAlpha;
    return SignalRule::None;
  }

  void walk(const MeshDraws& draws, Context context) {
    for (const MeshItem& item : draws.items) {
      const Material& m = materialOf(item.material);
      hit(m.texture, ruleOf(context, item, m));
    }
  }

  // The environment pass draws the same triangles again with no picture of its own: the texture of a base item that an environment item of types 6 and 7 (`Material::frontOnly`) overlaps is an environment surface.
  void markEnvironment(const MeshDraws& base, const MeshDraws& environment) {
    for (const MeshItem& b : base.items) {
      const TextureId t = textureOf(b.material);
      if (!valid(t)) continue;
      for (const MeshItem& e : environment.items) {
        if (!materialOf(e.material).frontOnly) continue;
        if (b.firstIndex < e.firstIndex + e.indexCount && e.firstIndex < b.firstIndex + b.indexCount) {
          ++evidence_[static_cast<std::size_t>(t)].hits[at(SignalRule::EnvMapped)];
          break;
        }
      }
    }
  }

  // An animated variant's picture takes its base's evidence (the variants are drawn in place of the base, so the base's draws are theirs).
  void inheritVariants() {
    for (const SceneAnimatedMaterial& animated : scene_.animation.materials) {
      const TextureId base = textureOf(animated.base);
      if (!valid(base)) continue;
      for (std::uint32_t c = 0; c < variantCount(animated.patch); ++c) {
        const TextureId variant = textureOf(scene_.animation.variants[animated.first + c]);
        if (valid(variant) && variant != base) evidence_[static_cast<std::size_t>(variant)] = evidence_[static_cast<std::size_t>(base)];
      }
    }
  }

  const Scene& scene_;
  std::vector<TextureEvidence> evidence_;
  std::vector<AlphaProfile> alpha_;
};

}  // namespace

float ruleConfidence(SignalRule rule) {
  switch (rule) {
    case SignalRule::None: return 0.0f;
    case SignalRule::SkyMesh: return 0.95f;
    case SignalRule::GlassRedraw: return 0.9f;
    case SignalRule::CarGlass: return 0.85f;
    case SignalRule::BillboardTree: return 0.8f;
    case SignalRule::GlareSprite: return 0.9f;
    case SignalRule::BlinkStrip: return 0.9f;
    case SignalRule::EnvMapped: return 0.7f;
    case SignalRule::GlassRedrawnBase: return 0.6f;
    case SignalRule::AdditiveBlend: return 0.5f;
    case SignalRule::CutoutAlpha: return 0.4f;
    case SignalRule::Conflict: return kConflictConfidence;
    case SignalRule::DrivableSurface: return 0.85f;
  }
  return 0.0f;
}

MaterialClass ruleClass(SignalRule rule) {
  switch (rule) {
    case SignalRule::SkyMesh: return MaterialClass::Sky;
    case SignalRule::GlassRedraw:
    case SignalRule::CarGlass: return MaterialClass::Glass;
    case SignalRule::BillboardTree: return MaterialClass::Foliage;
    case SignalRule::CutoutAlpha:   // holes only mean holes: of 610 such keys on the disc 520 are 1024 x 1024 atlas pages (fences, signs, trees and walls together), so the rule says `Mixed` and the labels or a stronger signal decide (RT M3)
    case SignalRule::GlassRedrawnBase: return MaterialClass::Mixed;
    case SignalRule::GlareSprite:
    case SignalRule::BlinkStrip:
    case SignalRule::AdditiveBlend: return MaterialClass::Emissive;
    case SignalRule::EnvMapped: return MaterialClass::MetalPainted;
    case SignalRule::DrivableSurface: return MaterialClass::Asphalt;
    case SignalRule::None:
    case SignalRule::Conflict: break;
  }
  return MaterialClass::Mixed;
}

MaterialSignal resolveSignal(const TextureEvidence& evidence) {
  const MaterialSignal exclusive = resolveTier(evidence, kFirstExclusive, kLastExclusive);
  if (exclusive.settled()) return exclusive;
  return resolveTier(evidence, kFirstHint, kLastHint);
}

AlphaProfile alphaProfileOf(const SceneTexture& texture) {
  if (texture.levels.empty() || texture.levels[0].width == 0 || texture.levels[0].height == 0 || !holdsLevel(texture.storage, texture.levels[0])) return AlphaProfile::Unknown;
  bool clear = false;
  const SceneTextureLevel& level = texture.levels[0];
  for (std::size_t i = 0; i < std::size_t{level.width} * level.height; ++i) {
    const std::uint32_t alpha = texelAlpha(texture.storage, level, i);
    if (alpha == 255u) continue;
    if (alpha != 0u) return AlphaProfile::Blended;
    clear = true;
  }
  return clear ? AlphaProfile::CutOut : AlphaProfile::Opaque;
}

std::vector<TextureEvidence> collectEvidence(const Scene& scene) { return Walker(scene).run(); }

std::vector<MaterialSignal> classifyScene(const Scene& scene) {
  const std::vector<TextureEvidence> evidence = collectEvidence(scene);
  std::vector<MaterialSignal> signals;
  signals.reserve(evidence.size());
  for (const TextureEvidence& e : evidence) signals.push_back(resolveSignal(e));
  return signals;
}

std::string_view className(MaterialClass c) {
  static constexpr std::string_view kNames[kMaterialClasses] = {"asphalt", "road_paint", "concrete", "metal_painted", "metal_bare", "glass", "foliage", "rock_soil", "grass", "water", "signage", "cloth", "emissive", "sky", "mixed"};
  return kNames[static_cast<std::size_t>(c)];
}

std::string_view ruleName(SignalRule r) {
  static constexpr std::string_view kNames[kSignalRules] = {"none", "sky_mesh", "glass_redraw", "car_glass", "billboard_tree", "glare_sprite", "blink_strip", "env_mapped", "glass_redrawn_base", "additive_blend", "cutout_alpha", "conflict", "drivable_surface"};
  return kNames[static_cast<std::size_t>(r)];
}

}  // namespace kamata::render

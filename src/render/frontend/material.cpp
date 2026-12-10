#include "render/frontend/material.h"

#include <optional>
#include <string>
#include <utility>

#include "core/hash.h"
#include "core/value_hash.h"
#include "render/frontend/pass_behaviour.h"

namespace kamata::render {

namespace {

namespace geo = assets::geometry;

Filter filterOf(bool linear) { return linear ? Filter::Linear : Filter::Nearest; }

Wrap wrapOf(geo::WrapMode mode) {
  switch (mode) {
    case geo::WrapMode::Repeat: return Wrap::Repeat;
    case geo::WrapMode::Clamp: return Wrap::Clamp;
    case geo::WrapMode::RegionClamp: return Wrap::RegionClamp;
    case geo::WrapMode::RegionRepeat: return Wrap::RegionRepeat;
  }
  return Wrap::Repeat;
}

Filter minifyFilterOf(geo::MinFilter minify) {
  switch (minify) {
    case geo::MinFilter::Nearest:
    case geo::MinFilter::NearestMipNearest:
    case geo::MinFilter::NearestMipLinear: return Filter::Nearest;
    case geo::MinFilter::Linear:
    case geo::MinFilter::LinearMipNearest:
    case geo::MinFilter::LinearMipLinear: return Filter::Linear;
  }
  return Filter::Nearest;
}

bool readsMipLevels(geo::MinFilter minify) {
  switch (minify) {
    case geo::MinFilter::Nearest:
    case geo::MinFilter::Linear: return false;
    case geo::MinFilter::NearestMipNearest:
    case geo::MinFilter::NearestMipLinear:
    case geo::MinFilter::LinearMipNearest:
    case geo::MinFilter::LinearMipLinear: return true;
  }
  return false;
}

// The blend the stream writes to say "replace": (A - B) * C + D with A = B = zero and D the source, the colour of the source whatever the alpha (the
// register value 0x2A). A stream that never writes the blend leaves the lifter's all-zero value (A = B = D = the source, which nothing writes on
// purpose) and the surface keeps the game's default, source over (docs/behaviour/render-frontend.md 2).
bool replaces(const geo::Blend& blend) { return blend.a == geo::ColourSource::Zero && blend.b == geo::ColourSource::Zero && blend.d == geo::ColourSource::Source; }

// A textured surface's sampling and wrap, as the lifted material states them.
void applySampling(Material& m, const geo::Material& lifted, TextureId texture) {
  m.texture = texture;
  m.magnify = filterOf(lifted.sampling.magnifyLinear);
  m.minify = minifyFilterOf(lifted.sampling.minify);
  m.mipmapped = readsMipLevels(lifted.sampling.minify);
  m.maxMipLevel = lifted.sampling.maxMipLevel;
  m.lodBias = lifted.sampling.lodFromBias ? lifted.sampling.lodBias : 0.0f;
  m.wrapU = wrapOf(lifted.wrap.u);
  m.wrapV = wrapOf(lifted.wrap.v);
  m.regionMinU = lifted.wrap.minU;
  m.regionMaxU = lifted.wrap.maxU;
  m.regionMinV = lifted.wrap.minV;
  m.regionMaxV = lifted.wrap.maxV;
}

std::uint64_t hashPassState(std::uint64_t h, const PassState& state) {
  using core::mixValue;
  // Every state is destructured down to its numbers: a member added to any of them stops the build here until it is hashed.
  const auto& [output, shade] = state;
  const auto& [blend, alphaTest, depth, write, markTest] = output;
  const auto& [function, textureAlpha, vertexColour] = shade;
  const auto& [blendEnabled, blendA, blendB, blendFactor, blendD, blendFixed] = blend;
  const auto& [testEnabled, testCompare, testReference, testOnFail] = alphaTest;
  const auto& [depthCompare, depthWrite] = depth;
  const auto& [writeColour, writeAlpha, markAlpha, alphaBelowOne] = write;
  h = mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(h, blendEnabled), blendA), blendB), blendFactor), blendD), blendFixed);
  h = mixValue(mixValue(mixValue(mixValue(h, testEnabled), testCompare), testReference), testOnFail);
  h = mixValue(mixValue(h, depthCompare), depthWrite);
  h = mixValue(mixValue(mixValue(mixValue(h, writeColour), writeAlpha), markAlpha), alphaBelowOne);
  return mixValue(mixValue(mixValue(mixValue(h, markTest), function), textureAlpha), vertexColour);
}

// How the stream blends a surface: "replace" (the stream's own, and a surface it does not blend), "(Cs - Cd) As + Cd" or "Cs As + Cd".
enum class StreamBlend : std::uint8_t { Replace, Over, Add };

// The three forms of the game's own streams (D103): "replace" (not blended, or the replacing form), "(Cs - Cd) As + Cd" (source over: the explicit form and the all-zero value a stream that never writes the
// blend leaves) and "Cs As + Cd" (add). Any other equation is not classified: no state of the renderer draws it.
std::optional<StreamBlend> classifyBlend(const geo::Material& lifted) {
  if (!lifted.primitive.blended || replaces(lifted.blend)) return StreamBlend::Replace;
  const geo::Blend& b = lifted.blend;
  if (b.a == geo::ColourSource::Source && b.b == geo::ColourSource::Zero && b.c == geo::AlphaSource::Source && b.d == geo::ColourSource::Destination) return StreamBlend::Add;
  if (b.a == geo::ColourSource::Source && b.b == geo::ColourSource::Destination && b.c == geo::AlphaSource::Source && b.d == geo::ColourSource::Destination) return StreamBlend::Over;   // the explicit form
  if (b.a == geo::ColourSource::Source && b.b == geo::ColourSource::Source && b.c == geo::AlphaSource::Source && b.d == geo::ColourSource::Source) return StreamBlend::Over;   // never written: the all-zero value
  return std::nullopt;
}


std::string describeBlend(const geo::Blend& b) {
  const auto colour = [](geo::ColourSource s) { return s == geo::ColourSource::Source ? "Cs" : s == geo::ColourSource::Destination ? "Cd" : "0"; };
  const char* alpha = b.c == geo::AlphaSource::Source ? "As" : b.c == geo::AlphaSource::Destination ? "Ad" : "fixed";
  return std::string("(") + colour(b.a) + " - " + colour(b.b) + ") * " + alpha + " + " + colour(b.d);
}

// The blend equation of a classified surface: the game's two (`pass_behaviour.h`), or none.
BlendState blendOfStream(StreamBlend classified) {
  switch (classified) {
    case StreamBlend::Over: return behaviour::kSourceOver;
    case StreamBlend::Add: return behaviour::kAdditive;
    case StreamBlend::Replace: break;
  }
  return {};
}

// What a lifted surface of the world (the course, the sky) is before its pass's behaviour is merged over it: the sampling, the fog and the colour's unit. The picture's alpha is read (a picture
// without alpha has the texel's alpha one) and the draw writes the colour and not the picture's alpha, except the batches a window redraw covers (`convertRedrawnCourseMaterial`, D362).
Material worldSurface(const geo::Material& lifted, const MaterialContext& context) {
  Material m;
  m.fogged = lifted.primitive.fogged;
  if (lifted.primitive.textured) {
    applySampling(m, lifted, context.texture);
    if (context.mipRule == MipRule::FirstLevel) m.maxMipLevel = 0;
    m.state.shade.textureAlpha = true;
  } else {
    m.state.shade.vertexColour = VertexColourUnit::Over255;  // an untextured surface's vertex colour is drawn as it is, the byte over 255 (docs/behaviour/course-draw-passes.md 2)
  }
  m.state.output.write.alpha = false;
  return m;
}

// The pass's own state, from docs/behaviour/car-draw-passes.md 2: the alpha test with its fail action, the masks, the mark and the test of the mark. Depth is the same in every pass
// (greater or equal passes, written). The blend is not here: the stream's for the surface passes, the pass's own for the reflection passes (`carBlendOf`).
void applyCarPass(OutputState& state, ModelPass pass) {
  switch (pass) {
    case ModelPass::Ordinary:
    case ModelPass::EnvBody:
    case ModelPass::MenuBase:
      state.alphaTest = behaviour::kRaceTest;
      break;
    case ModelPass::SceneryBase:
      state.alphaTest = behaviour::kSceneryBaseTest;
      break;
    case ModelPass::SceneryEnvironment:
      state.alphaTest = behaviour::kSceneryEnvironmentTest;
      break;
    case ModelPass::Colour:
      state.alphaTest = {true, Compare::Greater, 0x60, AlphaFail::ColourOnly};
      state.write.markAlpha = true;
      break;
    case ModelPass::AlphaOnly:
      state.alphaTest = {true, Compare::Greater, 0x00, AlphaFail::Keep};
      state.write.colour = false;
      break;
    case ModelPass::EnvWheel:
      state.alphaTest = {true, Compare::Never, 0x00, AlphaFail::ColourOnly};
      state.write.markAlpha = true;
      state.markTest = MarkTest::PassWhereClear;
      break;
  }
}

// The classification of a block the draw takes the stream's blend of, or the refusal that names the equation (D103: no equation is taken as source over without being one).
core::Outcome<StreamBlend> streamBlendOf(const geo::Material& lifted) {
  using Result = core::Outcome<StreamBlend>;
  const std::optional<StreamBlend> classified = classifyBlend(lifted);
  if (!classified) return Result::failure("a block states the blend " + describeBlend(lifted.blend) + ", which is neither source over, add nor replace (the renderer has no state for it)");
  return Result::success(*classified);
}

// The blend equation of a car draw: the surface passes take the classification of the stream's, the reflection passes their own.
// A blend the stream states and the renderer has no state for is refused, only where the stream's blend is the one drawn (D103).
core::Outcome<BlendState> carBlendOf(const geo::Material& lifted, ModelPass pass) {
  using Result = core::Outcome<BlendState>;
  if (pass == ModelPass::SceneryBase) return Result::success({});   // ALPHA 0x64 with the fixed 0x80: (Cs - Cd) + Cd, the draw's colour as it is
  if (pass == ModelPass::MenuBase) return Result::success(behaviour::kSourceOver);   // the menus' ALPHA 0x44, whatever the part data's (it writes none)
  if (pass == ModelPass::EnvBody || pass == ModelPass::SceneryEnvironment) return Result::success({true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::Fixed, BlendTerm::Destination, kWholeReflection});
  // (the wheels' environment reads the picture's alpha where the wheel's own base draw wrote it, not the course's: `makeItemSteps` relies on that)
  if (pass == ModelPass::EnvWheel) return Result::success({true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::DestinationAlpha, BlendTerm::Destination, 0});
  const core::Outcome<StreamBlend> classified = streamBlendOf(lifted);
  if (!classified.ok()) return Result::failure(classified.error);
  return Result::success(blendOfStream(classified.value));
}

}  // namespace

core::Outcome<Material> convertCourseMaterial(const geo::Material& lifted, const MaterialContext& context) {
  using Result = core::Outcome<Material>;
  Material m = worldSurface(lifted, context);
  const core::Outcome<StreamBlend> blend = streamBlendOf(lifted);
  if (!blend.ok()) return Result::failure(blend.error);
  // A source-over surface with nothing translucent in it is drawn as it is: its alpha is one, and a blend and a test of one change nothing (an added surface still adds: Cs + Cd).
  if (blend.value == StreamBlend::Add || (blend.value == StreamBlend::Over && context.translucent)) {
    m.state.output.blend = blendOfStream(blend.value);
    m.state.output.alphaTest = behaviour::kRaceTest;
  }
  return Result::success(std::move(m));
}

Material convertBlinkStripMaterial(const geo::Material& lifted, const MaterialContext& context) {
  // The program 0x60 sets the strips' blend and test itself (ALPHA 0x48, TEST 0x5164D in the capture), so the stream states neither (the lifted blend of the real courses is the zero equation): the state is the game's, not the lift's.
  Material m = worldSurface(lifted, context);
  m.state.output.blend = behaviour::kAdditive;
  m.state.output.alphaTest = behaviour::kBlinkStripTest;
  return m;
}

core::Outcome<Material> convertRedrawnCourseMaterial(const geo::Material& lifted, const MaterialContext& context) {
  auto m = convertCourseMaterial(lifted, context);
  if (m.ok()) m.value.state.output.write.alpha = true;
  return m;
}

Material convertGlassMaterial(const geo::Material& lifted, const MaterialContext& context) {
  Material m = worldSurface(lifted, context);
  m.state.output.blend = behaviour::kSourceOver;
  m.state.output.alphaTest = behaviour::kGlassTest;
  m.state.output.depth.write = false;
  m.state.output.write.alpha = false;
  m.state.output.markTest = MarkTest::PassWhereClear;
  m.wrapU = Wrap::Repeat;   // the panorama wraps round the building (observed on r4: the batch's own clamp, left from its facade, scores 21.6 against 15.7 for repeat over the glass pixels, five frames)
  m.wrapV = Wrap::Clamp;
  m.regionMinU = m.regionMaxU = m.regionMinV = m.regionMaxV = 0;
  return m;
}

Material convertSkyMaterial(const geo::Material& lifted, const MaterialContext& context, std::size_t record) {
  Material m = worldSurface(lifted, context);
  m.state.output.blend = behaviour::kSkyRecordBlend.at(record);
  m.state.output.depth.write = false;  // the sky is behind everything and writes no depth
  return m;
}

core::Outcome<Material> convertCarMaterial(const geo::Material& lifted, const CarSurface& surface, ModelPass pass) {
  using Result = core::Outcome<Material>;
  const bool reflection = pass == ModelPass::EnvBody || pass == ModelPass::EnvWheel || pass == ModelPass::SceneryEnvironment;
  Material m;
  m.fogged = !reflection && lifted.primitive.fogged;  // the reflection is not fogged: the base draw's fog is already in the picture it adds to
  m.lit = surface.lit;
  m.paintColour = surface.paintColour;
  const bool textured = surface.texture != kNoTexture;
  if (textured) {
    applySampling(m, lifted, surface.texture);
    m.mipmapped = false;  // the car's textures have their one level
    m.maxMipLevel = 0;
    m.lodBias = 0.0f;
  }
  applyCarPass(m.state.output, pass);
  const core::Outcome<BlendState> blend = carBlendOf(lifted, pass);
  if (!blend.ok()) return Result::failure(blend.error);
  m.state.output.blend = blend.value;
  m.state.shade.function = lifted.function == geo::TextureFunction::Decal ? TextureFunction::Decal : TextureFunction::Modulate;
  m.state.shade.textureAlpha = textured && lifted.textureHasAlpha;
  m.state.shade.vertexColour = textured || reflection ? VertexColourUnit::Over128 : VertexColourUnit::Over255;
  return Result::success(std::move(m));
}

std::uint64_t hashMaterial(const Material& material) {
  using core::mixValue;
  static_assert(sizeof(Material) == 52);
  // The structured binding names every member: one added to Material stops the build here until it is hashed.
  const auto& [texture, fogged, lit, paintColour, magnify, minify, mipmapped, maxMipLevel, billboard, frontOnly, state, lodBias, wrapU, wrapV, regionMinU, regionMaxU, regionMinV, regionMaxV, aniso] = material;
  std::uint64_t h = mixValue(core::kFnvOffset, texture);
  h = mixValue(mixValue(mixValue(h, fogged), lit), paintColour);
  h = mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(h, magnify), minify), mipmapped), maxMipLevel), billboard), frontOnly), lodBias);
  h = hashPassState(h, state);
  h = mixValue(mixValue(h, wrapU), wrapV);
  h = mixValue(mixValue(mixValue(mixValue(h, regionMinU), regionMaxU), regionMinV), regionMaxV);
  return aniso ? mixValue(h, aniso) : h;   // (mixed only when set: every hash of a scene the player's texture filtering did not touch is what it was)
}

}  // namespace kamata::render

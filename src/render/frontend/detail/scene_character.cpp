#include "render/frontend/detail/scene_parts.h"

#include <memory>

#include "render/frontend/character_geometry.h"

namespace kamata::render::detail {

namespace {

BlendTerm termOf(assets::BlendInput input) {
  switch (input) {
    case assets::BlendInput::Source: return BlendTerm::Source;
    case assets::BlendInput::Destination: return BlendTerm::Destination;
    case assets::BlendInput::Zero: return BlendTerm::Zero;
  }
  return BlendTerm::Zero;
}

BlendFactor factorOf(assets::BlendFactor factor) {
  switch (factor) {
    case assets::BlendFactor::SourceAlpha: return BlendFactor::SourceAlpha;
    case assets::BlendFactor::DestinationAlpha: return BlendFactor::DestinationAlpha;
    case assets::BlendFactor::Constant: return BlendFactor::Fixed;
  }
  return BlendFactor::Fixed;
}

AlphaFail failOf(assets::AlphaFailAction action) {
  switch (action) {
    case assets::AlphaFailAction::Keep: return AlphaFail::Keep;
    case assets::AlphaFailAction::ColourAndAlphaOnly: return AlphaFail::ColourOnly;   // (the scene's ColourOnly writes the colour and the alpha, not the depth)
    case assets::AlphaFailAction::DepthOnly: return AlphaFail::DepthOnly;
    case assets::AlphaFailAction::ColourOnly: return AlphaFail::RgbOnly;
  }
  return AlphaFail::Keep;
}

Compare depthCompareOf(const assets::CharacterDrawMode& mode) {
  if (!mode.depthTest) return Compare::Always;
  switch (mode.depthFunction) {
    case assets::DepthFunction::Never: return Compare::Never;
    case assets::DepthFunction::Always: return Compare::Always;
    case assets::DepthFunction::GreaterEqual: return Compare::GreaterEqual;
    case assets::DepthFunction::Greater: return Compare::Greater;
  }
  return Compare::Always;
}

// The material of a character pass (docs/behaviour/cinematic.md 7.2): the picture sampled bilinear and repeating (`CharacterSampling`), the vertex colour over 128 (the lit colour's bytes, or the mode's constant), the
// texture's alpha read when the part's register says so, and the state the mode decodes to. The draw is blended always (the packet's PRIM has ABE); a mode that does not blend has a factor that keeps the picture.
Material characterMaterial(const assets::CharacterDrawMode& mode, TextureId texture, bool decal, bool textureAlpha) {
  Material m;
  m.texture = texture;
  m.magnify = m.minify = Filter::Linear;
  m.wrapU = m.wrapV = Wrap::Repeat;
  OutputState& output = m.state.output;
  output.blend = {true, termOf(mode.blend.a), termOf(mode.blend.b), factorOf(mode.blend.c), termOf(mode.blend.d), mode.blend.constant};
  const bool lerpByConstant = mode.blend.a == assets::BlendInput::Source && mode.blend.b == assets::BlendInput::Destination && mode.blend.c == assets::BlendFactor::Constant;   // (Cs - Cd) * constant + Cd: the pipeline's blend constant
  output.alphaTest = {mode.alphaTest.enabled, static_cast<Compare>(mode.alphaTest.function), mode.alphaTest.reference, failOf(mode.alphaTest.onFail)};
  output.depth = {depthCompareOf(mode), mode.depthWrite};
  output.write = {true, true, mode.setDestinationAlpha};
  if (lerpByConstant && mode.blend.constant == 0) output.write = {false, false, false};   // by 0: the picture stays and only the depth is written (the occluder of part 11)
  output.write.alphaBelowOne = true;   // the alpha these passes write without marking it is the texture's times the vertex's, below one (cinematic.md 6.3; D915)
  if (mode.destinationAlpha.enabled) {
    output.markTest = mode.destinationAlpha.mustBeSet ? MarkTest::PassWhereSet : MarkTest::PassWhereClear;
  }
  m.state.shade.function = decal ? TextureFunction::Decal : TextureFunction::Modulate;
  m.state.shade.textureAlpha = textureAlpha;
  return m;
}

// The shadow (mode 5, docs/formats/CINEMATIC.md 7.7): `Cd x 0x40/0x80` (the lerp from black towards the picture by a constant: `(Cs - Cd) * 0x40/0x80 + Cd` with a black source) where the picture's alpha bit 7 is set, and the alpha it
// writes (the vertex's 0x50, bit 7 clear) clears the mark, so a pixel two of the shadow's triangles cover is darkened once. Tested against the depth, not written.
Material shadowMaterial() {
  Material m;
  m.texture = kNoTexture;
  OutputState& output = m.state.output;
  output.blend = {true, BlendTerm::Source, BlendTerm::Destination, BlendFactor::Fixed, BlendTerm::Destination, 0x40};
  output.depth = {Compare::GreaterEqual, false};
  output.write = {true, true, false};
  output.markTest = MarkTest::PassWhereSet;
  return m;
}

}  // namespace

core::Status addCharacter(SceneBuilder& builder, const assets::CinematicCharacterDraw& draw, const assets::CinematicCharacter* character) {
  if (draw.pictures.empty()) return core::done();
  Scene& scene = builder.scene();
  if (character != nullptr) {
    auto built = buildCharacterGeometry(*character, draw);
    if (!built.ok()) return core::failed("the character's geometry: " + built.error);
    built.value.geometry.mesh = builder.addMesh(std::move(built.value.mesh));
    scene.cinematic.character.geometry = std::make_shared<const SceneCharacterGeometry>(std::move(built.value.geometry));
  }
  const auto first = static_cast<std::uint32_t>(scene.textures.size());
  for (const assets::CharacterPicture& picture : draw.pictures) {
    SceneTextureLevel level;
    level.width = picture.width;
    level.height = picture.height;
    level.texels.resize(std::size_t{picture.width} * picture.height);
    for (std::size_t i = 0; i < level.texels.size(); ++i) {   // red in the low byte, alpha in the high one: the picture's RGBA8 bytes as they are
      level.texels[i] = std::uint32_t{picture.rgba[4 * i]} | std::uint32_t{picture.rgba[4 * i + 1]} << 8 | std::uint32_t{picture.rgba[4 * i + 2]} << 16 | std::uint32_t{picture.rgba[4 * i + 3]} << 24;
    }
    scene.textures.push_back({{std::move(level)}});
  }
  const auto textureOf = [&](std::int32_t picture) { return picture < 0 ? kNoTexture : TextureId{first + static_cast<std::uint32_t>(picture)}; };
  const auto passOf = [&](const assets::CharacterExtraPass& pass) {
    return pass.present ? builder.addMaterial(characterMaterial(pass.mode, textureOf(pass.picture), false, true)) : kNoMaterial;
  };
  scene.cinematic.character.present = true;
  for (std::size_t i = 0; i < scene.cinematic.character.parts.size(); ++i) {
    const assets::CharacterPartDraw& part = draw.parts[i];
    SceneCharacterPart& out = scene.cinematic.character.parts[i];
    out.own = builder.addMaterial(characterMaterial(assets::characterDrawMode(part.mode), textureOf(part.picture), part.function == assets::TextureFunction::Decal, part.hasAlphaChannel));
    out.prelude = passOf(part.prelude);
    out.environment = passOf(part.environment);
  }
  scene.cinematic.character.shadow = builder.addMaterial(shadowMaterial());
  return core::done();
}

}  // namespace kamata::render::detail

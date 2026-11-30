// The renderer's own model made from the lifted data (src/render/frontend material.h, scene.h): the conversion of a course surface, the widening
// of the game's alpha and the value hash of a scene. What each check protects is stated at it.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "render/frontend/detail/scene_parts.h"
#include "render/frontend/detail/window_reflection.h"
#include "render/frontend/pass_behaviour.h"
#include "assets/render_assets.h"
#include "assets/geometry/car_draw_parts.h"
#include "render/frontend/material.h"
#include "render/frontend/prepare_scene.h"
#include "render/frontend/scene.h"

using namespace kamata::render;
namespace geo = kamata::assets::geometry;

namespace {

// `convertCourseMaterial` of a block the tests know is classified (D103: an unknown blend is refused, below).
Material courseMaterialOf(const geo::Material& lifted, const MaterialContext& context) {
  const auto made = convertCourseMaterial(lifted, context);
  CHECK(made.ok());
  return made.value;
}

// `convertCarMaterial` of a block the tests know is classified (D103: an unknown blend is refused, below).
Material carMaterialOf(const geo::Material& lifted, const CarSurface& surface, ModelPass pass) {
  const auto made = convertCarMaterial(lifted, surface, pass);
  CHECK(made.ok());
  return made.value;
}

geo::Material liftedTextured() {
  geo::Material m;
  m.primitive.textured = true;
  m.primitive.blended = true;
  m.primitive.fogged = true;
  m.blend = {geo::ColourSource::Source, geo::ColourSource::Destination, geo::AlphaSource::Source, geo::ColourSource::Destination, 0};  // the game's default: source over
  return m;
}

// A course texture of one texel, one level, in the game's colour words (0x80 opaque): the loader's table holds the course's textures indexed (docs/status/k8/memory.md P1).
kamata::assets::CourseTexture oneTexel(std::uint32_t gameWord) {
  kamata::assets::CpuTexture level;
  level.width = level.height = 1;
  level.colours = {gameWord};
  return kamata::assets::CourseTexture{{level}};
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runSceneUnit() {
  // A translucent surface the stream leaves at the game's default blend (source over, ALPHA 0x44) runs under the game's blend and alpha test (the race's 0x5140D: greater than 0x40, a failing pixel
  // still writes its colour); one whose blend the stream writes as a replacement (A = B, D = the source: the colour of the source whatever the alpha) is drawn as it is, with no blend and no test;
  // an unblended primitive too; so is a blended one with nothing translucent in it. The course writes colour and leaves the picture's alpha alone (it reads its texture's alpha).
  const MaterialContext picture{TextureId{7}, true};
  const Material splits = courseMaterialOf(liftedTextured(), picture);
  CHECK(splits.texture == TextureId{7} && splits.fogged && splits.state.output.blend == behaviour::kSourceOver && splits.state.output.alphaTest == behaviour::kRaceTest);
  CHECK((splits.state.output.depth == DepthState{Compare::GreaterEqual, true} && splits.state.output.write == WriteState{true, false, false} && splits.state.shade.textureAlpha));
  const auto drawnAsItIs = [](const Material& m) { return !m.state.output.blend.enabled && !m.state.output.alphaTest.enabled; };
  geo::Material replacing = liftedTextured();
  replacing.blend = {geo::ColourSource::Zero, geo::ColourSource::Zero, geo::AlphaSource::Fixed, geo::ColourSource::Source, 0};
  CHECK(drawnAsItIs(courseMaterialOf(replacing, picture)));
  // A stream that never writes the blend leaves the lifter's all-zero value: the game's default, source over.
  geo::Material unwritten = liftedTextured();
  unwritten.blend = {};
  unwritten.blend.a = unwritten.blend.b = unwritten.blend.d = geo::ColourSource::Source;
  unwritten.blend.c = geo::AlphaSource::Source;
  CHECK(courseMaterialOf(unwritten, picture).state.output.blend == behaviour::kSourceOver);
  geo::Material unblended = liftedTextured();
  unblended.primitive.blended = false;
  CHECK(drawnAsItIs(courseMaterialOf(unblended, picture)));
  CHECK(drawnAsItIs(courseMaterialOf(liftedTextured(), {TextureId{7}, false})));
  geo::Material added = liftedTextured();
  added.blend = {geo::ColourSource::Source, geo::ColourSource::Zero, geo::AlphaSource::Source, geo::ColourSource::Destination, 0};
  CHECK(courseMaterialOf(added, picture).state.output.blend == behaviour::kAdditive);
  CHECK(courseMaterialOf(added, {TextureId{7}, false}).state.output.blend == behaviour::kAdditive);   // an added surface adds whatever its alpha: Cs + Cd is not Cs
  {
    // A blinking strip (course-lamps.md 4) is the course's added surface under its own test (0x5164D: reference 0x64) and still writes its depth where the test passes; the course's own keeps 0x40.
    geo::Material zeroEquation = liftedTextured();   // what the real courses' strips lift to: the program sets the blend, the stream states none
    zeroEquation.blend = {};
    for (const geo::Material& lifted : {added, zeroEquation, liftedTextured()}) {
      const Material made = convertBlinkStripMaterial(lifted, picture);
      CHECK(made.state.output.blend == behaviour::kAdditive && made.state.output.alphaTest == behaviour::kBlinkStripTest && made.state.output.alphaTest.reference == 0x64 && made.state.output.depth.write);
    }
    CHECK(courseMaterialOf(added, picture).state.output.alphaTest.reference == 0x40);
  }
  // The sky's records: the blend each call is made under (the gradient and the clouds over, the third piece added), no depth written, the colour alone.
  const Material gradient = convertSkyMaterial(liftedTextured(), picture, 1), clouds = convertSkyMaterial(liftedTextured(), picture, 0), glow = convertSkyMaterial(liftedTextured(), picture, 2);
  CHECK(gradient.state.output.blend == behaviour::kSourceOver && clouds.state.output.blend == behaviour::kSourceOver && glow.state.output.blend == behaviour::kAdditive);
  CHECK((!gradient.state.output.depth.write && !gradient.state.output.alphaTest.enabled && gradient.state.output.write == WriteState{true, false, false}));

  // An untextured surface keeps no texture and no sampling; the vertex colour alone.
  geo::Material flat;
  flat.primitive.gouraud = true;
  flat.sampling.magnifyLinear = true;  // not read: not textured
  const Material flatConverted = courseMaterialOf(flat, {});
  CHECK(flatConverted.texture == kNoTexture && flatConverted.magnify == Filter::Linear && !flatConverted.mipmapped);
  // The vertex colour's unit: an untextured surface's byte is over 255, a textured one's over 128 (docs/behaviour/course-draw-passes.md 2).
  CHECK(flatConverted.state.shade.vertexColour == VertexColourUnit::Over255 && splits.state.shade.vertexColour == VertexColourUnit::Over128);

  // The filters: the minifying filter that reads the levels below the first is `mipmapped`; its own part (nearest or linear) is the filter. A bias
  // counts only when the level of detail is the fixed bias.
  geo::Material sampled = liftedTextured();
  sampled.sampling.magnifyLinear = false;
  sampled.sampling.minify = geo::MinFilter::LinearMipLinear;
  sampled.sampling.maxMipLevel = 3;
  sampled.sampling.lodBias = -1.5f;
  Material converted = courseMaterialOf(sampled, picture);
  CHECK(converted.magnify == Filter::Nearest && converted.minify == Filter::Linear && converted.mipmapped && converted.maxMipLevel == 3 && converted.lodBias == 0.0f);
  sampled.sampling.lodFromBias = true;
  sampled.sampling.minify = geo::MinFilter::NearestMipNearest;
  converted = courseMaterialOf(sampled, picture);
  CHECK(converted.minify == Filter::Nearest && converted.mipmapped && converted.lodBias == -1.5f);
  sampled.sampling.minify = geo::MinFilter::Linear;
  CHECK(!courseMaterialOf(sampled, picture).mipmapped);
  // D970: a scene prepared for the opening cinematic reads its course pictures at the first level whatever the slope; the race's context leaves the lifted levels alone.
  sampled.sampling.minify = geo::MinFilter::LinearMipLinear;
  const Material firstOnly = courseMaterialOf(sampled, {picture.texture, picture.translucent, MipRule::FirstLevel});
  CHECK(firstOnly.mipmapped && firstOnly.maxMipLevel == 0);
  CHECK(courseMaterialOf(sampled, picture).maxMipLevel == 3);

  // The wrap modes and the region come across.
  geo::Material wrapped = liftedTextured();
  wrapped.wrap.u = geo::WrapMode::RegionClamp;
  wrapped.wrap.v = geo::WrapMode::Clamp;
  wrapped.wrap.minU = 4;
  wrapped.wrap.maxU = 60;
  const Material wrappedConverted = courseMaterialOf(wrapped, picture);
  CHECK(wrappedConverted.wrapU == Wrap::RegionClamp && wrappedConverted.wrapV == Wrap::Clamp && wrappedConverted.regionMinU == 4 && wrappedConverted.regionMaxU == 60);

  // The hash of a material counts every member, and two equal materials hash alike.
  CHECK(hashMaterial(splits) == hashMaterial(courseMaterialOf(liftedTextured(), picture)));
  CHECK(hashMaterial(splits) != hashMaterial(converted));
  Material changed = splits;
  changed.regionMaxV = 1;
  CHECK(hashMaterial(changed) != hashMaterial(splits));

  // The car's material: untextured, lit when the block has normals, the paint where the block takes its colour from the car, fogged as the block is.
  geo::Material blockMaterial;
  blockMaterial.primitive.fogged = true;
  const Material car = carMaterialOf(blockMaterial, {kNoTexture, true, false}, ModelPass::Ordinary);
  CHECK(car.texture == kNoTexture && car.lit && !car.paintColour && car.fogged);
  // A textured block keeps its sampling and wrap, replaces whatever its blend says, and reads no mip levels (a car's texture is one level).
  geo::Material blockTextured = liftedTextured();
  blockTextured.sampling.minify = geo::MinFilter::LinearMipLinear;
  blockTextured.sampling.maxMipLevel = 3;
  blockTextured.sampling.lodFromBias = true;
  blockTextured.sampling.lodBias = -1.0f;
  blockTextured.wrap.u = geo::WrapMode::Clamp;
  const Material carTextured = carMaterialOf(blockTextured, {TextureId{4}, false, true}, ModelPass::Ordinary);
  CHECK(carTextured.texture == TextureId{4} && carTextured.paintColour && carTextured.minify == Filter::Linear && carTextured.wrapU == Wrap::Clamp);
  CHECK(!carTextured.mipmapped && carTextured.maxMipLevel == 0 && carTextured.lodBias == 0.0f);

  // A car's paint is layers: a surface the stream blends goes over what is under it by the texel's alpha (the lifter's all-zero blend, which the stream never wrote, is the game's
  // default source over; the explicit "(Cs - Cd) * As + Cd" too), "(Cs - 0) * As + Cd" adds, and the stream's own replace and a surface that is not blended replace. A paint whose layers
  // all replace is the black picture of the base coat alone (the first bug of the cars' pictures: every layer replaced, so the last, mostly empty, one won).
  const auto blendOf = [&](bool blended, geo::Blend blend) {
    geo::Material block = liftedTextured();
    block.primitive.blended = blended;
    block.blend = blend;
    return carMaterialOf(block, {TextureId{4}, false, false}, ModelPass::Ordinary).state.output.blend;
  };
  const geo::Blend neverWritten{};
  const geo::Blend over{geo::ColourSource::Source, geo::ColourSource::Destination, geo::AlphaSource::Source, geo::ColourSource::Destination, 0};
  const geo::Blend add{geo::ColourSource::Source, geo::ColourSource::Zero, geo::AlphaSource::Source, geo::ColourSource::Destination, 0};
  const geo::Blend replaces{geo::ColourSource::Zero, geo::ColourSource::Zero, geo::AlphaSource::Source, geo::ColourSource::Source, 0};
  const BlendState sourceOver{true, BlendTerm::Source, BlendTerm::Destination, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
  const BlendState addByAlpha{true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::SourceAlpha, BlendTerm::Destination, 0};
  CHECK(blendOf(true, neverWritten) == sourceOver && blendOf(true, over) == sourceOver && blendOf(true, add) == addByAlpha);
  CHECK(blendOf(true, replaces) == BlendState{} && blendOf(false, add) == BlendState{});
  // D103: an equation that is none of the three forms is refused with a message where the stream's blend is the one drawn (the surface passes), not silently drawn as source over; the reflection and scenery
  // base passes set their own blend and take the block whatever it states.
  {
    geo::Material strange = liftedTextured();
    strange.blend = {geo::ColourSource::Destination, geo::ColourSource::Zero, geo::AlphaSource::Fixed, geo::ColourSource::Destination, 0x40};
    for (const ModelPass pass : {ModelPass::Ordinary, ModelPass::Colour, ModelPass::AlphaOnly}) {
      const auto refused = convertCarMaterial(strange, {TextureId{4}, false, false}, pass);
      CHECK(!refused.ok() && refused.error.find("blend") != std::string::npos && refused.error.find("fixed") != std::string::npos);
    }
    for (const ModelPass pass : {ModelPass::EnvBody, ModelPass::EnvWheel, ModelPass::SceneryBase, ModelPass::SceneryEnvironment, ModelPass::MenuBase}) CHECK(convertCarMaterial(strange, {TextureId{4}, false, false}, pass).ok());
    // The course's surfaces refuse it too (the sky and the glass set their own blend, the stream's is not read).
    CHECK(!convertCourseMaterial(strange, {TextureId{4}, false}).ok() && !convertRedrawnCourseMaterial(strange, {TextureId{4}, true}).ok());
    CHECK(convertSkyMaterial(strange, {TextureId{4}, false}, 0).texture == TextureId{4} && convertGlassMaterial(strange, {TextureId{4}, false}).texture == TextureId{4});
    strange.primitive.blended = false;   // a surface that is not blended has no equation to refuse
    CHECK(convertCourseMaterial(strange, {TextureId{4}, false}).ok());
    CHECK(convertCarMaterial(strange, {TextureId{4}, false, false}, ModelPass::Ordinary).ok());
  }
  CHECK(hashMaterial(carMaterialOf(liftedTextured(), {TextureId{4}, false, false}, ModelPass::Ordinary)) != hashMaterial([&] {
    Material m = carMaterialOf(liftedTextured(), {TextureId{4}, false, false}, ModelPass::Ordinary);
    m.state.output.blend.b = m.state.output.blend.b == BlendTerm::Zero ? BlendTerm::Destination : BlendTerm::Zero;
    return m;
  }()));

  // The state of each pass (docs/behaviour/car-draw-passes.md 2): the test with its fail action, the masks, the mark, the test of the mark and the blend.
  const auto passState = [&](ModelPass pass, geo::Material block = liftedTextured()) { return carMaterialOf(block, {TextureId{4}, false, false}, pass).state; };
  const OutputState ordinary = passState(ModelPass::Ordinary).output, colour = passState(ModelPass::Colour).output, alphaOnly = passState(ModelPass::AlphaOnly).output;
  CHECK((ordinary.alphaTest == AlphaTestState{true, Compare::Greater, 0x40, AlphaFail::ColourOnly} && ordinary.write == WriteState{true, true, false} && ordinary.markTest == MarkTest::Off));
  CHECK((colour.alphaTest == AlphaTestState{true, Compare::Greater, 0x60, AlphaFail::ColourOnly} && colour.write == WriteState{true, true, true}));
  CHECK((alphaOnly.alphaTest == AlphaTestState{true, Compare::Greater, 0x00, AlphaFail::Keep} && alphaOnly.write == WriteState{false, true, false}));
  const OutputState body = passState(ModelPass::EnvBody).output, wheel = passState(ModelPass::EnvWheel).output;
  CHECK((body.blend == BlendState{true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::Fixed, BlendTerm::Destination, 0x80} && body.alphaTest == ordinary.alphaTest));
  CHECK((wheel.blend == BlendState{true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::DestinationAlpha, BlendTerm::Destination, 0} && wheel.markTest == MarkTest::PassWhereClear &&
        wheel.write.markAlpha && wheel.alphaTest.compare == Compare::Never && wheel.alphaTest.onFail == AlphaFail::ColourOnly));
  // Which of the two a part's reflection takes (car-draw-passes.md 3.1): the body set's is always the whole add; the wheel set's is weighted by the picture's alpha at the levels 1 and 2 only, where the wheels'
  // group is drawn with the colour and alpha-only passes that leave that alpha, and is the whole add at the levels 0, 3 and 4.
  static_assert(geo::kCarLodLevels == 5);
  const ModelPass wheelSet[5] = {ModelPass::EnvBody, ModelPass::EnvWheel, ModelPass::EnvWheel, ModelPass::EnvBody, ModelPass::EnvBody};
  for (unsigned level = 0; level < 5; ++level) {
    CHECK(carEnvironmentPass(true, level) == ModelPass::EnvBody);
    CHECK(carEnvironmentPass(false, level) == wheelSet[level]);
  }
  // The stream's blend classifies as before, as an equation now: source over (also the default), add (the lamps), or off.
  geo::Material blended = liftedTextured();
  blended.primitive.blended = true;
  blended.blend = over;
  CHECK((passState(ModelPass::Ordinary, blended).output.blend == BlendState{true, BlendTerm::Source, BlendTerm::Destination, BlendFactor::SourceAlpha, BlendTerm::Destination, 0}));
  blended.blend = add;
  CHECK((passState(ModelPass::Ordinary, blended).output.blend == BlendState{true, BlendTerm::Source, BlendTerm::Zero, BlendFactor::SourceAlpha, BlendTerm::Destination, 0}));
  blended.blend = replaces;
  CHECK((!passState(ModelPass::Ordinary, blended).output.blend.enabled));
  // A menus' model's base (`MenuBase`, results-scenes.md 6.1): the menus' ALPHA 0x44 (source over) and the race's test, whatever blend the part's stream classifies as (the menus write their own).
  for (const geo::Blend& stream : {neverWritten, over, add, replaces}) {
    blended.blend = stream;
    for (const geo::Material& block : {blended, liftedTextured()}) {
      const OutputState menu = passState(ModelPass::MenuBase, block).output;
      CHECK(menu.blend == behaviour::kSourceOver && menu.alphaTest == behaviour::kRaceTest && menu.write == ordinary.write);
    }
  }
  // The texture function and the texture's alpha come from the stream; an untextured part's colour is in units of 255 (a textured one's modulates in units of 128).
  geo::Material decal = liftedTextured();
  decal.function = geo::TextureFunction::Decal;
  decal.textureHasAlpha = true;
  CHECK((passState(ModelPass::Ordinary, decal).shade.function == TextureFunction::Decal && passState(ModelPass::Ordinary, decal).shade.textureAlpha && !passState(ModelPass::Ordinary).shade.textureAlpha));
  CHECK((car.state.shade.vertexColour == VertexColourUnit::Over255 && carTextured.state.shade.vertexColour == VertexColourUnit::Over128));
  // The state is part of a material's hash: the same surface in two passes is two materials.
  CHECK((hashMaterial(carMaterialOf(liftedTextured(), {TextureId{4}, false, false}, ModelPass::Colour)) != hashMaterial(carMaterialOf(liftedTextured(), {TextureId{4}, false, false}, ModelPass::AlphaOnly))));

  // Every number of the state is in the hash (a nested one left out would pass the check above).
  {
    const Material base = carMaterialOf(liftedTextured(), {TextureId{4}, false, false}, ModelPass::Ordinary);
    const auto differs = [&](auto change) {
      Material m = base;
      change(m.state);
      return hashMaterial(m) != hashMaterial(base);
    };
    CHECK(differs([](PassState& c) { c.output.blend.enabled = !c.output.blend.enabled; }) && differs([](PassState& c) { c.output.blend.a = BlendTerm::Zero; }) && differs([](PassState& c) { c.output.blend.b = BlendTerm::Zero; }) &&
          differs([](PassState& c) { c.output.blend.factor = BlendFactor::Fixed; }) && differs([](PassState& c) { c.output.blend.d = BlendTerm::Zero; }) && differs([](PassState& c) { c.output.blend.fixed = 1; }));
    CHECK(differs([](PassState& c) { c.output.alphaTest.enabled = !c.output.alphaTest.enabled; }) && differs([](PassState& c) { c.output.alphaTest.compare = Compare::Never; }) && differs([](PassState& c) { c.output.alphaTest.reference = 1; }) &&
          differs([](PassState& c) { c.output.alphaTest.onFail = AlphaFail::RgbOnly; }));
    CHECK(differs([](PassState& c) { c.output.depth.compare = Compare::Never; }) && differs([](PassState& c) { c.output.depth.write = !c.output.depth.write; }) && differs([](PassState& c) { c.output.write.colour = !c.output.write.colour; }) &&
          differs([](PassState& c) { c.output.write.alpha = !c.output.write.alpha; }) && differs([](PassState& c) { c.output.write.markAlpha = !c.output.write.markAlpha; }));
    CHECK(differs([](PassState& c) { c.output.markTest = MarkTest::PassWhereSet; }) && differs([](PassState& c) { c.shade.function = TextureFunction::Decal; }) && differs([](PassState& c) { c.shade.textureAlpha = !c.shade.textureAlpha; }) &&
          differs([](PassState& c) { c.shade.vertexColour = VertexColourUnit::Over255; }));
  }

  // The loader's course textures (indexed or the game's colour words, 0x80 opaque, every level made) become the scene's, in the ascending order of their keys: a texture is translucent when any
  // texel expands below 255, its levels keep their sizes and its key finds its id; their texels come with the crop (docs/status/k8/memory.md P1: `applyTextureCrops`, checked below).
  geo::TextureKey lowKey, highKey;
  lowKey.base = 10;
  highKey.base = 20;
  const auto colourLevel = [](std::uint32_t width, std::uint32_t height, std::vector<std::uint32_t> words) {
    kamata::assets::CpuTexture level;
    level.width = width;
    level.height = height;
    level.colours = std::move(words);
    return level;
  };
  const kamata::assets::CourseTexture opaque{{colourLevel(2, 2, {0x80112233u, 0x80445566u, 0x80112233u, 0x80445566u}), colourLevel(1, 1, {0x80778899u})}};
  const kamata::assets::CourseTexture glass{{colourLevel(2, 1, {0x80112233u, 0x40445566u}), colourLevel(1, 1, {0x80778899u})}};
  kamata::assets::CourseTextures loaded;
  loaded.add(highKey, glass);  // added out of order on purpose
  loaded.add(lowKey, opaque);
  const detail::TextureTable table = detail::buildTextures(loaded);
  CHECK(table.textures.size() == 2 && table.keys.size() == 2 && table.keys[0] == lowKey && table.keys[1] == highKey);
  CHECK(!table.translucent[0] && table.translucent[1]);
  CHECK(table.textures[0].levels.size() == 2 && table.textures[0].levels[1].width == 1 && table.textures[0].levels[1].height == 1);
  CHECK(table.textures[1].levels[0].width == 2 && table.textures[1].levels[0].height == 1 && table.textures[1].levels[0].texels.empty());

  // The blinking strips (docs/behaviour/course-lamps.md 4): a strip batch of the program 0x60 in a block's pass 3 ends in the scene under the strips' own alpha test (0x5164D), through `prepareScene`, whatever blend
  // the lift gives it (the real courses' is the zero equation).
  for (const bool additive : {true, false}) {
    kamata::assets::RenderAssets assets;
    assets.courseTextures = loaded;
    geo::Material strip = liftedTextured();
    strip.texture = lowKey;
    if (additive) strip.blend = {geo::ColourSource::Source, geo::ColourSource::Zero, geo::AlphaSource::Source, geo::ColourSource::Destination, 0};
    else strip.blend = {};
    geo::CourseBlock block;
    block.passes[3].mesh.vertices.resize(3);
    block.passes[3].mesh.indices = {0, 1, 2};
    block.passes[3].mesh.ranges.push_back({0, 3, strip});
    block.passes[3].order = {{geo::BatchKind::Strips, 0x60, 0}};
    assets.course.geometry.blocks.push_back(block);
    const auto made = prepareScene(assets, MipRule::Lifted);
    CHECK(made.ok());
    if (made.ok()) {
      CHECK(made.value.courseLamps.size() == 1 && made.value.courseLamps[0].strips.size() == 1);
      const Material& m = made.value.materials[static_cast<std::size_t>(made.value.courseLamps[0].strips[0].material)];
      CHECK(m.state.output.alphaTest == behaviour::kBlinkStripTest && m.state.output.blend == behaviour::kAdditive);
    }
  }

  // D970: the rule the scene is prepared with. A mipmapped textured course material keeps its lifted levels under `Lifted` (the race) and reads the first level only under `FirstLevel`
  // (the opening cinematic); the two scenes differ.
  {
    kamata::assets::RenderAssets assets;
    assets.courseTextures = loaded;
    geo::Material mip = liftedTextured();
    mip.texture = lowKey;
    mip.sampling.minify = geo::MinFilter::LinearMipLinear;
    mip.sampling.maxMipLevel = 1;
    geo::CourseBlock block;
    block.passes[0].mesh.vertices.resize(3);
    block.passes[0].mesh.indices = {0, 1, 2};
    block.passes[0].mesh.ranges.push_back({0, 3, mip});
    block.passes[0].order = {{geo::BatchKind::Strips, 0, 0}};
    assets.course.geometry.blocks.push_back(block);
    assets.course.geometry.sky.push_back(block.passes[0]);
    const auto lifted = prepareScene(assets, MipRule::Lifted);
    const auto first = prepareScene(assets, MipRule::FirstLevel);
    CHECK(lifted.ok() && first.ok());
    if (lifted.ok() && first.ok()) {
      const auto mipmapped = [](const Scene& scene, std::uint32_t maxMip) {
        std::size_t found = 0;
        for (const Material& m : scene.materials) found += m.texture != kNoTexture && m.mipmapped && m.maxMipLevel == maxMip ? 1 : 0;
        return found;
      };
      CHECK(mipmapped(lifted.value, 1) > 0 && mipmapped(lifted.value, 0) == 0);
      CHECK(mipmapped(first.value, 0) > 0 && mipmapped(first.value, 1) == 0);
      CHECK(hashScene(lifted.value) != hashScene(first.value));
      CHECK(hashScene(lifted.value) == hashScene(prepareScene(assets).value));   // the race's rule is the default: its scene does not move
      // The course's textures expanded by the scene (8-bit RGBA, 0x80 opaque becoming 255, the colour bytes as they are), each whole here (too small to cut).
      const std::vector<SceneTexture>& t = lifted.value.textures;
      const std::vector<std::uint32_t> opaqueFirst = {0xFF112233u, 0xFF445566u, 0xFF112233u, 0xFF445566u}, opaqueSecond = {0xFF778899u}, glassFirst = {0xFF112233u, 0x7F445566u};
      CHECK(t.size() >= 2 && t[0].levels.size() == 2 && t[0].levels[0].texels == opaqueFirst && t[0].levels[1].texels == opaqueSecond);
      CHECK(t.size() >= 2 && t[1].levels[0].texels == glassFirst && !t[0].crop.cropped() && !t[1].crop.cropped());
    }
  }

  // The preparation over data made here: a course of one block (two neighbouring ranges of one material join into one item, the pass 1 is empty), a sky
  // record, a car model whose parts have a lit block (type 4), a block that takes the paint (type 10) and a shadow of four points sorted around their centre.
  {
    kamata::assets::RenderAssets assets;
    geo::CourseGeometry& course = assets.course.geometry;
    geo::CourseBlock block;
    geo::Mesh<geo::CourseVertex>& mesh = block.passes[0].mesh;
    mesh.vertices.resize(4);
    mesh.indices = {0, 1, 2, 2, 1, 3, 0, 2, 3};
    geo::Material flatMaterial;
    flatMaterial.primitive.gouraud = true;
    mesh.ranges.push_back({0, 6, flatMaterial});
    mesh.ranges.push_back({6, 3, flatMaterial});
    block.passes[0].order = {{geo::BatchKind::Strips, 0, 0}, {geo::BatchKind::Strips, 0, 1}};   // the lifter lists each strip batch in the pass's order
    course.blocks.push_back(block);
    course.sky.push_back(block.passes[0]);

    // A model of the race (number 2) with the body set of the longest model (the environment piece is part 14) and the wheel set with its hub faces: the first range of every
    // part is a lit block that names a texture, the second a block that takes the paint and names none.
    geo::Material paintedMaterial;
    paintedMaterial.primitive.textured = true;
    paintedMaterial.texture.base = 40;
    geo::CarPart carPart;
    carPart.mesh.vertices.resize(3);
    geo::CarRange lit, painted;
    lit.draw = {0, 3, paintedMaterial};
    lit.blockType = 4;
    painted.draw = {3, 3, geo::Material{}};
    painted.blockType = 10;
    carPart.mesh.indices = {0, 1, 2, 0, 2, 1};
    carPart.mesh.ranges = {lit, painted};
    geo::CarModel model;
    model.body = std::vector<geo::CarPart>(15, carPart);
    model.wheels = std::vector<geo::CarPart>(18, carPart);
    geo::ShadowPiece piece;
    piece.points = {{10.0f, 0.0f, 10.0f}, {-10.0f, 0.0f, -10.0f}, {10.0f, 0.0f, -10.0f}, {-10.0f, 0.0f, 10.0f}};  // not in order around the centre
    model.shadow.push_back(piece);
    assets.carLod.rows[static_cast<unsigned>(geo::CarLodRow::Underbody)] = {1, 1, 1, 0, 0, 0, 0, 0};
    assets.carLod.rows[static_cast<unsigned>(geo::CarLodRow::FixedWheels)] = {4, 4, 4, 0, 0, 0, 0, 0};
    assets.carModels[2] = model;  // the race has the model number 2 only
    // Its one car: the states of the texture cache its parts draw with hold the key, at the pool's one texture.
    kamata::assets::RenderCar firstCar;
    firstCar.model = 2;
    for (unsigned level = 0; level < geo::kCarLodLevels; ++level) {
      for (const kamata::assets::CarDrawnPart& drawn : kamata::assets::carDrawnParts(assets.carLod, 2, level)) {
        const auto& states = firstCar.levels[level];
        const bool known = std::any_of(states.begin(), states.end(), [&](const kamata::assets::RenderCarState& s) { return s.chainsPlayed == drawn.chainsPlayed; });
        if (!known) firstCar.levels[level].push_back({drawn.chainsPlayed, {{paintedMaterial.texture, 0}}});
      }
    }
    assets.cars.push_back(firstCar);
    assets.carTextures.push_back(kamata::assets::RenderTexture{1, 1, {{0xFF0000FFu}}});
    const auto prepared = prepareScene(assets);
    CHECK(prepared.ok());
    if (prepared.ok()) {
      const Scene& made = prepared.value;
      CHECK(made.courseBlocks.size() == 1 && made.courseBlocks[0][0].items.size() == 1 && made.courseBlocks[0][0].items[0].indexCount == 9);
      CHECK(made.courseBlocks[0][1].items.empty() && made.sky.size() == 1);
      CHECK(made.cars.size() == 1 && made.cars[0].model == 2 && made.textures.size() == 4 + 4);
      // The parts drawn per level: the wheels and their hub faces (twice at levels 1 and 2: the game draws the group after each of two hub-face chains), the fixed pieces, the shell
      // (twice: the game draws its group in two calls) and the underbody (twice: the glass's two calls; 16 at level 0, 24 at 1 and 2; the environment piece makes 17 and 25), the wheels and the shell at 3 (6), the shell at 4 (2). The environment piece
      // (levels 0 and 1) is a part of its own kind, which the frame draws for a car with a reflection map; the frame chooses between a wheel's tyre and its hub face.
      const auto& levels = made.cars[0].levels;
      CHECK(levels[0].size() == 17 && levels[1].size() == 25 && levels[2].size() == 24 && levels[3].size() == 6 && levels[4].size() == 2);
      CHECK(levels[0][0].frame == CarFrame::Car && levels[0][1].frame == CarFrame::SpinningWheel && levels[0][1].kind == SceneCarPartKind::Wheel && levels[0][4].frameIndex == 3 &&
            levels[0][5].kind == SceneCarPartKind::HubFace && levels[0][5].frame == CarFrame::SpinningWheel && levels[0][9].frame == CarFrame::FixedWheel && levels[0][13].frame == CarFrame::Car);
      // The underbody's later call is the glass proper, in the glass pass; its first call (the head of the list) and the rest are bodies; a level without the second call has no glass (D523).
      CHECK(levels[0][16].pass == SceneCarPartPass::Glass && levels[0][0].pass == SceneCarPartPass::Bodies && levels[0][15].pass == SceneCarPartPass::Bodies);
      for (std::size_t level = 0; level < levels.size(); ++level) {
        const auto glassCount = std::count_if(levels[level].begin(), levels[level].end(), [](const SceneCarPart& p) { return p.pass == SceneCarPartPass::Glass; });
        CHECK(glassCount == (level < 3 ? 1 : 0));
      }
      const MeshDraws& part = levels[0][13].draws;  // the shell
      CHECK(part.items.size() == 2);
      const Material& litMaterial = made.materials[static_cast<std::size_t>(part.items[0].material)];
      const Material& paintMaterial = made.materials[static_cast<std::size_t>(part.items[1].material)];
      CHECK(litMaterial.lit && !litMaterial.paintColour && litMaterial.texture == TextureId{0});  // the one car texture, after no course textures
      CHECK(!paintMaterial.lit && paintMaterial.paintColour && paintMaterial.texture == kNoTexture);
      const SceneMesh& shadow = made.meshes[static_cast<std::size_t>(made.cars[0].shadow.mesh)];
      // The shadow is a prism per piece: a four-point piece makes the cap (4 vertices, 2 triangles), the end (4 vertices at the extrusion's depth, 2 triangles) and four walls (8 triangles).
      CHECK(shadow.vertices.size() == 8 && shadow.indices.size() == 36);
      // Sorted around the centre: the two triangles of a convex quad do not cross, so consecutive vertices are neighbours, not opposite corners.
      const auto opposite = [&](std::uint32_t a, std::uint32_t b) { return shadow.vertices[a].position[0] == -shadow.vertices[b].position[0] && shadow.vertices[a].position[2] == -shadow.vertices[b].position[2]; };
      CHECK(!opposite(0, 1) && !opposite(1, 2) && !opposite(2, 3));
      CHECK(shadow.vertices[0].position[1] == 0.0f && shadow.vertices[4].position[1] > 20.0f && shadow.vertices[4].position[1] < 23.0f);   // the cap at the car's plane, the end about 21 below it
      // Every triangle winds outward: its normal (the cross product of two edges) points away from the prism's centre, which is the cap's centre and a half of the extrusion below.
      float centre[3] = {0.0f, 0.5f * shadow.vertices[4].position[1], 0.0f};
      unsigned outward = 0;
      for (std::size_t t = 0; t + 2 < shadow.indices.size(); t += 3) {
        const float* a = shadow.vertices[shadow.indices[t]].position;
        const float* b = shadow.vertices[shadow.indices[t + 1]].position;
        const float* c = shadow.vertices[shadow.indices[t + 2]].position;
        const float e1[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, e2[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float n[3] = {e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]};
        const float mid[3] = {(a[0] + b[0] + c[0]) / 3.0f - centre[0], (a[1] + b[1] + c[1]) / 3.0f - centre[1], (a[2] + b[2] + c[2]) / 3.0f - centre[2]};
        if (n[0] * mid[0] + n[1] * mid[1] + n[2] * mid[2] > 0.0f) ++outward;
      }
      CHECK(outward == 12);
      CHECK(hashScene(made) == hashScene(prepareScene(assets).value));  // two preparations give one scene
      CHECK(hashScene(made) == hashScene(prepareScene(assets, MipRule::Lifted).value));   // the race's options are the default: its scene (and every golden over it) does not move (D970)
    }
    // Two cars of one model share the model's meshes and have their own materials: the second car's texture is another picture of the pool.
    {
      kamata::assets::RenderAssets two = assets;
      kamata::assets::RenderCar second = firstCar;
      for (auto& states : second.levels) {
        for (kamata::assets::RenderCarState& state : states) state.textures[paintedMaterial.texture] = 1;
      }
      two.cars.push_back(second);
      two.carTextures.push_back(kamata::assets::RenderTexture{1, 1, {{0xFF00FF00u}}});
      const auto both = prepareScene(two);
      CHECK(both.ok());
      if (both.ok()) {
        const Scene& made = both.value;
        const MeshDraws& first = made.cars[0].levels[0][8].draws;
        const MeshDraws& other = made.cars[1].levels[0][8].draws;
        CHECK(first.mesh == other.mesh && made.cars[0].shadow.mesh == made.cars[1].shadow.mesh && first.items[0].material != other.items[0].material);
        CHECK(made.materials[static_cast<std::size_t>(other.items[0].material)].texture == TextureId{1} && made.textures.size() == 5 + 4);
      }
    }
    // A model with a hinged extra piece (model 8: the row of its piece names a part the model has): the scene's car holds the hinge and the piece's part sits in the hinge's frame, at every level that draws it;
    // every other part keeps its frame. Without the hinge in the assets the same piece stays in the car's frame.
    {
      kamata::assets::RenderAssets hinged = assets;
      hinged.carModels[8] = hinged.carModels[2];
      hinged.carLod.rows[static_cast<unsigned>(geo::CarLodRow::ExtraClass8)] = {1, 1, 1, 1, 0, 0, 0, 0};
      kamata::assets::RenderCar lampCar;
      lampCar.model = 8;
      for (unsigned level = 0; level < geo::kCarLodLevels; ++level) {
        for (const kamata::assets::CarDrawnPart& drawn : kamata::assets::carDrawnParts(hinged.carLod, 8, level)) {
          const auto& states = lampCar.levels[level];
          const bool known = std::any_of(states.begin(), states.end(), [&](const kamata::assets::RenderCarState& s) { return s.chainsPlayed == drawn.chainsPlayed; });
          if (!known) lampCar.levels[level].push_back({drawn.chainsPlayed, {{paintedMaterial.texture, 0}}});
        }
      }
      hinged.cars = {lampCar};
      const auto countAtHinge = [](const Scene& made) {
        std::size_t count = 0;
        for (const SceneCarPart& part : made.cars[0].levels[0]) count += part.frame == CarFrame::ExtraPiece && part.frameIndex == 0 ? 1u : 0u;
        return count;
      };
      const auto without = prepareScene(hinged);
      CHECK(without.ok());
      if (without.ok()) CHECK(!without.value.cars[0].hinges[0].present && countAtHinge(without.value) == 0);
      hinged.carExtraHinges[0] = {8, 0, kamata::assets::CarExtraTurn::Steering, {0.0f, -4.0f, 51.0f}, true, 0.5f};
      const auto with = prepareScene(hinged);
      CHECK(with.ok());
      if (with.ok()) {
        const SceneCarHinge& hinge = with.value.cars[0].hinges[0];
        CHECK(hinge.present && hinge.turn == CarHingeTurn::Steering && hinge.hinge == (std::array<float, 3>{0.0f, -4.0f, 51.0f}) && hinge.hasFixedTurn && hinge.fixedTurn == 0.5f);
        CHECK(!with.value.cars[0].hinges[1].present && countAtHinge(with.value) == 2);   // the shell's group is listed twice
        CHECK(without.ok() && with.value.cars[0].levels[0].size() == without.value.cars[0].levels[0].size());
      }
    }
    // Model 17 (D963): the piece the game sends after the steering piece with no matrix of its own is drawn with the matrix last set, the steering piece's: the second piece joins the hinge of the first
    // and the car's frame holds neither; without the hinge it stays in the car's frame.
    {
      kamata::assets::RenderAssets steered = assets;
      steered.carModels[17] = steered.carModels[2];
      steered.carLod.rows[static_cast<unsigned>(geo::CarLodRow::ExtraClass17)] = {1, 1, 1, 1, 0, 0, 0, 0};
      kamata::assets::RenderCar wheelCar;
      wheelCar.model = 17;
      for (unsigned level = 0; level < geo::kCarLodLevels; ++level) {
        for (const kamata::assets::CarDrawnPart& drawn : kamata::assets::carDrawnParts(steered.carLod, 17, level)) {
          const auto& states = wheelCar.levels[level];
          const bool known = std::any_of(states.begin(), states.end(), [&](const kamata::assets::RenderCarState& s) { return s.chainsPlayed == drawn.chainsPlayed; });
          if (!known) wheelCar.levels[level].push_back({drawn.chainsPlayed, {{paintedMaterial.texture, 0}}});
        }
      }
      steered.cars = {wheelCar};
      steered.carExtraHinges[0] = {17, 0, kamata::assets::CarExtraTurn::Steering, {0.0f, -9.0f, 18.0f}, true, 0.25f};
      const auto placed = prepareScene(steered);
      CHECK(placed.ok());
      if (placed.ok()) {
        std::size_t atFirst = 0, atSecond = 0, listed = 0;
        for (const SceneCarPart& part : placed.value.cars[0].levels[0]) {
          atFirst += part.frame == CarFrame::ExtraPiece && part.frameIndex == 0 ? 1u : 0u;
          atSecond += part.frame == CarFrame::ExtraPiece && part.frameIndex == 1 ? 1u : 0u;
          listed += part.frame == CarFrame::ExtraPiece ? 1u : 0u;
        }
        CHECK(atFirst == 3 && atSecond == 0 && listed == 3);   // the first piece twice (the shell's group is listed twice) and the second once, all at the one hinge
      }
      steered.carExtraHinges[0] = {};
      const auto unhinged = prepareScene(steered);
      CHECK(unhinged.ok());
      if (unhinged.ok()) {
        for (const SceneCarPart& part : unhinged.value.cars[0].levels[0]) CHECK(part.frame != CarFrame::ExtraPiece);
      }
    }
    // A model whose wheel set is too short for the levels of detail (the hub faces are parts 16 and 17) is refused at preparation, by car, level and part.
    kamata::assets::RenderAssets broken = assets;
    broken.carModels[2].wheels.resize(5);
    const auto refused = prepareScene(broken);
    CHECK(!refused.ok() && refused.error.find("car 0 (model 2)") != std::string::npos && refused.error.find("wheel set") != std::string::npos);
    // A car whose model's geometry the assets lack, and a texture a part names that the car's state of the cache does not hold (every part the game can send is checked,
    // the hub faces too), are refused by name.
    broken = assets;
    broken.carModels.erase(2);
    const auto noGeometry = prepareScene(broken);
    CHECK(!noGeometry.ok() && noGeometry.error.find("model 2") != std::string::npos && noGeometry.error.find("geometry") != std::string::npos);
    broken = assets;
    broken.cars[0].model = 300;  // the view's model number is a byte
    CHECK(!prepareScene(broken).ok());
    // A key only a hub face names (part 16 of the wheel set, never drawn) is checked as well: the load fails naming that part.
    broken = assets;
    broken.carModels[2].wheels[16].mesh.ranges[0].draw.material.texture.base = 99;
    const auto hubKey = prepareScene(broken);
    CHECK(!hubKey.ok() && hubKey.error.find("part 16 of the wheel set") != std::string::npos);
    broken = assets;
    broken.cars[0].levels[1].clear();
    const auto unresolved = prepareScene(broken);
    CHECK(!unresolved.ok() && unresolved.error.find("level 1") != std::string::npos && unresolved.error.find("texture") != std::string::npos);
    // A textured range whose texture the loader's table lacks is refused, by name; with the texture in the table it takes that texture's id, in key order.
    geo::Material wallPicture;
    wallPicture.primitive.textured = true;
    wallPicture.primitive.blended = true;   // the lifter's all-zero blend: the game's default, source over; the texture's translucent texel makes the material blend
    wallPicture.texture.base = 77;
    assets.course.geometry.blocks[0].passes[1].mesh = assets.course.geometry.blocks[0].passes[0].mesh;
    assets.course.geometry.blocks[0].passes[1].mesh.ranges = {{0, 6, wallPicture}};
    assets.course.geometry.blocks[0].passes[1].order = {{geo::BatchKind::Strips, 0, 0}};
    CHECK(!prepareScene(assets).ok());
    geo::TextureKey early;
    early.base = 5;
    assets.courseTextures.add(early, oneTexel(0x80FFFFFFu));
    assets.courseTextures.add(wallPicture.texture, oneTexel(0x40FFFFFFu));   // a translucent texel (game alpha 0x40)
    const auto textured = prepareScene(assets);
    CHECK(textured.ok());
    if (textured.ok()) {
      const Material& m = textured.value.materials[static_cast<std::size_t>(textured.value.courseBlocks[0][1].items[0].material)];
      CHECK(m.texture == TextureId{1} && m.state.output.blend.enabled && textured.value.textures.size() == 6 + 4);
      // The car's texture follows the course's two.
      const Material& carMaterial = textured.value.materials[static_cast<std::size_t>(textured.value.cars[0].levels[0][8].draws.items[0].material)];
      CHECK(carMaterial.texture == TextureId{2});
    }
    // A prop part's textured range whose texture register was written as zero (`TextureKey{}`: course 14's lamps, playtest 3) has no picture: the scene is made and the range draws untextured (ours), where a
    // nonzero key the table lacks is refused.
    {
      kamata::assets::RenderAssets lamps = assets;
      geo::CarPart lamp = assets.carModels[2].wheels[0];
      lamp.mesh.ranges.resize(1);
      lamp.mesh.ranges[0].draw.material.primitive.textured = true;
      lamp.mesh.ranges[0].draw.material.texture = geo::TextureKey{};
      lamps.course.props.parts = {lamp};
      const auto lit = prepareScene(lamps);
      CHECK(lit.ok());
      if (lit.ok()) {
        CHECK(lit.value.props.parts.size() == 1 && !lit.value.props.parts[0].items.empty());
        if (!lit.value.props.parts.empty() && !lit.value.props.parts[0].items.empty())
          CHECK(lit.value.materials[static_cast<std::size_t>(lit.value.props.parts[0].items[0].material)].texture == kNoTexture);
      }
      lamps.course.props.parts[0].mesh.ranges[0].draw.material.texture.base = 99;   // a picture the course does not hold
      CHECK(!prepareScene(lamps).ok());
    }
    // A pass's billboard batch is an item of its own, after the strips the game drew before it: four vertices to an anchor (the anchor as the position, the corner's offset as the normal, the two colours),
    // two triangles to a quad, and a material the shader turns to face the camera; one colour only is both of them, none is white.
    geo::BillboardBatch trees;
    trees.material = wallPicture;
    trees.hasColourA = trees.hasColourB = true;
    const float corners[4][3] = {{-1, -2, 0}, {1, -2, 0}, {-1, 0, 0}, {1, 0, 0}};
    std::copy(&corners[0][0], &corners[0][0] + 12, &trees.corner[0][0]);
    geo::BillboardAnchor anchor;
    anchor.position[0] = 5.0f;
    anchor.position[2] = 7.0f;
    anchor.colourA[0] = 0.25f;
    anchor.colourB[0] = 0.75f;
    trees.anchors.push_back(anchor);
    anchor.position[0] = 6.0f;
    trees.anchors.push_back(anchor);
    geo::BillboardBatch single = trees;
    single.hasColourA = false;
    geo::BillboardBatch none = trees;
    none.hasColourA = none.hasColourB = false;
    assets.course.geometry.blocks[0].passes[1].billboards = {trees, single, none};
    assets.course.geometry.blocks[0].passes[1].order.push_back({geo::BatchKind::Billboards, 0xC0, 0});
    assets.course.geometry.blocks[0].passes[1].order.push_back({geo::BatchKind::Billboards, 0xC0, 1});
    assets.course.geometry.blocks[0].passes[1].order.push_back({geo::BatchKind::Billboards, 0xC0, 2});
    const auto withTrees = prepareScene(assets);
    CHECK(withTrees.ok());
    if (withTrees.ok()) {
      const Scene& made = withTrees.value;
      const MeshDraws& pass = made.courseBlocks[0][1];
      CHECK(pass.items.size() == 2 && pass.items[0].indexCount == 6);   // the strips, then the two batches (one material and contiguous indices: one item)
      const SceneMesh& mesh = made.meshes[static_cast<std::size_t>(pass.mesh)];
      CHECK(pass.items[1].firstIndex == 9 && pass.items[1].indexCount == 36 && mesh.vertices.size() == 4 + 24 && mesh.indices.size() == 9 + 36);
      const SceneVertex& corner = mesh.vertices[4 + 3];   // the first anchor's fourth corner
      CHECK(corner.position[0] == 5.0f && corner.position[2] == 7.0f && corner.normal[0] == 1.0f && corner.normal[1] == 0.0f && corner.colour[0] == 0.25f && corner.colourB[0] == 0.75f && corner.colour[3] == 1.0f);
      CHECK(mesh.indices[9] == 4 && mesh.indices[10] == 5 && mesh.indices[11] == 6 && mesh.indices[12] == 5 && mesh.indices[13] == 6 && mesh.indices[14] == 7);
      CHECK(made.materials[static_cast<std::size_t>(pass.items[1].material)].billboard && !made.materials[static_cast<std::size_t>(pass.items[0].material)].billboard);
      const SceneVertex& onlyB = mesh.vertices[4 + 8];   // the second batch has the second colour only: it is both colours
      CHECK(onlyB.colour[0] == 0.75f && onlyB.colourB[0] == 0.75f);
      const SceneVertex& white = mesh.vertices[4 + 16];   // the third has none: white (ours, D321)
      CHECK(white.colour[0] == 1.0f && white.colour[2] == 1.0f && white.colourB[1] == 1.0f);
      // A pass whose order skips a strip range would never draw it: refused.
      kamata::assets::RenderAssets skipped = assets;
      skipped.course.geometry.blocks[0].passes[1].order.erase(skipped.course.geometry.blocks[0].passes[1].order.begin());
      CHECK(!prepareScene(skipped).ok());
    }
  }

  // The scene's hash counts the meshes' values and the tables: a vertex and a draw each change it, a copy does not.
  Scene scene;
  scene.meshes.push_back({{SceneVertex{}, SceneVertex{}, SceneVertex{}}, {0, 1, 2}});
  scene.materials.push_back(Material{});
  MeshDraws draws;
  draws.mesh = MeshId{0};
  draws.items.push_back({0, 3, MaterialId{0}});
  scene.sky.push_back(draws);
  const std::uint64_t hash = hashScene(scene);
  Scene copy = scene;
  CHECK(hashScene(copy) == hash);
  copy.meshes[0].vertices[1].position[2] = 1.0f;
  CHECK(hashScene(copy) != hash);
  copy = scene;
  copy.sky[0].items[0].indexCount = 6;
  CHECK(hashScene(copy) != hash);
  copy = scene;   // a car's hinge is part of the scene
  copy.cars.push_back(SceneCar{});
  const std::uint64_t withCar = hashScene(copy);
  copy.cars[0].hinges[1] = {true, CarHingeTurn::Steering, {1.0f, 2.0f, 3.0f}, true, 0.5f};
  CHECK(hashScene(copy) != withCar);
  std::printf("scene hash %016llx\n", static_cast<unsigned long long>(hash));

  // The window glass's redraw (docs/behaviour/course-draw-passes.md 6): a course block of two translucent strip batches (one material, indices that run on) and the two redraws the game lists after
  // them, which redraw the batch two back. The redrawn batches write the picture's alpha and join into one item; each redraw is an item of its own (never joined to the other: its shift is its own),
  // after the batches, with the reflection picture, the redraw's vertices (the batch's positions, its own texture coordinates, a colour of one) and a material that tests the mark.
  {
    kamata::assets::RenderAssets assets;
    geo::TextureKey facade, reflection;
    facade.base = 10;
    reflection.base = 20;
    assets.course.redrawTexture = reflection;
    assets.courseTextures.add(facade, oneTexel(0x40445566u));       // translucent texels (game alpha 0x40)
    assets.courseTextures.add(reflection, oneTexel(0x40102030u));
    geo::CourseBlock block;
    geo::PassGeometry& pass = block.passes[0];
    pass.mesh.vertices.resize(6);
    for (std::size_t v = 0; v < pass.mesh.vertices.size(); ++v) {
      pass.mesh.vertices[v].position[0] = static_cast<float>(v);
      pass.mesh.vertices[v].colour[0] = pass.mesh.vertices[v].colour[1] = pass.mesh.vertices[v].colour[2] = pass.mesh.vertices[v].colour[3] = 0.5f;
    }
    pass.mesh.indices = {0, 1, 2, 3, 4, 5};   // two triangles, one to a batch
    geo::Material lifted = liftedTextured();
    lifted.texture = facade;
    pass.mesh.ranges.push_back({0, 3, lifted});
    pass.mesh.ranges.push_back({3, 3, lifted});
    for (std::uint32_t k = 0; k < 2; ++k) {
      geo::RedrawBatch redraw;
      redraw.position[0] = 100.0f + static_cast<float>(k);
      redraw.position[1] = -8.0f;
      redraw.position[2] = 300.0f;
      redraw.uv = {{0.25f, 0.5f}, {0.5f, 0.5f}, {0.25f, 1.0f}};
      redraw.redraws = static_cast<std::int32_t>(k);
      pass.redraws.push_back(redraw);
    }
    pass.order = {{geo::BatchKind::Strips, 0, 0}, {geo::BatchKind::Strips, 0, 1}, {geo::BatchKind::Redraw, 0xA0, 0}, {geo::BatchKind::Redraw, 0xA0, 1}};
    assets.course.geometry.blocks.push_back(block);
    const auto prepared = prepareScene(assets);
    CHECK(prepared.ok());
    if (prepared.ok()) {
      const Scene& made = prepared.value;
      const MeshDraws& placed = made.courseBlocks[0][0];
      CHECK(placed.items.size() == 3);
      if (placed.items.size() == 3) {
        const Material& base = made.materials[static_cast<std::size_t>(placed.items[0].material)];
        CHECK(!placed.items[0].glass && placed.items[0].firstIndex == 0 && placed.items[0].indexCount == 6 && base.texture == TextureId{0} && base.state.output.write.alpha && !base.state.output.write.markAlpha);
        CHECK(base.state.output.alphaTest == behaviour::kRaceTest && base.state.output.blend == behaviour::kSourceOver);
        for (std::size_t k = 1; k < 3; ++k) {
          const MeshItem& redrawItem = placed.items[k];
          const Material& material = made.materials[static_cast<std::size_t>(redrawItem.material)];
          CHECK(redrawItem.glass && redrawItem.indexCount == 3 && redrawItem.glassPoint[0] == 99.0f + static_cast<float>(k) && redrawItem.glassPoint[1] == -8.0f && redrawItem.glassPoint[2] == 300.0f);
          CHECK(material.texture == TextureId{1} && material.fogged && material.state.output.blend == behaviour::kSourceOver && material.state.output.alphaTest == behaviour::kGlassTest);
          CHECK(material.state.output.markTest == MarkTest::PassWhereClear && !material.state.output.write.alpha && !material.state.output.depth.write);
          CHECK(material.wrapU == Wrap::Repeat && material.wrapV == Wrap::Clamp);   // the panorama wraps round the building, whatever the placed's own clamp
          // Its vertices are the batch's, with the redraw's coordinates and a colour of one; its indices run over the copy.
          const SceneMesh& facadeMesh = made.meshes[static_cast<std::size_t>(placed.mesh)];
          const std::uint32_t first = facadeMesh.indices[redrawItem.firstIndex];
          CHECK(first >= 6 && facadeMesh.vertices[first].position[0] == static_cast<float>(3 * (k - 1)) && facadeMesh.vertices[first].uv[0] == 0.25f && facadeMesh.vertices[first + 2].uv[1] == 1.0f && facadeMesh.vertices[first].colour[3] == 1.0f);
          CHECK(facadeMesh.indices[redrawItem.firstIndex + 1] == first + 1 && facadeMesh.indices[redrawItem.firstIndex + 2] == first + 2);
        }
      }
    }
    // A redraw of a batch that is not strips (a flip) placed nothing, and the sky has no redraws: the batch before stays as it was.
    geo::PassGeometry flipped = pass;
    flipped.order = {{geo::BatchKind::Strips, 0, 0}, {geo::BatchKind::Flip, 0x20, 0}, {geo::BatchKind::Redraw, 0xA0, 0}, {geo::BatchKind::Strips, 0, 1}};
    flipped.redraws.resize(1);
    flipped.redraws[0].redraws = 1;
    assets.course.geometry.blocks[0].passes[0] = flipped;
    const auto flippedScene = prepareScene(assets);
    CHECK(flippedScene.ok() && flippedScene.value.courseBlocks[0][0].items.size() == 1);
    if (flippedScene.ok() && !flippedScene.value.courseBlocks[0][0].items.empty()) {
      const MeshItem& whole = flippedScene.value.courseBlocks[0][0].items[0];
      CHECK(!whole.glass && !flippedScene.value.materials[static_cast<std::size_t>(whole.material)].state.output.write.alpha);
    }
  }

  // The glass's shift (docs/behaviour/course-draw-passes.md 6, `glassShift`): the yaw of the direction from the eye over two pi (its sign: negative when the batch is not to the left, positive when it is) and the
  // pitch over pi (negative above the eye: y runs down).
  {
    const kamata::core::Vec4 eye = {0.0f, 0.0f, 0.0f, 1.0f};
    const auto close = [](float a, float b) { return a - b < 1e-5f && b - a < 1e-5f; };
    const float ahead[3] = {0.0f, 0.0f, 100.0f}, right[3] = {100.0f, 0.0f, 0.0f}, left[3] = {-100.0f, 0.0f, 0.0f}, above[3] = {0.0f, -100.0f, 100.0f}, below[3] = {0.0f, 100.0f, 100.0f};
    using kamata::render::detail::glassShift;
    CHECK(close(glassShift(eye, ahead).s, 0.0f) && close(glassShift(eye, ahead).t, 0.0f));
    CHECK(close(glassShift(eye, right).s, -0.25f) && close(glassShift(eye, left).s, 0.25f));   // a quarter turn one way or the other
    CHECK(close(glassShift(eye, above).t, -0.25f) && close(glassShift(eye, below).t, 0.25f));
    const kamata::core::Vec4 movedEye = {-100.0f, 0.0f, 0.0f, 1.0f};   // only the direction counts: the same shift when both are moved by the same amount
    const float movedPoint[3] = {-100.0f, 0.0f, 100.0f};
    CHECK(close(glassShift(movedEye, movedPoint).s, glassShift(eye, ahead).s));
  }

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("scene_unit: ok\n");
  return 0;
}

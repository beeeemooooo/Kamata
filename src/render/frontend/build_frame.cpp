#include "render/frontend/build_frame.h"
#include "render/frontend/depth_of_field.h"

#include <string>

#include "render/frontend/character_geometry.h"
#include "render/frontend/colour_grade.h"
#include "render/frontend/detail/draw_append.h"
#include "render/frontend/detail/draw_builders.h"
#include "render/frontend/detail/matrix.h"
#include "render/frontend/projection.h"
#include "render/frontend/rt_frame.h"
#include "render/frontend/rt_lights.h"
#include "render/frontend/rt_shadows.h"
#include "view/interpolate.h"

namespace kamata::render {

namespace {

// The light and ambient of a frame whose facts carry none (the light is draw selection's, S4; docs/behaviour/render-frontend.md 5): a sun from above and
// the side, ours.
constexpr core::Vec4 kDefaultLightDirection = kFrameDefaultLightDirection;   // (rt_shadows.h: the sun at load reads the same two numbers)
constexpr float kDefaultLightLevel = kFrameDefaultLightLevel;
constexpr float kDefaultAmbientLevel = 0.45f;

core::Status check(const FrameInputs& in, const Settings& settings) {
  if (!view::withinCapacity(in.previous) || !view::withinCapacity(in.current)) return core::failed("the view's facts are over their capacity");
  if (!(in.alpha >= 0.0f && in.alpha <= 1.0f)) return core::failed("the interpolation's alpha is outside 0 to 1");
  if (!withinCapacity(in.layer)) return core::failed("the 2D layer has " + std::to_string(in.layer.quads.size()) + " quads and " + std::to_string(in.layer.triangles.size()) + " triangles, over the " + std::to_string(kMaxQuads2d) + " and " + std::to_string(kMaxTriangles2d) + " a frame may carry");
  if (in.preGradeLayer != nullptr && !withinCapacity(*in.preGradeLayer)) return core::failed("the pre-grade 2D layer is over the capacity of a frame");
  if (!trianglesInOrder(in.layer)) return core::failed("the 2D layer's triangles are out of order among its quads (a quadsBefore that goes back or names quads the layer lacks)");
  if (namesBoundPicture(in.layer) || (in.preGradeLayer != nullptr && namesBoundPicture(*in.preGradeLayer))) return core::failed("a 2D layer of the frame names a bound picture, which only the menus' recorder binds");
  if (in.preGradeLayer != nullptr && !trianglesInOrder(*in.preGradeLayer)) return core::failed("the pre-grade 2D layer's triangles are out of order among its quads");
  if (in.turntableSweep != nullptr && in.menuFloor == nullptr) return core::failed("a turntable sweep is given for a frame with no menu floor (only a turntable's frame has one)");
  if (settings.renderWidth == 0 || settings.renderHeight == 0) return core::failed("the settings' render size is zero");
  if (!(settings.fill.zoom >= 1.0f && settings.fill.zoom <= 4.0f) || !(settings.fill.centreLine >= 0.0f && settings.fill.centreLine <= static_cast<float>(kGameScreenRows))) return core::failed("the settings' screen fill is outside its range (a zoom of 1 to 4, a line of the 448)");
  return core::done();
}

void fillLight(FrameConstants& frame, const view::LightFacts& light) {
  if (light.count == 0) {
    frame.lightCount = 1;
    frame.lightDirection[0] = core::normalize(kDefaultLightDirection);
    frame.lightColour[0] = {kDefaultLightLevel, kDefaultLightLevel, kDefaultLightLevel, 0.0f};
    frame.ambient = {kDefaultAmbientLevel, kDefaultAmbientLevel, kDefaultAmbientLevel, 0.0f};
    return;
  }
  frame.lightCount = light.count;
  for (unsigned i = 0; i < light.count; ++i) {
    frame.lightDirection[i] = light.directional[i].direction;
    const view::Colour& c = light.directional[i].colour;
    frame.lightColour[i] = {c.red, c.green, c.blue, 0.0f};
  }
  frame.ambient = {light.ambient.red, light.ambient.green, light.ambient.blue, 0.0f};
}

void fillFog(FrameConstants& frame, const view::FogFacts& fog) {
  const bool on = fog.farDistance > fog.rampStart;   // unfilled fog (0 and 0) is off
  frame.fog = {fog.rampStart, fog.farDistance, on ? 1.0f : 0.0f, 0.0f};   // x: where the fog starts (it is 0 at y, linear between), the game's, not the near word
  frame.fogColour = {fog.colour.red, fog.colour.green, fog.colour.blue, 1.0f};
}

// What turns a billboard to face the camera, and its colours' blend (docs/behaviour/course-draw-passes.md 8): the camera's right and forward axes in the ground plane (the game's vector unit reads the world-to-view
// matrix's first and third columns without their y: those are the pose's rows 0 and 2).
core::Vec4 billboardAxesOf(const view::CameraFacts& camera) { return {camera.pose.row[0].x, camera.pose.row[0].z, camera.pose.row[2].x, camera.pose.row[2].z}; }

// The last frame's axes are the last drawn camera's when it is kept, else this frame's (no motion).
void fillBillboards(FrameConstants& frame, const view::CameraFacts& camera, const view::CameraFacts* previousCamera, const view::BillboardFacts& billboard) {
  frame.billboardAxes = billboardAxesOf(camera);
  frame.previousBillboardAxes = previousCamera != nullptr ? billboardAxesOf(*previousCamera) : frame.billboardAxes;
  frame.billboardWeight = billboard.weight;
}

// The facts' fades as the stream's: colours to 0 to 1, alpha over the game's 0x80.
ScreenFades fadesOf(const view::ScreenFadeFacts& facts) {
  ScreenFades out;
  for (std::size_t i = 0; i < facts.fades.size(); ++i) {
    const view::ScreenFadeFact& fade = facts.fades[i];
    out.colour[i] = {static_cast<float>(fade.colour[0]) / 255.0f, static_cast<float>(fade.colour[1]) / 255.0f, static_cast<float>(fade.colour[2]) / 255.0f,
                     static_cast<float>(fade.alpha) / kGameAlphaOne};
  }
  return out;
}

// The cinematic's character: the tick's table (or skin jobs) are the stream's, and its draws the `Character` pass, as draws of the scene's character mesh over the scene's materials. Fails for a frame of a scene with no
// character geometry, a draw with a material the scene lacks or indices beyond the mesh's, slot ranges beyond the scene's slots or that do not add up to the table, a table and jobs together, and jobs with the wrong
// number of matrices or beyond the slots.
core::Status addCharacterDraws(CommandStream& stream, const Scene& scene, CharacterTick& character) {
  if (!scene.cinematic.character.present || scene.cinematic.character.geometry == nullptr) return core::failed("a character tick is given for a scene that has no character geometry");
  const SceneCharacterGeometry& geometry = *scene.cinematic.character.geometry;
  const auto meshIndex = static_cast<std::size_t>(geometry.mesh);
  if (meshIndex >= scene.meshes.size()) return core::failed("the character's mesh is not in the scene");
  const std::size_t indexCount = scene.meshes[meshIndex].indices.size();
  if (!character.table.empty() && !character.skinParts.empty()) return core::failed("a character tick has a table and skin parts");
  std::uint64_t written = 0;
  for (const CharacterSlotRange& range : character.written) {
    if (std::uint64_t{range.first} + range.count > geometry.slotCount) return core::failed("a character slot range is beyond the scene's " + std::to_string(geometry.slotCount) + " slots");
    written += range.count;
  }
  if (written != character.table.size()) return core::failed("the character's slot ranges hold " + std::to_string(written) + " entries and its table " + std::to_string(character.table.size()));
  // (what the skin parts and matrices may name is the skin pass's to check, `CharacterSkinPass::check`, which `Executor::check` calls: the frontend knows no pool.)
  for (const CharacterDraw& part : character.draws) {
    if (static_cast<std::size_t>(part.material) >= scene.materials.size()) return core::failed("a character draw names a material the scene lacks");
    if (std::uint64_t{part.firstIndex} + part.indexCount > indexCount) return core::failed("a character draw takes indices beyond the character mesh's");
    Draw draw;
    draw.mesh = geometry.mesh;
    draw.firstIndex = part.firstIndex;
    draw.indexCount = part.indexCount;
    draw.material = part.material;
    stream.draws[static_cast<std::size_t>(PassKind::Character)].push_back(draw);
  }
  stream.character.table = std::move(character.table);   // (everything is checked: the tick's vectors are the stream's now)
  stream.character.written = std::move(character.written);
  stream.character.skinParts = std::move(character.skinParts);
  stream.character.matrices = std::move(character.matrices);
  return core::done();
}

// The menus' floor (K10 car selection): a draw of the `MenuFloor` pass for each platform glow, then for each tile, of the scene's static meshes. A platform's transform scales its grid by the quad's side and moves it to its place; a
// tile's moves the tile along z by its translation, and the tile's fade step is the draw's tint alpha (`PassShading::MenuFloor`: the vertex shader takes the step off the alpha of the corners the mesh marks as fading). Fails for a scene
// with no menu floor or no mesh for what the frame asks, and a frame over the room of transforms.
core::Status addMenuFloorDraws(CommandStream& stream, const Scene& scene, const MenuFloorFrame& floor) {
  const SceneMenuFloor& in = scene.menus.floor;
  if (!in.present) return core::failed("a menu floor is given for a scene that has none");
  if (floor.tiles.empty() && floor.platforms.empty()) return core::done();
  if (!floor.platforms.empty() && (!in.hasPlatform || in.platformIndexCount == 0)) return core::failed("a menu platform is given for a scene that has no platform picture and grid");
  if (!floor.tiles.empty() && in.tileIndexCount == 0) return core::failed("a menu floor tile is given for a scene that has no tile mesh");
  if (floor.tiles.size() > kMaxMenuFloorTiles || floor.platforms.size() > kMaxMenuFloorPlatforms) {
    return core::failed("the menu floor has " + std::to_string(floor.tiles.size()) + " tiles and " + std::to_string(floor.platforms.size()) + " platforms, over the " + std::to_string(kMaxMenuFloorTiles) + " and " + std::to_string(kMaxMenuFloorPlatforms) + " a frame holds");
  }
  std::vector<Draw>& pass = stream.draws[static_cast<std::size_t>(PassKind::MenuFloor)];
  // The game draws the platforms before the cars and the tiles after them (`0x266F40`); here both follow the cars, the platforms first.
  for (const MenuFloorPlatform& platform : floor.platforms) {
    core::Mat4 world = core::identity();
    world.row[0].x = world.row[2].z = platform.size;
    world.row[3] = {platform.x, 0.0f, platform.z, 1.0f};
    Draw draw;
    draw.mesh = in.platformGrid;
    draw.indexCount = in.platformIndexCount;
    draw.material = in.platform;
    draw.transform = detail::pushTransform(stream, world, world);
    pass.push_back(draw);
  }
  for (const MenuFloorTile& tile : floor.tiles) {
    core::Mat4 world = core::identity();
    world.row[3].z = tile.translationZ;
    Draw draw;
    draw.mesh = in.tile;
    draw.indexCount = in.tileIndexCount;
    draw.material = in.material;
    draw.transform = detail::pushTransform(stream, world, world);
    draw.tint = {1.0f, 1.0f, 1.0f, static_cast<float>(tile.step)};
    pass.push_back(draw);
  }
  return core::done();
}

// The stream carries the frame's ray-tracing instances, from the facts and not the draws, and hashes them; with ray tracing off nothing is made.
core::Status addRayTracingIfOn(CommandStream& stream, const Scene& scene, const view::ViewFacts& drawn, const RtOptions& rt, RtSceneState* state, float widening) {
  if (!rt.enabled) return core::done();
  if (auto s = addRayTracingInstances(stream, scene, drawn, rt); !s.ok()) return s;
  stream.rayTracing.shadows = rt.shadows;
  stream.rayTracing.reflections = rt.reflections;
  addRaySunShadows(stream, rt, state);   // the sun, and the game's volumes the ray-traced shadow replaces (the cars' draws are made by now)
  addRtObjectLight(stream, rt);          // RT lighting L3: the objects' light is the one sun and nothing else (the rest is the shader's)
  if (rt.rtLighting && rt.bake) addRayLights(stream.rayTracing, scene, drawn, widening);   // the cars' lights (Kamata's addition, rt_lighting_values.h): only under RT lighting; the street lamps are in the course's baked light
  return core::done();
}

// The capacity of `spare`'s vectors, emptied, in the stream's (`FrameInputs::spare`). A vector the stream gains later is simply not recycled: nothing here can leave a stale element behind, since each one is cleared.
void adoptStorage(CommandStream& stream, CommandStream& spare) {
  const auto take = [](auto& into, auto& from) {
    into.swap(from);
    into.clear();
  };
  take(stream.transforms, spare.transforms);
  take(stream.constants, spare.constants);
  take(stream.effects.vertices, spare.effects.vertices);
  take(stream.effects.indices, spare.effects.indices);
  for (std::size_t pass = 0; pass < stream.draws.size(); ++pass) take(stream.draws[pass], spare.draws[pass]);
  take(stream.layer.quads, spare.layer.quads);
  take(stream.layer.triangles, spare.layer.triangles);
  take(stream.preGradeLayer.quads, spare.preGradeLayer.quads);
  take(stream.preGradeLayer.triangles, spare.preGradeLayer.triangles);
  take(stream.rayTracing.instances, spare.rayTracing.instances);
  take(stream.rayTracing.animatedMaterials, spare.rayTracing.animatedMaterials);
  take(stream.rayTracing.lights, spare.rayTracing.lights);
}

}  // namespace

void recycleCharacterTick(CharacterTick& tick, CommandStream& previous) {
  CharacterTick& last = previous.character;
  std::swap(tick.table, last.table);
  std::swap(tick.written, last.written);
  std::swap(tick.skinParts, last.skinParts);
  std::swap(tick.matrices.skin, last.matrices.skin);
  std::swap(tick.matrices.light, last.matrices.light);
  std::swap(tick.matrices.environment, last.matrices.environment);
  std::swap(tick.matrices.flattened, last.matrices.flattened);
}

namespace {

// The horizontal-plus rule compares the picture's aspect with the game's whole picture. A view that covers a part of the picture (a split screen's half) is a picture of that part: its reference aspect is the whole picture's
// times the part's width over its height, so the aspect the projection compares is divided by it. The whole viewport (1 x 1) leaves the aspect as it was (K6 H1a).
float aspectOf(const Settings& settings, const view::ViewFacts& drawn) {
  const float viewportShape = drawn.viewport.width > 0.0f && drawn.viewport.height > 0.0f ? drawn.viewport.height / drawn.viewport.width : 1.0f;
  return static_cast<float>(settings.renderWidth) / static_cast<float>(settings.renderHeight) * viewportShape;
}

// What the frame constants' fill hands on: the unjittered matrices and the jitter, which the next frame's history keeps.
struct FrameTerms {
  CameraMatrices steady;
  float jitterX = 0.0f, jitterY = 0.0f;
};

// The camera, jitter, fog, light and billboards of the frame (docs/behaviour/render-frontend.md 5). `cameraKept`: the camera is the one the last frame drew (no cut), so its history stands.
FrameTerms fillFrameConstants(FrameConstants& frame, const FrameInputs& in, const FrameHistory& history, const Settings& settings, const view::ViewFacts& drawn, bool cameraKept) {
  const float aspect = aspectOf(settings, drawn);

  // The jitter: a sub-pixel offset by the frame index, as a clip offset (two over the size, as a pixel is two clip units over the size).
  float jitterX = 0.0f, jitterY = 0.0f;
  if (jittered(settings) && settings.jitterPhases > 0) {
    const Halton h = halton(in.frameIndex % settings.jitterPhases + 1);
    jitterX = (h.x - 0.5f) * 2.0f / static_cast<float>(settings.renderWidth);
    jitterY = (h.y - 0.5f) * 2.0f / static_cast<float>(settings.renderHeight);
  }
  // A letterboxed picture enlarged to the output (`Settings::fill`, the cinematic's in the window): the clip is enlarged after the projection, the jitter given before it at the zoom's fraction so that it stays a pixel.
  const auto filled = [&](CameraMatrices m) {
    if (settings.fill == ScreenFill{}) return m;
    const core::Mat4 fill = fillMatrix(settings.fill);
    return CameraMatrices{detail::concat(m.viewProjection, fill), detail::concat(m.skyViewProjection, fill)};
  };
  const CameraMatrices jittered = filled(cameraMatrices(drawn.camera, aspect, jitterX / settings.fill.zoom, jitterY / settings.fill.zoom));
  const CameraMatrices steady = filled(cameraMatrices(drawn.camera, aspect, 0.0f, 0.0f));
  frame.viewProjection = jittered.viewProjection;
  frame.skyViewProjection = jittered.skyViewProjection;
  frame.unjitteredViewProjection = steady.viewProjection;
  frame.unjitteredSkyViewProjection = steady.skyViewProjection;
  frame.previousUnjitteredViewProjection = cameraKept ? history.unjitteredViewProjection : steady.viewProjection;
  frame.previousUnjitteredSkyViewProjection = cameraKept ? history.unjitteredSkyViewProjection : steady.skyViewProjection;
  frame.cameraPosition = drawn.camera.pose.row[3];
  frame.jitter = {jitterX, jitterY, cameraKept ? history.jitterX : jitterX, cameraKept ? history.jitterY : jitterY};
  fillFog(frame, drawn.fog);
  fillLight(frame, drawn.light);
  fillBillboards(frame, drawn.camera, cameraKept ? &history.drawn.camera : nullptr, drawn.billboard);
  frame.background = frame.fogColour;
  frame.renderWidth = settings.renderWidth;
  frame.renderHeight = settings.renderHeight;
  frame.frameIndex = in.frameIndex;
  frame.historyValid = cameraKept && settings.temporal ? 1u : 0u;   // no history: the resolve hands the colour on as it is
  return {steady, jitterX, jitterY};
}

// What every caller's draws read: the frame's inputs, the facts it draws, whether the scene is the one the last frame drew, and the widening of a picture wider than the game's.
struct DrawContext {
  const FrameInputs& in;
  const Settings& settings;
  const Scene& scene;
  const view::ViewFacts& drawn;
  const view::ViewFacts* previousDrawn;   // the facts of the last frame when the scene was kept, else null
  float widening;                         // the cars a picture wider than the game's shows past the 4:3 window's sides (D77)
};

// The race's draws, in the order the passes fill the stream (the cars, the course, the sky and the effects: the menus draw the same cars and the cinematic the same sparks). The effect geometry is shared: the sparks
// fill it before the cinematic's particles and the trails, so a full spark frame leaves the rest no room and is refused.
core::Status addRaceDraws(CommandStream& stream, const DrawContext& c) {
  const Scene& scene = c.scene;
  const view::ViewFacts& drawn = c.drawn;
  if (!scene.animation.empty() && !SceneAnimation::inRange(drawn.props.smallFrame, drawn.props.bigPicture)) {
    return core::failed("the props' animated pictures name chain " + std::to_string(drawn.props.smallFrame) + " of the small patch and " + std::to_string(drawn.props.bigPicture) + " of the big, which the game has no such chain of");
  }
  if (auto s = detail::addCourseDraws(stream, scene, drawn.course, drawn.props); !s.ok()) return s;
  detail::addSkyDraws(stream, scene, drawn.props);
  if (auto s = detail::addLampDraws(stream, scene, drawn); !s.ok()) return s;
  detail::addPropDraws(stream, scene, drawn.props);
  if (auto s = detail::addSmokeDraws(stream, scene, drawn); !s.ok()) return s;
  if (auto s = detail::addSparkDraws(stream, scene, drawn, c.settings.fill.zoom); !s.ok()) return s;
  if (c.in.cinematicParticles != nullptr) {   // (the opening cinematic's particles of shots 13 and 36: the same pass, after the race's sparks and before the trails)
    if (auto s = detail::addCinematicSparkDraws(stream, scene, drawn.camera, *c.in.cinematicParticles, c.settings.fill.zoom); !s.ok()) return s;
  }
  if (auto s = detail::addTrailDraws(stream, scene, drawn); !s.ok()) return s;
  if (auto s = detail::addSceneryLampDraws(stream, scene, drawn); !s.ok()) return s;
  if (auto s = detail::addCarGlowDraws(stream, scene, drawn, c.widening); !s.ok()) return s;
  if (auto s = detail::addSceneryDraws(stream, scene, drawn, c.previousDrawn); !s.ok()) return s;
  return detail::addCarDraws(stream, scene, drawn, c.previousDrawn, c.widening);
}

core::Status addCinematicDraws(CommandStream& stream, const DrawContext& c) {
  if (c.in.character == nullptr) return core::done();
  return addCharacterDraws(stream, c.scene, *c.in.character);
}

core::Status addMenuDraws(CommandStream& stream, const DrawContext& c) {
  if (c.in.menuFloor == nullptr) return core::done();
  const MenuFloorFrame& floor = *c.in.menuFloor;
  if (auto s = detail::addMirroredCarDraws(stream, c.scene, c.drawn, floor); !s.ok()) return s;
  if (auto s = detail::addMenuModelDraws(stream, c.scene, c.drawn.camera, floor); !s.ok()) return s;
  if (auto s = addMenuFloorDraws(stream, c.scene, floor); !s.ok()) return s;
  if (c.in.turntableSweep == nullptr) return core::done();
  return detail::addTurntableSweepDraws(stream, c.scene, c.drawn, c.previousDrawn, floor, *c.in.turntableSweep);
}

// Every caller's draws, race first, then the cinematic's character, then the menus' floor, models and sweep, then the ray-tracing record the draws are made by.
core::Status addSceneDraws(CommandStream& stream, const DrawContext& c) {
  if (auto s = addRaceDraws(stream, c); !s.ok()) return s;
  if (auto s = addCinematicDraws(stream, c); !s.ok()) return s;
  if (auto s = addMenuDraws(stream, c); !s.ok()) return s;
  return addRayTracingIfOn(stream, c.scene, c.drawn, c.in.rayTracing, c.in.rayTracingState, c.widening);
}

// The post plans (the depth of field, the grade, the fades) and the 2D layers.
core::Status addPostPlans(CommandStream& stream, const FrameInputs& in, const Settings& settings, const view::ViewFacts& drawn) {
  const auto dof = planDepthOfField(drawn.depthOfField, drawn.camera);
  if (!dof.ok()) return core::failed(dof.error);
  stream.depthOfField = dof.value;
  stream.depthOfField.scale = settings.fill.zoom;   // an enlarged picture's blur is enlarged with it (screen_fill.h)
  stream.grade = planColourGrade(drawn.grade);
  stream.fades = fadesOf(drawn.screenFade);
  stream.layer = in.layer;
  stream.mirrored = drawn.mirrored;
  if (in.preGradeLayer != nullptr) stream.preGradeLayer = *in.preGradeLayer;
  return core::done();
}

}  // namespace

core::Outcome<FrameResult> buildFrame(const FrameInputs& in, const FrameHistory& history, const Settings& settings, const Scene& scene) {
  using Result = core::Outcome<FrameResult>;
  if (auto s = check(in, settings); !s.ok()) return Result::failure(s.error);

  const view::ViewFacts drawn = view::interpolate(in.previous, in.current, in.alpha);
  if (!validCamera(drawn.camera)) return Result::failure("the camera has no projection (planes or field of view out of range)");
  // A cut is a change of generation against the facts the last frame drew (not against the previous tick: a frame may have stepped over many).
  const bool sceneKept = history.valid && drawn.sceneCut == history.drawn.sceneCut;
  const bool cameraKept = sceneKept && drawn.camera.cut == history.drawn.camera.cut;

  FrameResult result;
  CommandStream& stream = result.stream;
  if (in.spare != nullptr) adoptStorage(stream, *in.spare);
  const FrameTerms terms = fillFrameConstants(stream.frame, in, history, settings, drawn, cameraKept);

  const core::Mat4 identity = core::identity();
  stream.transforms.push_back({identity, identity});
  const float aspect = aspectOf(settings, drawn);
  const DrawContext context{in, settings, scene, drawn, sceneKept ? &history.drawn : nullptr, horizontalWidening(aspect)};
  if (auto s = addSceneDraws(stream, context); !s.ok()) return Result::failure(s.error);
  if (auto s = addPostPlans(stream, in, settings, drawn); !s.ok()) return Result::failure(s.error);

  result.history.valid = true;
  result.history.drawn = drawn;
  result.history.unjitteredViewProjection = terms.steady.viewProjection;
  result.history.unjitteredSkyViewProjection = terms.steady.skyViewProjection;
  result.history.jitterX = terms.jitterX, result.history.jitterY = terms.jitterY;
  return Result::success(std::move(result));
}

}  // namespace kamata::render

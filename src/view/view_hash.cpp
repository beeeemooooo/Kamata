#include "view/view_hash.h"

#include <cassert>
#include <cstddef>
#include <string>

#include "core/hash.h"
#include "core/value_hash.h"

namespace kamata::view {

namespace {

using core::mixValue;

// Each hasher unpacks its struct by structured binding, which names every member: a member added to the struct (into padding too) stops the
// build until the hasher is changed with it. The size beside each is a second guard on the layout.
std::uint64_t mixVector(std::uint64_t h, const core::Vec4& v) { return mixValue(mixValue(mixValue(mixValue(h, v.x), v.y), v.z), v.w); }

std::uint64_t mixMatrix(std::uint64_t h, const core::Mat4& m) {
  for (const core::Vec4& row : m.row) h = mixVector(h, row);
  return h;
}

static_assert(sizeof(Colour) == 12);
std::uint64_t mixColour(std::uint64_t h, const Colour& colour) {
  const auto& [red, green, blue] = colour;
  return mixValue(mixValue(mixValue(h, red), green), blue);
}

static_assert(sizeof(CameraFacts) == 88);
std::uint64_t mixCamera(std::uint64_t h, const CameraFacts& camera) {
  const auto& [pose, verticalFieldOfView, horizontalFieldOfView, nearDistance, farDistance, mode, cut] = camera;
  h = mixMatrix(h, pose);
  h = mixValue(mixValue(mixValue(mixValue(h, verticalFieldOfView), horizontalFieldOfView), nearDistance), farDistance);
  return mixValue(mixValue(h, mode), cut);
}

static_assert(sizeof(WheelFacts) == 32);
std::uint64_t mixWheel(std::uint64_t h, const WheelFacts& wheel) {
  const auto& [anchor, spin, spinStep, yaw, camber] = wheel;
  return mixValue(mixValue(mixValue(mixValue(mixVector(h, anchor), spin), spinStep), yaw), camber);
}

static_assert(sizeof(DirectionalLight) == 28);
std::uint64_t mixDirectional(std::uint64_t h, const DirectionalLight& light) {
  const auto& [direction, colour] = light;
  return mixColour(mixVector(h, direction), colour);
}

static_assert(sizeof(LightFacts) == 128);
std::uint64_t mixLight(std::uint64_t h, const LightFacts& light) {
  const auto& [count, directional, ambient] = light;
  h = mixValue(h, count);
  for (std::size_t i = 0; i < count; ++i) h = mixDirectional(h, directional[i]);
  return mixColour(h, ambient);
}

static_assert(sizeof(ReflectionFacts) == 20);
std::uint64_t mixReflection(std::uint64_t h, const ReflectionFacts& reflection) {
  const auto& [fade, angle, vOffset, uOffset, mode, decal] = reflection;
  h = mixValue(mixValue(mixValue(mixValue(h, fade), angle), vOffset), uOffset);
  return mixValue(mixValue(h, static_cast<std::uint8_t>(mode)), decal);
}

static_assert(sizeof(TableColour) == 4);
static_assert(sizeof(TrailFacts) == 8 * 64 + 8 * 3 + 3 + 1 + 1 + 1 + 2);   // the matrices, the levels, the flags, the newest, the written mask, the drawn flag, two bytes of tail padding
std::uint64_t mixTrail(std::uint64_t h, const TrailFacts& trail) {
  const auto& [localToView, level, finished, newest, written, drawn] = trail;
  h = mixValue(mixValue(mixValue(h, newest), written), drawn);
  for (const std::uint8_t flag : finished) h = mixValue(h, flag);
  for (std::size_t e = 0; e < localToView.size(); ++e) {
    h = mixMatrix(h, localToView[e]);
    for (const std::uint8_t lane : level[e]) h = mixValue(h, lane);
  }
  return h;
}

static_assert(sizeof(GlowFacts) == 20);
std::uint64_t mixGlow(std::uint64_t h, const GlowFacts& glow) {
  const auto& [point, push, level, lamps, divisor] = glow;
  for (const float lane : point) h = mixValue(h, lane);
  return mixValue(mixValue(mixValue(mixValue(h, push), level), lamps), divisor);
}

static_assert(sizeof(CarFacts) == 388 +sizeof(TrailFacts) + sizeof(GlowFacts) + sizeof(RiggedFrames) + sizeof(ExtraPieceFacts) + sizeof(ShadowFacts));
// A car's facts split by whether the camera has a say: the scene's (equal in every view of a frame) and the view's (its level of detail, whether it is drawn, its light, its reflection map and its light trails, which are in that view's camera space).
std::uint64_t mixCarScene(std::uint64_t h, const CarFacts& car) {
  const auto& [pose, wheels, model, detail, visible, sideHidden, wheelFacingTest, spanLeft, spanRight, cut, light, reflection, tableColours, trail, glow, rig, extra, shadow] = car;
  const auto& [lampTurn, steering] = extra;
  h = mixMatrix(h, pose);
  for (const WheelFacts& wheel : wheels) h = mixWheel(h, wheel);
  h = mixValue(h, model);
  h = mixValue(h, cut);
  for (const TableColour& colour : tableColours) h = mixValue(mixValue(mixValue(mixValue(h, colour.red), colour.green), colour.blue), colour.alpha);
  h = mixGlow(h, glow);
  if (rig.present) {   // a car without rigged frames hashes as before them
    for (const core::Mat4& frame : rig.frames) h = mixMatrix(h, frame);
  }
  h = mixValue(mixValue(h, lampTurn), steering);
  const auto& [present, roll, pitch, drop, endDrop] = shadow;
  if (!present) return h;   // (a car with no shadow frame mixes as before it; the version still moves every hash)
  return mixValue(mixValue(mixValue(mixValue(h, roll), pitch), drop), endDrop);
}

std::uint64_t mixCarView(std::uint64_t h, const CarFacts& car) {
  const auto& [pose, wheels, model, detail, visible, sideHidden, wheelFacingTest, spanLeft, spanRight, cut, light, reflection, tableColours, trail, glow, rig, extra, shadow] = car;
  h = mixValue(mixValue(h, detail), visible);
  if (!wheelFacingTest) h = mixValue(h, wheelFacingTest);   // (a car drawn with the race's side flag mixes as before it)
  if (sideHidden) h = mixValue(mixValue(mixValue(h, sideHidden), spanLeft), spanRight);   // (the mix of a car the window's sides did not hide alone is unchanged; the version mixed in below still moves every hash)
  return mixTrail(mixReflection(mixLight(h, light), reflection), trail);
}

std::uint64_t mixCar(std::uint64_t h, const CarFacts& car) { return mixCarView(mixCarScene(h, car), car); }

static_assert(sizeof(DrawnBlock) == 4);
std::uint64_t mixBlock(std::uint64_t h, const DrawnBlock& drawn) {
  const auto& [block, detail] = drawn;
  return mixValue(mixValue(h, block), detail);
}

static_assert(sizeof(CourseFacts) == 4098);
std::uint64_t mixCourse(std::uint64_t h, const CourseFacts& course) {
  const auto& [blockCount, blocks] = course;
  h = mixValue(h, blockCount);
  for (std::size_t i = 0; i < blockCount; ++i) h = mixBlock(h, blocks[i]);
  return h;
}

static_assert(sizeof(FogFacts) == 24);
std::uint64_t mixFog(std::uint64_t h, const FogFacts& fog) {
  const auto& [nearDistance, farDistance, colour, rampStart] = fog;
  return mixValue(mixColour(mixValue(mixValue(h, nearDistance), farDistance), colour), rampStart);
}

static_assert(sizeof(BillboardFacts) == 4);
std::uint64_t mixBillboard(std::uint64_t h, const BillboardFacts& billboard) {
  const auto& [weight] = billboard;
  return mixValue(h, weight);
}

static_assert(sizeof(PropFacts) == 32);
std::uint64_t mixProps(std::uint64_t h, const PropFacts& props) {
  const auto& [redFade, greenFade, yellowFade, message, sign, reverse, smallFrame, bigPicture] = props;
  return mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(h, redFade), greenFade), yellowFade), message), sign), reverse), smallFrame), bigPicture);
}

static_assert(sizeof(HudBannerFacts) == 12);
std::uint64_t mixBanner(std::uint64_t h, const HudBannerFacts& banner) {
  const auto& [kind, value, timer] = banner;
  return mixValue(mixValue(mixValue(h, kind), value), timer);
}

static_assert(sizeof(MapMarkerFacts) == 28);
std::uint64_t mixMarker(std::uint64_t h, const MapMarkerFacts& marker) {
  const auto& [shown, x, z, acrossX, acrossZ, depthX, depthZ] = marker;
  h = mixValue(mixValue(mixValue(h, shown), x), z);
  return mixValue(mixValue(mixValue(mixValue(h, acrossX), acrossZ), depthX), depthZ);
}

static_assert(sizeof(HudFacts) == 320);
std::uint64_t mixHud(std::uint64_t h, const HudFacts& hud) {
  const auto& [kind, lapRowCount, raceMode, manual, gear, place, lap, lapThreshold, shownSpeed, revs, markers, opponent, rivals, section, bestSections, player, timeLimit, carClass, carVariant, lit, bestLap, total, countdown, lapRows, banner, message, results, messageTimer, messageShown, startClock, shown] = hud;
  h = mixValue(mixValue(mixValue(mixValue(h, kind), lapRowCount), raceMode), manual);
  h = mixValue(mixValue(mixValue(mixValue(h, gear), place), lap), lapThreshold);
  h = mixValue(mixValue(h, shownSpeed), revs);
  for (const MapMarkerFacts& marker : markers) h = mixMarker(h, marker);
  h = mixValue(mixValue(mixValue(h, opponent), rivals), section);
  for (const std::int32_t time : bestSections) h = mixValue(h, time);
  h = mixValue(mixValue(mixValue(mixValue(h, player), timeLimit), carClass), carVariant);
  h = mixValue(mixValue(mixValue(mixValue(h, lit), bestLap), total), countdown);
  for (const std::int32_t row : lapRows) h = mixValue(h, row);
  h = mixBanner(h, banner);
  return mixValue(mixValue(mixValue(mixValue(mixValue(mixValue(h, message), results), messageTimer), messageShown), startClock), shown);
}

static_assert(sizeof(ParticleFact) == 32);
std::uint64_t mixParticle(std::uint64_t h, const ParticleFact& particle) {
  const auto& [position, size, colour, alpha, texture] = particle;
  h = mixValue(mixValue(h, size), alpha);
  h = mixValue(mixValue(mixValue(mixValue(h, position.x), position.y), position.z), position.w);
  for (const std::uint8_t byte : colour) h = mixValue(h, byte);
  for (const std::int16_t offset : texture) h = mixValue(h, offset);
  return h;
}

std::uint64_t mixParticles(std::uint64_t h, const ParticleFacts& facts) {
  const auto& [count, particles] = facts;
  h = mixValue(h, count);
  for (std::size_t i = 0; i < count; ++i) h = mixParticle(h, particles[i]);
  return h;
}

static_assert(sizeof(SparkBurstFact) == 40);
std::uint64_t mixSparks(std::uint64_t h, const SparkFacts& facts) {
  const auto& [count, bursts] = facts;
  h = mixValue(h, count);
  for (std::size_t i = 0; i < count; ++i) {
    const auto& [age, origin, direction, libraryRandomBefore] = bursts[i];
    h = mixValue(mixValue(h, age), libraryRandomBefore);
    for (const core::Vec4* v : {&origin, &direction}) h = mixValue(mixValue(mixValue(mixValue(h, v->x), v->y), v->z), v->w);
  }
  return h;
}

std::uint64_t mixDepthOfField(std::uint64_t h, const DepthOfFieldFacts& facts) {
  const auto& [roundTrips, projectionNear, projectionFar, rect] = facts;
  h = mixValue(mixValue(mixValue(h, roundTrips), projectionNear), projectionFar);
  for (const float edge : rect) h = mixValue(h, edge);
  return h;
}

// A frame with no grade hashes as it did before the grade existed (the cinematic's one fact adds nothing to a race's or a demo's hash, so no version moved).
std::uint64_t mixGrade(std::uint64_t h, const ColourGradeFacts& facts) {
  const auto& [on, gain, blend, curveA, curveB, flashAdd, flashMix] = facts;
  if (!on) return h;
  h = mixValue(h, on);
  for (const float lane : gain) h = mixValue(h, lane);
  h = mixValue(mixValue(mixValue(h, blend), curveA), curveB);
  if (flashAdd != 0.0f || flashMix != 0.0f) h = mixValue(mixValue(h, flashAdd), flashMix);   // a frame with no flash hashes as before the flash was here
  return h;
}

std::uint64_t mixScreenFade(std::uint64_t h, const ScreenFadeFacts& facts) {
  const auto& [fades] = facts;
  for (const ScreenFadeFact& fade : fades) {
    const auto& [colour, alpha] = fade;
    for (const std::uint8_t channel : colour) h = mixValue(h, channel);
    h = mixValue(h, alpha);
  }
  return h;
}

static_assert(sizeof(SceneryLampFacts) == 3 * sizeof(float) + 4 + 2 * sizeof(std::uint16_t) + 2 * sizeof(float));
static_assert(sizeof(SceneryObjectFacts) == 8 + sizeof(LightFacts) + kMaxSceneryParts * sizeof(core::Mat4) + kMaxSceneryLamps * sizeof(SceneryLampFacts));
std::uint64_t mixSceneryLamp(std::uint64_t h, const SceneryLampFacts& facts) {
  const auto& [place, colour, facing, levelA, levelB, sizeMin, sizeMul] = facts;
  for (const float lane : place) h = mixValue(h, lane);
  for (const std::uint8_t channel : colour) h = mixValue(h, channel);
  return mixValue(mixValue(mixValue(mixValue(mixValue(h, facing), levelA), levelB), sizeMin), sizeMul);
}

std::uint64_t mixScenery(std::uint64_t h, const SceneryFacts& facts) {
  const auto& [count, objects, beacon] = facts;
  h = mixValue(h, count);
  for (std::size_t i = 0; i < count; ++i) {
    const auto& [slot, type, partCount, lampCount, generation, light, parts, lamps] = objects[i];
    h = mixValue(mixValue(mixValue(mixValue(mixValue(h, slot), type), partCount), lampCount), generation);
    h = mixLight(h, light);
    for (std::size_t p = 0; p < partCount; ++p) h = mixMatrix(h, parts[p]);
    for (std::size_t l = 0; l < lampCount; ++l) h = mixSceneryLamp(h, lamps[l]);
  }
  const auto& [lit, facing, colour, world] = beacon;
  h = mixValue(h, lit);
  if (!lit) return h;
  h = mixValue(h, facing);
  for (const std::uint8_t channel : colour) h = mixValue(h, channel);
  return mixMatrix(h, world);
}

static_assert(sizeof(ViewportFacts) == 16 && sizeof(ListenerFacts) == 1);
std::uint64_t mixViewport(std::uint64_t h, const ViewportFacts& viewport) {
  const auto& [x, y, width, height] = viewport;
  return mixValue(mixValue(mixValue(mixValue(h, x), y), width), height);
}

static_assert(sizeof(ViewFacts) == 10008 + kMaxCars * 12 + 24 + sizeof(ColourGradeFacts) + kMaxCars * (sizeof(TrailFacts) + sizeof(GlowFacts) + sizeof(RiggedFrames) + sizeof(ExtraPieceFacts) + sizeof(ShadowFacts)) + sizeof(ParticleFacts) + sizeof(SparkFacts) + sizeof(SceneryFacts));

}  // namespace

std::uint64_t hashViewFacts(const ViewFacts& facts) {
  assert(withinCapacity(facts));
  const auto& [camera, carCount, cars, course, light, fog, billboard, props, hud, particles, sparks, scenery, raceTicks, depthOfField, screenFade, grade, sceneCut, index, viewport, listener, mirrored] = facts;
  std::uint64_t h = mixValue(core::kFnvOffset, kViewFactsVersion);   // every version bump moves every facts hash: re-pin the stored ones (view_unit, host_split_hash)
  h = mixViewport(mixValue(h, index), viewport);
  h = mixValue(h, listener.follows);
  if (mirrored) h = mixValue(h, mirrored);   // (a view that is not the mirror mixes as before; the version moves every hash)
  h = mixCamera(h, camera);
  h = mixValue(h, carCount);
  for (std::size_t i = 0; i < carCount; ++i) h = mixCar(h, cars[i]);
  h = mixCourse(h, course);
  h = mixLight(h, light);
  h = mixFog(h, fog);
  h = mixBillboard(h, billboard);
  h = mixProps(h, props);
  h = mixHud(h, hud);
  h = mixParticles(h, particles);
  h = mixSparks(h, sparks);
  h = mixScenery(h, scenery);
  h = mixScreenFade(mixDepthOfField(mixValue(h, raceTicks), depthOfField), screenFade);
  return mixValue(mixGrade(h, grade), sceneCut);
}

namespace {

// What every view of a frame shares: the cars' own facts (not what depends on the camera: their level of detail, whether they are drawn, their light, reflection and trails), the props, the particles, the sparks,
// the scenery, the clock and the flyover's and the cinematic's screen facts.
std::uint64_t hashScene(const ViewFacts& facts) {
  const auto& [camera, carCount, cars, course, light, fog, billboard, props, hud, particles, sparks, scenery, raceTicks, depthOfField, screenFade, grade, sceneCut, index, viewport, listener, mirrored] = facts;
  std::uint64_t h = mixValue(core::kFnvOffset, carCount);
  for (std::size_t i = 0; i < carCount; ++i) h = mixCarScene(h, cars[i]);
  h = mixProps(h, props);
  h = mixSparks(mixParticles(h, particles), sparks);
  h = mixScenery(h, scenery);
  h = mixScreenFade(mixDepthOfField(mixValue(h, raceTicks), depthOfField), screenFade);
  return mixGrade(h, grade);
}

}  // namespace

bool sameScene(const FrameFacts& frame) {
  for (int i = 1; i < frame.viewCount; ++i) {
    if (hashScene(frame.views[static_cast<std::size_t>(i)]) != hashScene(frame.views[0])) return false;
  }
  return true;
}

core::Outcome<std::uint64_t> hashFrameFacts(const FrameFacts& frame) {
  using Result = core::Outcome<std::uint64_t>;
  if (!withinCapacity(frame)) return Result::failure("the frame's facts are over their capacity (" + std::to_string(frame.viewCount) + " views)");
  if (!sameScene(frame)) return Result::failure("the frame's " + std::to_string(frame.viewCount) + " views do not hold one scene");
  std::uint64_t h = mixValue(core::kFnvOffset, kViewFactsVersion);
  h = mixValue(h, frame.viewCount);
  for (int i = 0; i < frame.viewCount; ++i) h = mixValue(h, hashViewFacts(frame.views[static_cast<std::size_t>(i)]));
  return Result::success(h);
}

}  // namespace kamata::view

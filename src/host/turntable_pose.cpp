#include "host/turntable_pose.h"

#include "core/angle.h"
#include "core/rotation.h"
#include "host/turntable_lamps.h"
#include "view/menu_scene_kinds.h"

namespace kamata::host {

namespace {

namespace word = view::turntable_word;

// The six vectors of a key (docs/formats/TURNTABLE_PATH.md 2): v0 the eye before the camera's turn, v1 the camera's angles (x the pitch, y the yaw), v2 the car's or the engine's place, v3 its angles; v4 (a translation), v5
// (angles) and the scalar make the sweep's second matrix (`turntableSweepMatrix`).
constexpr std::size_t kEye = 0, kCameraAngles = 1, kPlace = 2, kAngles = 3, kSweepPlace = 4, kSweepAngles = 5;
constexpr std::int32_t kAlphaOne = 0x80;   // the game's alpha of one

// `0x229770`: an angle brought into [-pi, pi] by whole turns (the floats at 0x332F54 to 0x332F60: -pi, two pi, pi, two pi, the bits of `core::kPi` and `core::kTwoPi`) before the game stores it or turns by it. A loop,
// unlike `core::wrapOnce`'s single step: the game's routine loops. Needed, not cosmetic: the sine and cosine of `core/rotation.h` hold over that range only (an engine path's yaw of -3.70 turned the eye the wrong way).
float wrapped(float angle) {
  while (angle < -core::kPi) angle += core::kTwoPi;
  while (core::kPi < angle) angle -= core::kTwoPi;
  return angle;
}

core::Vec4 wrappedAngles(const core::Vec4& angles) { return {wrapped(angles.x), wrapped(angles.y), wrapped(angles.z), angles.w}; }

// `0x2296B8` over the six vectors, and the scalar's blend of `0x229A38`.
TurntableKeyAt keyAt(const assets::TurntableShot& shot, std::int32_t elapsed, std::uint32_t index) {
  const float t = static_cast<float>(elapsed) / static_cast<float>(shot.length);
  const float held = t > 1.0f ? 1.0f : t;
  TurntableKeyAt key;
  key.shot = index;
  for (std::size_t v = 0; v < key.vectors.size(); ++v) {
    const core::Vec4& a = shot.from.vectors[v];
    const core::Vec4& b = shot.to.vectors[v];
    key.vectors[v] = {a.x * (1.0f - held) + b.x * held, a.y * (1.0f - held) + b.y * held, a.z * (1.0f - held) + b.z * held, a.w * (1.0f - held) + b.w * held};
  }
  key.scalar = shot.from.scalar * (1.0f - t) + shot.to.scalar * t;
  for (const std::size_t angles : {kCameraAngles, kAngles, kSweepAngles}) key.vectors[angles] = wrappedAngles(key.vectors[angles]);   // `0x2297D0` and `0x22A0D0` wrap the angle vectors first
  return key;
}

// `0x2CA7C0`: the identity turned about z, then y, then x by the angles themselves.
core::Mat4 turnedByAngles(const core::Vec4& angles) {
  core::Mat4 turn = core::rotateRows(core::rotationZ(angles.z), core::identity());
  turn = core::rotateRows(core::rotationY(angles.y), turn);
  return core::rotateRows(core::rotationX(angles.x), turn);
}

// The camera of a key (`0x2297D0`, `0x22A0D0`): the block's pitch and yaw, and the eye v0 turned by them (`0x2CA680` about x, then `0x2CA720` about y, `0x2CA220`).
view::CameraFacts cameraOfKey(const TurntableKeyAt& key, const MenuSceneLook& look, std::uint32_t cut) {
  const float pitch = key.vectors[kCameraAngles].x, yaw = key.vectors[kCameraAngles].y;
  const core::Mat4 turn = core::rotateRows(core::rotationY(yaw), core::turnedAboutX(pitch));
  const core::Vec4& v0 = key.vectors[kEye];
  const core::Vec4 eye = core::transform(turn, core::Vec4{v0.x, v0.y, v0.z, 0.0f});
  return menuCamera(yaw, pitch, {eye.x, eye.y, eye.z, 1.0f}, look, cut);
}

// The tick's last turntable request of a drawing phase.
const view::MenuSceneRequest* drawingRequest(const view::MenuCallFrame& frame) {
  const view::MenuSceneRequest* found = nullptr;
  for (const view::MenuSceneRequest& request : frame.scenes) {
    if (request.kind != view::kindOf(view::MenuSceneKind::Turntable)) continue;
    const std::uint32_t phase = request.words[word::kPhase];
    if (phase == word::kPhaseCar || phase == word::kPhaseEngine) found = &request;
  }
  return found;
}

}  // namespace

core::Mat4 turntableSweepMatrix(const TurntableKeyAt& key) {
  core::Mat4 m = turnedByAngles(wrappedAngles(key.vectors[kSweepAngles]));
  m.row[3] = key.vectors[kSweepPlace];
  // `0x2246A0` scales the part matrix's sixteen numbers by 1 / scalar before `0x2CA250` multiplies: the same as scaling M's.
  const float inverse = 1.0f / key.scalar;
  for (core::Vec4& row : m.row) row = {row.x * inverse, row.y * inverse, row.z * inverse, row.w * inverse};
  return m;
}

std::optional<TurntableCarShot> turntableCarShot(const assets::TurntablePath& path, std::int32_t frame) {
  if (frame < 0 || frame >= assets::turntableCarFrames(path)) return std::nullopt;
  // The shot playing: the first of nonzero length whose start (the running sum of the steps) plus its length passes the frame.
  std::int32_t start = 0;
  std::size_t index = 0;
  for (; index < path.shots.size(); ++index) {
    const assets::TurntableShot& shot = path.shots[index];
    if (shot.length == 0) continue;
    if (frame < start + shot.length) break;
    start += shot.step;
  }
  if (index == path.shots.size()) return std::nullopt;
  const assets::TurntableShot& shot = path.shots[index];
  TurntableCarShot out;
  out.key = keyAt(shot, frame - start, static_cast<std::uint32_t>(index));
  // Past the shot's start plus its step, the next shot (of nonzero length, at its own start) plays under it, and the first fades: ((length - step) - max(0, elapsed - step)) * 0x80 / (length - step).
  const std::int32_t nextStart = start + shot.step;
  if (frame >= nextStart) {
    std::int32_t at = nextStart;
    for (std::size_t n = index + 1; n < path.shots.size(); ++n) {
      const assets::TurntableShot& next = path.shots[n];
      if (next.length == 0) continue;
      if (frame < at + next.length) {
        out.next = keyAt(next, frame - at, static_cast<std::uint32_t>(n));
        break;
      }
      at += next.step;
    }
  }
  const std::int32_t overlap = shot.length - shot.step;
  if (overlap != 0) {
    std::int32_t into = frame - start - shot.step;
    if (into < 0) into = 0;
    out.alpha = (overlap - into) * 0x80 / overlap;
  }
  return out;
}

std::optional<TurntableKeyAt> turntableEngineKey(const assets::TurntablePath& path, std::int32_t frame) {
  if (frame < 0 || frame >= assets::turntableEngineFrames(path)) return std::nullopt;
  std::int32_t start = 0;
  std::uint32_t index = 0;
  for (const assets::TurntableShot& shot : path.shots) {
    ++index;
    if (shot.length == 0) continue;
    if (frame < start + shot.length) return keyAt(shot, frame - start, index - 1);
    start += shot.length;
  }
  return std::nullopt;
}

namespace {

// The cut generation of a picture of shot `shot` of a car's path (`engine` false) or an engine's: the set's generation with the phase and the shot in the low bits, so that a change of shot (or of phase) is a cut and a
// shot that goes on keeps its history (a path has at most 22 shots).
std::uint32_t shotCut(std::uint32_t cut, bool engine, std::uint32_t shot) { return cut * 128 + (engine ? 64u : 0u) + (shot & 63u); }

// One shot of phase 1 (`0x2297D0`): the car of `shapes[0]` at the car object's place v2 turned by v3's y, under the key's camera, with the lamps the path's events have lit at `at`.
void carShot(const assets::TurntablePath& path, std::int32_t at, const TurntableKeyAt& key, const MenuSceneLook& look, const MenuCarShape& shape, std::uint32_t cut, view::ViewFacts& facts) {
  cut = shotCut(cut, false, key.shot);
  facts = {};
  facts.camera = cameraOfKey(key, look, cut);
  facts.sceneCut = cut;
  facts.carCount = 1;
  const core::Vec4& place = key.vectors[kPlace];
  facts.cars[0] = menuCarAt(key.vectors[kAngles].y, {place.x, place.y, place.z, 1.0f}, shape, look.turntableLight, cut);
  facts.cars[0].tableColours = turntableLampColours(path, at, look.lampCeiling);
}

// Phase 1: the picture under (during a dissolve the second shot, which the game draws last: the camera block holds its camera) and, in a dissolve, the first shot, which `0x229B38` draws into a picture of its own first
// and lays over it with a sprite at the alpha.
TurntablePicture carFacts(const assets::TurntablePath& path, std::int32_t at, const MenuSceneLook& look, std::span<const MenuCarShape> shapes, std::uint32_t cut, view::ViewFacts& facts, render::MenuFloorFrame& floor,
                          view::ViewFacts* overFacts) {
  if (shapes.empty()) return {};
  const auto shot = turntableCarShot(path, at);
  if (!shot) return {};
  floor = {};
  TurntablePicture out{true, std::nullopt, std::nullopt, std::nullopt};
  if (!shot->next) {
    carShot(path, at, shot->key, look, shapes[0], cut, facts);
    out.sweep = turntableSweepMatrix(shot->key);
    return out;
  }
  carShot(path, at, *shot->next, look, shapes[0], cut, facts);
  out.sweep = turntableSweepMatrix(*shot->next);
  if (overFacts != nullptr && shot->alpha > 0) {
    carShot(path, at, shot->key, look, shapes[0], cut, *overFacts);
    out.overAlpha = static_cast<float>(shot->alpha) / static_cast<float>(kAlphaOne);
    out.overSweep = turntableSweepMatrix(shot->key);
  }
  return out;
}

// Phase 2 (`0x22A0D0`): the engine's matrix is the identity turned by v3 (`0x2CA7C0`) with the translation v2, no scale (`0x2226E0`); its environment pass reads the engines' map (745, registered at the half's first
// frame). The car is not drawn.
TurntablePicture engineFacts(const MenuTurntableScene& scene, std::int32_t at, const MenuSceneLook& look, std::span<const MenuCarShape> shapes, std::uint32_t cut, view::ViewFacts& facts, render::MenuFloorFrame& floor) {
  const auto key = turntableEngineKey(scene.enginePath, at);
  if (!key) return {};
  cut = shotCut(cut, true, key->shot);
  facts = {};
  floor = {};
  facts.camera = cameraOfKey(*key, look, cut);
  facts.sceneCut = cut;
  facts.carCount = static_cast<std::uint8_t>(shapes.size() < view::kMaxCars ? shapes.size() : view::kMaxCars);
  for (std::size_t slot = 0; slot < facts.carCount; ++slot) {
    facts.cars[slot].model = shapes[slot].model;   // an undrawn slot keeps its model: the renderer checks it against the scene's car
    facts.cars[slot].visible = false;
  }
  core::Mat4 world = turnedByAngles(key->vectors[kAngles]);
  const core::Vec4& place = key->vectors[kPlace];
  world.row[3] = {place.x, place.y, place.z, 1.0f};
  floor.models.push_back({scene.engineSlot, world, look.turntableLight, render::MenuModelMap::Engine});
  // `0x22A0D0`: the same second matrix over the engine's matrix, every part of its set (`0x224770`).
  return {true, std::nullopt, turntableSweepMatrix(*key), std::nullopt};
}

}  // namespace

TurntablePicture turntableViewFacts(const view::MenuCallFrame& frame, const MenuSceneLook& look, const MenuTurntableScene& scene, std::span<const MenuCarShape> shapes, std::uint32_t cut, view::ViewFacts& facts,
                                    render::MenuFloorFrame& floor, view::ViewFacts* overFacts) {
  const view::MenuSceneRequest* request = drawingRequest(frame);
  if (request == nullptr) return {};
  const auto at = static_cast<std::int32_t>(request->words[word::kFrame]);
  if (request->words[word::kPhase] == word::kPhaseCar) return carFacts(scene.carPath, at, look, shapes, cut, facts, floor, overFacts);
  return engineFacts(scene, at, look, shapes, cut, facts, floor);
}

}  // namespace kamata::host

#include "render/frontend/detail/car_environment.h"

#include "core/angle.h"
#include "core/atan.h"
#include "core/contract.h"
#include "core/rotation.h"
#include "render/frontend/pass_behaviour.h"

namespace kamata::render::detail {

namespace {

constexpr float kMinimumDepth = 1e-8f;   // the game's constant (gp - 0x7774) that stands for a depth of 0 or less
constexpr float kTexelsPerStep = 1.0f / 16.0f;   // the offsets are in 1/16 texel
constexpr float kFadeOne = 128.0f;

// What the shader reads for a mode of the strips: its `LitConstants::mode` and the strip picture the game's word table at `0x2F5230` names for the mode (`0x226460`; the pictures are indexed by the game's mode: 1 the tunnel's,
// 2 the open road's, 3 the open road's third). The game's modes 2 and 3 differ by their strip picture only. The modes with no strips are not asked for.
struct StripChoice {
  std::uint32_t shaderMode;
  TextureId picture;
};
StripChoice stripChoiceOf(view::ReflectionMode mode, const SceneReflection& pictures) {
  switch (mode) {
    case view::ReflectionMode::Tunnel: return {kTunnelEnvironmentMode, pictures.strips[1]};
    case view::ReflectionMode::Open: return {kOpenEnvironmentMode, pictures.strips[2]};
    case view::ReflectionMode::OpenThird: return {kOpenEnvironmentMode, pictures.strips[3]};
    case view::ReflectionMode::None:
    case view::ReflectionMode::Sky:
    case view::ReflectionMode::Menu: break;
  }
  core::contractViolation("a car's environment draw asked for the strips of a reflection mode that has none");
}

float dot3(const core::Vec4& a, const core::Vec4& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The yaw the original takes (`0x222890`): the angle of the car's position in the camera's view, atan2(x, z) with z held above 0 (the game's constant 1e-8 when it is not).
float environmentYaw(const view::CameraFacts& camera, const core::Mat4& carPose) {
  const core::Vec4 toCar = {carPose.row[3].x - camera.pose.row[3].x, carPose.row[3].y - camera.pose.row[3].y, carPose.row[3].z - camera.pose.row[3].z, 0.0f};
  const float x = dot3(toCar, camera.pose.row[0]);   // the camera's rows are the view's axes in the world
  float z = dot3(toCar, camera.pose.row[2]);
  if (z <= 0.0f) z = kMinimumDepth;
  return core::arctangent2Core(x, z);
}

// M610 (`0x222890`): the identity turned about y by minus the yaw and then about x by a quarter turn, as rows.
core::Mat4 environmentMatrix(float yaw) { return core::rotateRows(core::rotationX(core::kHalfPi), core::turnedAboutY(0.0f - yaw)); }

// The menus' M610 (`0x222960`, which `0x227298` calls instead of `0x222890` when the draw record's environment flag, record + 8, is 0, as the menus' cars have it): the view matrix (world to camera: the camera's
// rotation transposed, its rows being the view's axes in the world) turned about y by minus the yaw, with no quarter turn about x. A surface facing the camera reads the map's centre (docs/formats/MENU_REFLECTION.md 3).
core::Mat4 worldToCamera(const view::CameraFacts& camera) {
  const core::Mat4& p = camera.pose;
  return {{{p.row[0].x, p.row[1].x, p.row[2].x, 0.0f}, {p.row[0].y, p.row[1].y, p.row[2].y, 0.0f}, {p.row[0].z, p.row[1].z, p.row[2].z, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
}
core::Mat4 menuEnvironmentMatrix(const view::CameraFacts& camera, float yaw) { return core::rotateRows(core::rotationY(0.0f - yaw), worldToCamera(camera)); }

// The constants of a draw lit by `light` (the frame's when `light` is none).
LitConstants litConstants(const view::LightFacts& light, const FrameConstants& frame) {
  LitConstants e = frameLitConstants(frame);
  if (light.count > 0) {
    e.lightCount = light.count;
    for (unsigned i = 0; i < light.count; ++i) {
      const view::Colour& c = light.directional[i].colour;
      e.lightDirection[i] = light.directional[i].direction;
      e.lightColour[i] = {c.red, c.green, c.blue, 0.0f};
    }
    e.ambient = {light.ambient.red, light.ambient.green, light.ambient.blue, 0.0f};
  }
  return e;
}

// The matrix `matrix` names for a draw at `pose`. `View` (`0x2227A0`, the engine model's matrices: the game's environment rotation is the model's rotation times the view matrix `0x1DE0CE0`) is the view alone here:
// the shader applies the rows to the world-space normal (the model's normal already turned by the model's rotation), so the model's rotation is not in the rows, and `pose` is not read.
core::Mat4 environmentMatrixOf(const view::CameraFacts& camera, const core::Mat4& pose, EnvironmentMatrix matrix) {
  if (matrix == EnvironmentMatrix::View) return worldToCamera(camera);
  const float yaw = environmentYaw(camera, pose);
  static_assert(static_cast<int>(EnvironmentMatrix::View) == 2, "the branches name every EnvironmentMatrix");
  return matrix == EnvironmentMatrix::Menu ? menuEnvironmentMatrix(camera, yaw) : environmentMatrix(yaw);
}

// M610's three rows for a draw at `pose`, made the `matrix` way.
void setEnvironmentRows(LitConstants& e, const view::CameraFacts& camera, const core::Mat4& pose, EnvironmentMatrix matrix) {
  const core::Mat4 m = environmentMatrixOf(camera, pose, matrix);
  e.row0 = {m.row[0].x, m.row[0].y, m.row[0].z, 0.0f};
  e.row1 = {m.row[1].x, m.row[1].y, m.row[1].z, 0.0f};
  e.row2 = {m.row[2].x, m.row[2].y, m.row[2].z, 0.0f};
}

}  // namespace

LitConstants frameLitConstants(const FrameConstants& frame) {
  LitConstants constants;
  constants.lightCount = frame.lightCount;
  constants.lightDirection = frame.lightDirection;
  constants.lightColour = frame.lightColour;
  constants.ambient = frame.ambient;
  return constants;
}

LitConstants turntableSweepConstants(const core::Mat4& sweep) {
  LitConstants constants;
  constants.row0 = {sweep.row[0].x, sweep.row[1].x, sweep.row[2].x, sweep.row[3].x};
  constants.row1 = {sweep.row[0].y, sweep.row[1].y, sweep.row[2].y, sweep.row[3].y};
  return constants;
}

Material turntableSweepMaterial(TextureId picture) {
  Material m;
  m.texture = picture;
  m.magnify = m.minify = Filter::Linear;
  m.wrapU = m.wrapV = Wrap::Clamp;
  OutputState& output = m.state.output;
  output.blend = behaviour::kSourceOver;
  output.alphaTest = {false, Compare::Always, 0, AlphaFail::Keep};
  output.depth = {Compare::GreaterEqual, false};
  output.write = {true, false, false};
  m.state.shade.function = TextureFunction::Decal;
  m.state.shade.textureAlpha = true;
  return m;
}

LitConstants carConstantsOf(const view::CameraFacts& camera, const view::CarFacts& car, const core::Mat4& pose, const SceneReflection& pictures, const FrameConstants& frame) {
  LitConstants e = litConstants(car.light, frame);
  if (car.reflection.mode == view::ReflectionMode::None) return e;
  const view::ReflectionFacts& r = car.reflection;
  setEnvironmentRows(e, camera, pose, r.mode == view::ReflectionMode::Menu ? EnvironmentMatrix::Menu : EnvironmentMatrix::Race);
  if (r.mode == view::ReflectionMode::Sky || r.mode == view::ReflectionMode::Menu) {
    e.map = {0.0f, 1.0f, 0.0f, 0.0f};   // one picture as it is (as the scenery objects' map): the fade is one and the strips' parameters are not read
    e.mode = kSceneryEnvironmentMode;
    e.decal = r.decal ? 1u : 0u;
    e.skyTexture = static_cast<std::uint32_t>(r.mode == view::ReflectionMode::Menu ? pictures.menuCar : pictures.sky);
    return e;
  }
  e.map = {r.angle, static_cast<float>(r.fade) / kFadeOne, static_cast<float>(r.vOffset) * kTexelsPerStep, static_cast<float>(r.uOffset) * kTexelsPerStep};
  const StripChoice strips = stripChoiceOf(r.mode, pictures);
  e.mode = strips.shaderMode;
  e.decal = r.decal ? 1u : 0u;
  e.skyTexture = static_cast<std::uint32_t>(pictures.sky);
  e.stripTexture = static_cast<std::uint32_t>(strips.picture);
  return e;
}

LitConstants sceneryConstantsOf(const view::CameraFacts& camera, const view::LightFacts& light, const core::Mat4& pose, TextureId map, const FrameConstants& frame, EnvironmentMatrix matrix) {
  LitConstants e = litConstants(light, frame);
  setEnvironmentRows(e, camera, pose, matrix);
  e.map = {0.0f, 1.0f, 0.0f, 0.0f};   // the picture as it is: the fade is one and the strips' parameters are not read
  e.mode = kSceneryEnvironmentMode;
  e.skyTexture = static_cast<std::uint32_t>(map);
  return e;
}

}  // namespace kamata::render::detail

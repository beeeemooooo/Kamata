// Playtest 4: the status report's turntable as facts (host/turntable_pose.h, docs/formats/TURNTABLE_PATH.md).
//   (no argument) host_turntable_pose_unit: a made-up path, no disc: which shot plays (`0x229B38`: starts at the running sum of the steps, a shot of length 0 skipped), the dissolve's second key and alpha, the engine's
//     shots (`0x22A4D8`: at the sum of the lengths), the blend, the angles wrapped (`0x229770`), the frame past the path, and the facts of a request: the car posed under the path's camera in phase 1,
//     the engine in phase 2, nothing for phases 3 and 4.
//   --oracle host_turntable_pose_oracle: the oracle's W7 walk with the camera block traced (run `pt4-w7-cam`: blocks 1E30800:100, 1DE0E10:40, 1DB2AB0:40): at every tick of the turntable that draws, the block's pitch,
//     yaw and eye and the car object's place and angles equal what Kamata's evaluation of the disc's paths (car 0, engine 0: the FIARO and its KA-30FR) gives for the frame the tick drew. Skipped (77) without
//     KAMATA_DISC_FOLDER or KAMATA_MENU_TRACES (the folder that holds pt4-w7-cam/menu.kmtr).
//   --frames host_turntable_frames_disc: `host::readTurntableFrames` reads the release's 21 car paths (1200 frames each) and 22 engine paths (900 each), and looks a count up by model or engine. Skipped (77) without
//     KAMATA_DISC_FOLDER.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/turntable_path.h"
#include "check.h"
#include "core/rotation.h"
#include "host/turntable_frames.h"
#include "host/turntable_pose.h"
#include "menu/trace_reader.h"
#include "view/menu_scene_kinds.h"

int g_failures = 0;

namespace {

using namespace kamata;

assets::TurntableShot shotOf(std::int32_t length, std::int32_t step, float fromZ, float toZ, float fromScalar = 30.0f, float toScalar = 30.0f) {
  assets::TurntableShot shot;
  shot.length = length;
  shot.step = step;
  shot.from.vectors[0] = {0.0f, 0.0f, fromZ, 0.0f};
  shot.to.vectors[0] = {0.0f, 0.0f, toZ, 0.0f};
  shot.from.scalar = fromScalar;
  shot.to.scalar = toScalar;
  return shot;
}

view::MenuSceneRequest turntableRequest(std::uint32_t phase, std::uint32_t frame) {
  view::MenuSceneRequest r;
  r.kind = view::kindOf(view::MenuSceneKind::Turntable);
  r.words[view::turntable_word::kPhase] = phase;
  r.words[view::turntable_word::kFrame] = frame;
  return r;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// The sweep's second matrix (`host::turntableSweepMatrix`, `0x2297D0` with `0x2246E0`): a key with v4 = (2, -4, 6, 1), the scalar 2, and the point (1, 3, 5) of the world, worked by hand.
//   v5 = (0, 0, pi/2): M's rows are the identity's turned about z by a quarter, (0, 1, 0), (-1, 0, 0), (0, 0, 1), and v4: the point gives (0, 1, 0) + 3 (-1, 0, 0) + 5 (0, 0, 1) + (2, -4, 6) = (-1, -3, 11),
//     over the scalar (-0.5, -1.5, 5.5): the translation is divided by the scalar as the rotation is;
//   v5 = (pi/2, 0, pi/2): turned about z, then about x (`0x2CA7C0`: z, y, then x): the rows (0, 0, 1), (-1, 0, 0), (0, -1, 0): (-1, -9, 7) over 2, (-0.5, -4.5, 3.5);
//   v5's angles a whole turn away (`0x229770` brings them into [-pi, pi]) give the same matrix.
void checkSweepMatrix() {
  constexpr float kQuarter = 1.5707963f;
  host::TurntableKeyAt key;
  key.vectors[4] = {2.0f, -4.0f, 6.0f, 1.0f};
  key.scalar = 2.0f;
  const core::Vec4 point{1.0f, 3.0f, 5.0f, 1.0f};
  key.vectors[5] = {0.0f, 0.0f, kQuarter, 0.0f};
  core::Vec4 p = core::transform(host::turntableSweepMatrix(key), point);
  CHECK(near(p.x, -0.5f) && near(p.y, -1.5f) && near(p.z, 5.5f));
  key.vectors[5] = {kQuarter, 0.0f, kQuarter, 0.0f};
  const core::Mat4 turned = host::turntableSweepMatrix(key);
  p = core::transform(turned, point);
  CHECK(near(p.x, -0.5f) && near(p.y, -4.5f) && near(p.z, 3.5f));
  key.vectors[5] = {kQuarter + 6.2831853f, 0.0f, kQuarter - 6.2831853f, 0.0f};
  const core::Mat4 wrapped = host::turntableSweepMatrix(key);
  for (int r = 0; r < 4; ++r) CHECK(near(wrapped.row[r].x, turned.row[r].x) && near(wrapped.row[r].y, turned.row[r].y) && near(wrapped.row[r].z, turned.row[r].z));
  // The scalar divides every row, the translation's w too.
  CHECK(near(turned.row[3].x, 1.0f) && near(turned.row[3].y, -2.0f) && near(turned.row[3].z, 3.0f) && near(turned.row[3].w, 0.5f));
}

int unitRun() {
  assets::TurntablePath car;
  car.shots = {shotOf(150, 60, -100.0f, -50.0f, 30.0f, 60.0f), shotOf(0, 500, 0.0f, 0.0f), shotOf(100, 100, -10.0f, -20.0f), shotOf(40, 40, -1.0f, -1.0f)};
  CHECK(assets::turntableCarFrames(car) == 700);   // 60 + 500 + 100 + 40: every step counts toward the frame count
  // Frame 30: shot 0 alone, half way along its blend.
  auto at30 = host::turntableCarShot(car, 30);
  CHECK(at30 && !at30->next && at30->alpha == 0x80 && at30->key.vectors[0].z == -90.0f);
  // Frame 90: past shot 0's step (60): shot 2 (the zero-length shot 1 is skipped, and its step is not added) plays under it from frame 60, and shot 0 fades: (90 - 30) * 0x80 / 90.
  auto at90 = host::turntableCarShot(car, 90);
  CHECK(at90 && at90->next && at90->alpha == (90 - 30) * 0x80 / 90);
  if (at90 && at90->next) CHECK(at90->next->vectors[0].z == -13.0f);   // 30 of shot 2's 100 frames
  // Frame 159: shot 0 is over (150): shot 2 alone at 99 of 100; frame 160: shot 2 (length = step) has ended and shot 3 plays from its start, no overlap.
  auto at159 = host::turntableCarShot(car, 159);
  CHECK(at159 && !at159->next && at159->alpha == 0x80 && std::fabs(at159->key.vectors[0].z - -19.9f) < 1e-4f);
  auto at160 = host::turntableCarShot(car, 160);
  CHECK(at160 && !at160->next && at160->key.vectors[0].z == -1.0f);
  CHECK(!host::turntableCarShot(car, 700) && !host::turntableCarShot(car, -1));   // past the path: nothing drawn
  CHECK(at30 && std::fabs(at30->key.scalar - 36.0f) < 1e-4f);   // the scalar blends as the vectors do (30 to 60, a fifth of the way)
  // The angle vectors are wrapped into [-pi, pi] (`0x229770`): a yaw of -3.70 is kept as 2.58.
  assets::TurntablePath turned;
  turned.shots = {shotOf(100, 100, -135.0f, -135.0f)};
  turned.shots[0].from.vectors[1] = turned.shots[0].to.vectors[1] = {0.0f, -3.70007f, 0.0f, 0.0f};
  auto wrappedKey = host::turntableCarShot(turned, 10);
  CHECK(wrappedKey && std::fabs(wrappedKey->key.vectors[1].y - (-3.70007f + 6.2831855f)) < 1e-5f);
  // The engine: shots at the sum of their lengths, zero lengths skipped, no overlap.
  assets::TurntablePath engine;
  engine.shots = {shotOf(200, 0, -100.0f, -100.0f), shotOf(0, 400, 5.0f, 5.0f), shotOf(1, 410, -7.0f, -7.0f), shotOf(100, 410, -10.0f, -30.0f)};
  CHECK(assets::turntableEngineFrames(engine) == 301);
  auto e199 = host::turntableEngineKey(engine, 199), e200 = host::turntableEngineKey(engine, 200), e251 = host::turntableEngineKey(engine, 251);
  CHECK(e199 && e199->vectors[0].z == -100.0f && e200 && e200->vectors[0].z == -7.0f && e251 && e251->vectors[0].z == -20.0f);
  CHECK(!host::turntableEngineKey(engine, 301));

  // The facts: phase 1 poses the car under the camera of the key, phase 2 the engine, phases 3 and 4 nothing.
  host::MenuTurntableScene scene{car, engine, 3};
  scene.carPath.shots[0].from.vectors[1] = {0.0f, 1.5707963f, 0.0f, 0.0f};   // the camera turned a quarter about y
  scene.carPath.shots[0].to.vectors[1] = scene.carPath.shots[0].from.vectors[1];
  scene.carPath.shots[0].from.vectors[2] = scene.carPath.shots[0].to.vectors[2] = {1.0f, -7.0f, 9.0f, 0.0f};
  scene.carPath.shots[0].from.vectors[3] = scene.carPath.shots[0].to.vectors[3] = {0.0f, 0.75f, 0.0f, 0.0f};
  host::MenuSceneLook look;
  look.turntableLight.count = 3;
  look.verticalFieldOfView = 0.4f;
  host::MenuCarShape shape;
  shape.model = 5;
  const host::MenuCarShape shapes[] = {shape};
  view::MenuCallFrame frame;
  frame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 0));
  view::ViewFacts facts;
  render::MenuFloorFrame floor;
  CHECK(host::turntableViewFacts(frame, look, scene, shapes, 7, facts, floor));
  // The eye (0, 0, -100) turned a quarter about y lies on x (the camera block's eye is the key's v0 turned by the camera's angles).
  CHECK(std::fabs(facts.camera.pose.row[3].x - -100.0f) < 1e-3f && std::fabs(facts.camera.pose.row[3].z) < 1e-3f && facts.camera.cut == 7 * 128 + 0);   // the set's generation 7, the car phase, shot 0
  CHECK(facts.carCount == 1 && facts.cars[0].visible && facts.cars[0].model == 5 && facts.cars[0].pose.row[3].x == 1.0f && facts.cars[0].pose.row[3].y == -7.0f && facts.cars[0].pose.row[3].z == 9.0f);
  CHECK(facts.cars[0].light.count == 3 && floor.models.empty());
  frame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseEngine, 250));   // the last drawing request wins
  CHECK(host::turntableViewFacts(frame, look, scene, shapes, 8, facts, floor));
  CHECK(facts.carCount == 1 && !facts.cars[0].visible && floor.models.size() == 1);
  CHECK(facts.camera.cut == 8 * 128 + 64 + 3);   // the engine phase is a cut of its own: the set's generation 8, the engine bit, its shot 3 (frame 250)
  if (floor.models.size() == 1) CHECK(floor.models[0].slot == 3 && floor.models[0].map == render::MenuModelMap::Engine && floor.models[0].world.row[3].w == 1.0f);
  view::MenuCallFrame none;
  none.scenes.push_back(turntableRequest(view::turntable_word::kPhaseTeardown, 0));
  none.scenes.push_back(turntableRequest(view::turntable_word::kPhaseEngineSetup, 0));
  CHECK(!host::turntableViewFacts(none, look, scene, shapes, 9, facts, floor));
  CHECK(host::turntableViewFacts(frame, look, scene, {}, 9, facts, floor) && facts.carCount == 0);   // the engine needs no car
  view::MenuCallFrame carOnly;
  carOnly.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 0));
  CHECK(!host::turntableViewFacts(carOnly, look, scene, {}, 9, facts, floor));   // the car does
  // O1, the dissolve: at frame 90 shot 0 (the first, its camera at -50..) fades over shot 2 (the second): `facts` is the second shot's, `over` the first's with alpha (90 - 30) * 0x80 / 90 over 0x80; outside a dissolve
  // (frame 30) there is no over alpha; without `overFacts` the picture is the second shot alone; both pictures carry the picture's cut generation (the first has a frame history of its own).
  auto over = std::make_unique<view::ViewFacts>();
  view::MenuCallFrame dissolveFrame;
  dissolveFrame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 90));
  const auto shot90 = host::turntableCarShot(scene.carPath, 90);
  CHECK(shot90 && shot90->next);
  const host::TurntablePicture dissolve = host::turntableViewFacts(dissolveFrame, look, scene, shapes, 7, facts, floor, over.get());
  CHECK(dissolve.posed && dissolve.overAlpha && std::fabs(*dissolve.overAlpha - static_cast<float>((90 - 30) * 0x80 / 90) / 128.0f) < 1e-6f);
  CHECK(over->carCount == 1 && over->cars[0].visible);
  // The cuts follow the shot: the second shot (shot 2) and the first (shot 0) each carry the set's generation with their own shot, in the camera, the scene and the car; a shot that goes on keeps its value.
  CHECK(facts.camera.cut == 7 * 128 + 2 && facts.sceneCut == 7 * 128 + 2 && facts.cars[0].cut == 7 * 128 + 2);
  CHECK(over->camera.cut == 7 * 128 + 0 && over->sceneCut == 7 * 128 + 0 && over->cars[0].cut == 7 * 128 + 0);
  view::ViewFacts later;
  dissolveFrame.scenes.clear();
  dissolveFrame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 100));   // frame 100: shot 2 is still the second shot
  CHECK(host::turntableViewFacts(dissolveFrame, look, scene, shapes, 7, later, floor) && later.camera.cut == facts.camera.cut);
  dissolveFrame.scenes.clear();
  dissolveFrame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 90));
  // `facts` is the second shot (shot 2: place 0, the camera of its key) and `over` the first (shot 0: the car at (1, -7, 9) under the camera turned a quarter about y).
  view::ViewFacts firstAlone;
  frame.scenes.clear();
  frame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 30));   // frame 30: shot 0 alone
  CHECK(host::turntableViewFacts(frame, look, scene, shapes, 7, firstAlone, floor));
  CHECK(over->cars[0].pose.row[3].x == firstAlone.cars[0].pose.row[3].x && over->cars[0].pose.row[3].y == firstAlone.cars[0].pose.row[3].y);   // the first shot's car stands where shot 0 puts it
  CHECK(facts.cars[0].pose.row[3].y != over->cars[0].pose.row[3].y);                                                                               // the second shot's does not
  view::ViewFacts alone;
  CHECK(host::turntableViewFacts(dissolveFrame, look, scene, shapes, 7, alone, floor));   // no `overFacts`: the second shot, as the game's camera block holds it
  CHECK(alone.camera.pose.row[3].z == facts.camera.pose.row[3].z && alone.cars[0].pose.row[3].z == facts.cars[0].pose.row[3].z);
  const host::TurntablePicture outside = host::turntableViewFacts(frame, look, scene, shapes, 7, facts, floor, over.get());
  CHECK(outside.posed && !outside.overAlpha);
  // The overlap's last frame of a long overlap: the first shot's alpha has fallen to 0 (1 * 0x80 / 300): the second shot alone.
  host::MenuTurntableScene longScene{{}, engine, 3};
  longScene.carPath.shots = {shotOf(400, 100, -10.0f, -10.0f), shotOf(300, 300, -20.0f, -20.0f)};
  const auto last = host::turntableCarShot(longScene.carPath, 399);
  CHECK(last && last->next && last->alpha == 0);
  dissolveFrame.scenes.clear();
  dissolveFrame.scenes.push_back(turntableRequest(view::turntable_word::kPhaseCar, 399));
  const host::TurntablePicture faded = host::turntableViewFacts(dissolveFrame, look, longScene, shapes, 7, facts, floor, over.get());
  CHECK(faded.posed && !faded.overAlpha && !faded.overSweep);
  CHECK(dissolve.overSweep && !outside.overSweep);   // the dissolve's first shot carries its own sweep matrix
  CHECK(faded.sweep && dissolve.sweep && outside.sweep);   // every posed turntable picture has the sweep's matrix
  checkSweepMatrix();
  return g_failures == 0 ? 0 : 1;
}

float realAt(const std::vector<std::uint8_t>& block, std::size_t at) {
  float v;
  std::memcpy(&v, block.data() + at, sizeof v);
  return v;
}

std::int32_t intAt(const std::vector<std::uint8_t>& block, std::size_t at) {
  std::int32_t v;
  std::memcpy(&v, block.data() + at, sizeof v);
  return v;
}

// The angle `a` brought into (-pi, pi], as the game's `0x229770` does before it stores one.
float wrapped(float a) {
  constexpr float kPi = 3.14159265f;
  while (a > kPi) a -= 2.0f * kPi;
  while (a <= -kPi) a += 2.0f * kPi;
  return a;
}

bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance * (1.0f + std::fabs(b)); }

int oracleRun() {
  const char* disc = std::getenv("KAMATA_DISC_FOLDER");
  const char* traces = std::getenv("KAMATA_MENU_TRACES");
  const std::string tracePath = traces != nullptr ? std::string(traces) + "/pt4-w7-cam/menu.kmtr" : std::string();
  if (disc == nullptr || traces == nullptr || !std::filesystem::exists(tracePath)) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER and KAMATA_MENU_TRACES (the folder of the oracle run pt4-w7-cam)\n");
    return 77;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(disc));
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const assets::EntryNumbers& entries = game.value->release().entries;
  const auto carFile = game.value->archive().readUnpacked(entries.turntableCarPathFirst + 0);
  const auto engineFile = game.value->archive().readUnpacked(entries.turntableEnginePathFirst + 0);
  CHECK(carFile.ok() && engineFile.ok());
  if (!carFile.ok() || !engineFile.ok()) return 1;
  const auto carPath = assets::parseTurntablePath(carFile.value, true);
  const auto enginePath = assets::parseTurntablePath(engineFile.value, false);
  CHECK(carPath.ok() && enginePath.ok());
  if (!carPath.ok() || !enginePath.ok()) return 1;

  menutest::MenuTrace trace;
  std::string error;
  CHECK(trace.open(tracePath, error));
  const int menu = trace.blockIndex(0x1E30800), camera = trace.blockIndex(0x1DE0E10), object = trace.blockIndex(0x1DB2AB0);
  CHECK(menu >= 0 && camera >= 0 && object >= 0);
  if (menu < 0 || camera < 0 || object < 0) return 1;
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  CHECK(trace.readSpan(trace.firstTick(), trace.lastTick(), ticks, before, error));
  std::size_t carTicks = 0, engineTicks = 0, dissolveTicks = 0, mismatches = 0;
  std::int32_t firstDissolve = -1, lastDissolve = -1, lastAlpha = 0;
  std::int32_t lastCounter = before.hasEntry ? intAt(before.entry.blocks[static_cast<std::size_t>(menu)], 0x1C) : 0;
  for (const menutest::TraceTick& tick : ticks) {
    const auto& block = tick.blocks[static_cast<std::size_t>(menu)];
    const std::int32_t state = intAt(block, 4), flag = intAt(block, 8), counter = intAt(block, 0x1C);
    const bool drew = state == 6 && counter == lastCounter + 1;   // the driver draws the frame it counts (the voice load's ticks and the teardown do not count)
    lastCounter = counter;
    if (!drew || (flag != 1 && flag != 2)) continue;
    const std::int32_t drawn = counter - 1;
    host::TurntableKeyAt key;
    if (flag == 1) {
      const auto shot = host::turntableCarShot(carPath.value, drawn);
      CHECK(shot.has_value());
      if (!shot) continue;
      key = shot->next ? *shot->next : shot->key;   // during the dissolve the block holds the second draw's camera
      if (shot->next) {
        if (dissolveTicks == 0) firstDissolve = drawn;
        lastDissolve = drawn;
        lastAlpha = shot->alpha;
      }
      dissolveTicks += shot->next ? 1 : 0;
      ++carTicks;
    } else {
      const auto engineKey = host::turntableEngineKey(enginePath.value, drawn);
      CHECK(engineKey.has_value());
      if (!engineKey) continue;
      key = *engineKey;
      ++engineTicks;
    }
    const auto& cam = tick.blocks[static_cast<std::size_t>(camera)];
    const float pitch = key.vectors[1].x, yaw = key.vectors[1].y;
    // The eye: v0 turned about x by the pitch, then about y by the yaw (the facts' rule, `cameraOfKey`).
    const core::Vec4 eye = core::transform(core::rotateRows(core::rotationY(yaw), core::turnedAboutX(pitch)), core::Vec4{key.vectors[0].x, key.vectors[0].y, key.vectors[0].z, 0.0f});
    const host::MenuSceneLook look{};
    host::MenuCarShape shape;
    const host::MenuCarShape shapes[] = {shape};
    view::MenuCallFrame frame;
    frame.scenes.push_back(turntableRequest(static_cast<std::uint32_t>(flag), static_cast<std::uint32_t>(drawn)));
    view::ViewFacts facts;
    render::MenuFloorFrame floor;
    const host::MenuTurntableScene scene{carPath.value, enginePath.value, 0};
    bool same = near(realAt(cam, 0), wrapped(pitch), 1e-4f) && near(realAt(cam, 4), wrapped(yaw), 1e-4f) && near(eye.x, realAt(cam, 0x10), 1e-3f) && near(eye.y, realAt(cam, 0x14), 1e-3f) &&
                near(eye.z, realAt(cam, 0x18), 1e-3f);
    {   // the facts the painter draws carry the same camera (in a dissolve the second shot's, which the block holds)
      same = same && host::turntableViewFacts(frame, look, scene, shapes, 0, facts, floor) && near(facts.camera.pose.row[3].x, realAt(cam, 0x10), 1e-3f) &&
             near(facts.camera.pose.row[3].y, realAt(cam, 0x14), 1e-3f) && near(facts.camera.pose.row[3].z, realAt(cam, 0x18), 1e-3f);
    }
    if (flag == 1) {
      const auto& car = tick.blocks[static_cast<std::size_t>(object)];
      same = same && near(realAt(car, 0), key.vectors[2].x, 1e-3f) && near(realAt(car, 4), key.vectors[2].y, 1e-3f) && near(realAt(car, 8), key.vectors[2].z, 1e-3f) &&
             near(realAt(car, 0x24), wrapped(key.vectors[3].y), 1e-4f);
    }
    if (!same) {
      if (mismatches++ < 5) {
        std::printf("tick %u flag %d frame %d: block pitch %g yaw %g eye (%g %g %g); Kamata pitch %g yaw %g eye (%g %g %g), facts' eye (%g %g %g)\n", tick.counter, flag, drawn, realAt(cam, 0), realAt(cam, 4),
                    realAt(cam, 0x10), realAt(cam, 0x14), realAt(cam, 0x18), wrapped(pitch), wrapped(yaw), eye.x, eye.y, eye.z, facts.camera.pose.row[3].x, facts.camera.pose.row[3].y, facts.camera.pose.row[3].z);
      }
    }
  }
  std::printf("host_turntable_pose_oracle: %zu car ticks (%zu in a dissolve, frames %d to %d, the last alpha %d), %zu engine ticks, %zu differ\n", carTicks, dissolveTicks, firstDissolve, lastDissolve, lastAlpha, engineTicks,
              mismatches);
  CHECK(carTicks > 100 && engineTicks > 100 && mismatches == 0);
  return g_failures == 0 ? 0 : 1;
}

int framesRun() {
  const char* disc = std::getenv("KAMATA_DISC_FOLDER");
  if (disc == nullptr) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER\n");
    return 77;
  }
  auto game = assets::GameFiles::open(std::filesystem::path(disc));
  CHECK(game.ok());
  if (!game.ok()) return 1;
  const auto frames = host::readTurntableFrames(*game.value);
  CHECK(frames.ok());
  if (!frames.ok()) {
    std::printf("%s\n", frames.error.c_str());
    return 1;
  }
  CHECK(frames.value.car.size() == 21 && frames.value.engine.size() == 22);
  for (const std::int32_t f : frames.value.car) CHECK(f == 1200);
  for (const std::int32_t f : frames.value.engine) CHECK(f == 900);
  CHECK(frames.value.of(false, 20) == 1200 && frames.value.of(true, 21) == 900 && !frames.value.of(false, 21) && !frames.value.of(true, 22));
  std::printf("host_turntable_frames_disc: %zu car paths, %zu engine paths\n", frames.value.car.size(), frames.value.engine.size());
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[1]) == "--oracle") return oracleRun();
  if (argc > 1 && std::string(argv[1]) == "--frames") return framesRun();
  return unitRun();
}

// The cinematic's scene dropped and loaded again at run time (`live::CinematicStage`, docs/status/k8/memory.md P4), on the device with the debug layer: the city from the user's disc (skipped without it), a load
// gated by the test so that every order is deterministic. What it checks: a release takes the scene out; a load is put in place by the polls once its copies are all submitted, and the recorder's scene is then
// whole on the GPU; a release during a load drops it with no wait and frees it off this thread; a finish joins a load that nobody polled and puts it in place; the stage asks the loader once a load.
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>

#include "check.h"
#include "core/clock.h"
#include "host/cinematic_run.h"
#include "host/live/cinematic_pictures.h"
#include "host/live/cinematic_stage.h"
#include "render/targets/picture_upload.h"
#include "host/prepared_race.h"
#include "view/cinematic_frame.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

int g_failures = 0;

namespace {

using namespace kamata;

constexpr std::uint32_t kSize = 320;

// A gate the test opens: the loader waits at it before it reads the disc.
struct Gate {
  std::mutex lock;
  std::condition_variable opened;
  bool open = false;
  int calls = 0;
  void pass() {
    std::unique_lock<std::mutex> hold(lock);
    ++calls;
    opened.wait(hold, [this] { return open; });
  }
  void set(bool value) {
    {
      std::lock_guard<std::mutex> hold(lock);
      open = value;
    }
    opened.notify_all();
  }
};

void run(rhi::Device& device, const std::string& disc) {
  render::Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  auto first = host::loadCinematicScene(disc, settings, 4, std::nullopt);
  CHECK(first.ok());
  if (!first.ok()) return;
  const core::CounterClock clock;
  host::live::CinematicPictures pictures(device, first.value->frames().hudArt().sheets, kSize, kSize, clock, host::live::CinematicFraming::Game, host::CharacterSkinPolicy::Auto, render::deterministicAa());
  pictures.placeFirst(*first.value);
  Gate gate;
  gate.set(true);
  host::live::CinematicStage stage(device, pictures, std::move(first.value), [&]() { gate.pass(); return host::loadCinematicScene(disc, settings, 4, std::nullopt); }, /*holdLateLoad=*/true);
  CHECK(stage.inPlace() && pictures.hasScene() && stage.poll(false));

  // Released: out of the pictures and the stage (freed on a task), and not ready again until loaded.
  stage.release();
  CHECK(!stage.inPlace() && !pictures.hasScene() && !stage.poll(false));   // (a run that holds: not ready)

  // Loaded and polled (a tick each): in place once every copy is submitted, the recorder's scene whole once the GPU is done.
  stage.load();
  stage.load();   // a second call does nothing
  int polls = 0;
  while (!stage.poll(false) && polls < 20000) {
    ++polls;
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  CHECK(stage.inPlace() && pictures.hasScene() && gate.calls == 1);
  device.flush();
  CHECK(pictures.recorder().sceneReady());

  // Released during a load (the title's Start while the city loads): dropped with no wait; the loader, once let through, stops before staging and frees what it made; nothing is put in place.
  stage.release();
  gate.set(false);
  stage.load();
  while (gate.calls < 2) std::this_thread::sleep_for(std::chrono::milliseconds(1));   // the load is at the gate
  const auto releaseBegin = std::chrono::steady_clock::now();
  stage.release();
  CHECK(std::chrono::steady_clock::now() - releaseBegin < std::chrono::milliseconds(100));   // no wait for the load
  gate.set(true);
  for (int i = 0; i < 2000 && stage.freeing() != 0; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  CHECK(stage.freeing() == 0 && !stage.inPlace() && !pictures.hasScene());

  // A finish with no poll (a reproducible run's wait): it joins the load and puts the scene in place.
  stage.load();
  CHECK(stage.finish().ok() && stage.inPlace() && pictures.hasScene() && gate.calls == 3);
  device.flush();
  CHECK(pictures.recorder().sceneReady());
}

// The held wait's ticks (owner 2026-11-24: the cinematic's reload is on the critical path): once the CPU load is done, the copies of a scene take about 75 slice ticks while the screen animates (`poll(false)`) and a few
// once its last picture is only held (`poll(true)`). Printed, and checked to be fewer.
void heldWaitsAreShort(rhi::Device& device, const std::string& disc) {
  render::Settings settings;
  settings.renderWidth = 1280, settings.renderHeight = 800;   // the window's size: the copies are what the owner's window moves
  auto first = host::loadCinematicScene(disc, settings, 4, std::nullopt);
  CHECK(first.ok());
  if (!first.ok()) return;
  const core::CounterClock clock;
  host::live::CinematicPictures pictures(device, first.value->frames().hudArt().sheets, 1280, 800, clock, host::live::CinematicFraming::Game, host::CharacterSkinPolicy::Auto, render::deterministicAa());
  pictures.placeFirst(*first.value);
  std::atomic<int> loadsDone{0};
  host::live::CinematicStage stage(device, pictures, std::move(first.value), [&]() {
    auto scene = host::loadCinematicScene(disc, settings, 4, std::nullopt);
    ++loadsDone;
    return scene;
  }, /*holdLateLoad=*/true);
  int ticks[2] = {0, 0};
  for (const bool held : {false, true}) {
    stage.release();
    const int before = loadsDone.load();
    stage.load();
    // Wait for the CPU load itself, not a fixed time (a fixed 6 s failed under ASan with the whole suite running): what is left is the copies.
    for (int i = 0; i < 1200 && loadsDone.load() == before; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(100));
    CHECK(loadsDone.load() > before);
    std::this_thread::sleep_for(std::chrono::milliseconds(500));   // the load task hands its result over after the loader returns
    while (!stage.poll(held) && ticks[held ? 1 : 0] < 1000) ++ticks[held ? 1 : 0];
    CHECK(stage.inPlace() && pictures.hasScene());
    device.flush();
  }
  std::printf("held ticks after the CPU load: %d sliced (the screen animates), %d held (the picture is held)\n", ticks[0] + 1, ticks[1] + 1);
  CHECK(ticks[1] < ticks[0]);
}

// The first scene through the stage (the window's path: the pictures made with no scene, the stage with none in place, the first city loaded behind the logo): nothing is drawn or in place before it; the first
// `replaceScene` makes the cards' pass and puts the scene's HUD sheets in place; a card is then drawn.
void firstSceneComesThroughTheStage(rhi::Device& device, const std::string& disc) {
  render::Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  auto probe = host::loadCinematicScene(disc, settings, 4, std::nullopt);   // stands for any HUD art the pictures are made with
  CHECK(probe.ok());
  if (!probe.ok()) return;
  const core::CounterClock clock;
  host::live::CinematicPictures pictures(device, probe.value->frames().hudArt().sheets, kSize, kSize, clock, host::live::CinematicFraming::Game, host::CharacterSkinPolicy::Auto, render::deterministicAa());
  host::live::CinematicStage stage(device, pictures, nullptr, [&]() { return host::loadCinematicScene(disc, settings, 4, std::nullopt); }, /*holdLateLoad=*/true);
  CHECK(!stage.inPlace() && !pictures.hasScene() && !stage.poll(false));

  view::CinematicFrame card;
  card.shotKind = view::CinematicShot::Card;
  view::CinematicCardPrimitive quad;
  quad.shape = view::CinematicCardShape::Sprite;
  quad.vertices.resize(2);
  quad.vertices[0].x = 40.0f, quad.vertices[0].y = 30.0f;
  quad.vertices[1].x = 280.0f, quad.vertices[1].y = 200.0f;
  quad.vertices[1].colour = {255, 0, 0, 128};
  card.cardPrimitives.push_back(quad);
  rhi::TextureDesc desc;
  desc.fmt = rhi::Format::RGBA8Unorm;
  desc.w = desc.h = kSize;
  desc.usage = rhi::UseRenderTarget | rhi::UseShaderRead;
  desc.name = "cinematic stage test output";
  const auto output = device.createTexture(desc);
  CHECK(!pictures.draw(card, *output, rhi::UseCopySrc).ok());   // no cards' pass before the first scene

  stage.load();
  CHECK(stage.finish().ok() && stage.inPlace() && pictures.hasScene());   // a reproducible run's join, as the logo's last tick does
  device.flush();
  CHECK(pictures.recorder().sceneReady());
  CHECK(pictures.draw(card, *output, rhi::UseCopySrc).ok());   // the first replace made the cards' pass
  device.flush();
}

// The swap in steps (owner 2026-11-27: the logo glitched for 16 pictures while the city's whole hand-over, 60 ms, ran in one tick). Once the copies are all submitted the first scene is put in place by a step a
// poll (its sheets, its cards, the swap, the check of the character's skinning a frame a step): the scene is not in place, and `poll` not ready, until the last; a picture that is only held does all the steps in one
// poll; a `finish` in the middle does the steps left. A later scene (the cards and the verdict kept) has fewer.
void handoverIsSpreadOverPolls(rhi::Device& device, const std::string& disc) {
  render::Settings settings;
  settings.renderWidth = settings.renderHeight = kSize;
  auto probe = host::loadCinematicScene(disc, settings, 4, std::nullopt);   // stands for any HUD art the pictures are made with
  CHECK(probe.ok());
  if (!probe.ok()) return;
  const core::CounterClock clock;
  host::live::CinematicPictures pictures(device, probe.value->frames().hudArt().sheets, kSize, kSize, clock, host::live::CinematicFraming::Game, host::CharacterSkinPolicy::Auto, render::deterministicAa());
  host::live::CinematicStage stage(device, pictures, nullptr, [&]() { return host::loadCinematicScene(disc, settings, 4, std::nullopt); }, /*holdLateLoad=*/true);
  const auto toHandover = [&](bool held) {   // the polls until the copies are submitted and the steps begin
    for (int polls = 0; !stage.handingOver() && !stage.inPlace() && polls < 20000; ++polls) {
      stage.poll(held);
      std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
  };

  // The first scene, a tick of the animated screen at a time.
  stage.load();
  toHandover(false);
  CHECK(stage.handingOver() && !stage.inPlace() && !pictures.hasScene() && pictures.replacing());   // (begun: the first step is the next poll's)
  int steps = 0;
  bool swappedBeforeReady = false;
  bool ready = stage.poll(false);   // (the first step; `replacing` while there are steps left)
  while (!ready && steps < 100) {
    swappedBeforeReady = swappedBeforeReady || pictures.hasScene();
    ++steps;
    ready = stage.poll(false);
  }
  CHECK(ready && stage.inPlace() && pictures.hasScene() && !stage.handingOver() && !pictures.replacing());
  CHECK(steps >= 6 && swappedBeforeReady);   // sheets, cards, swap, then the check's five frames: the scene was on the recorder several polls before it was ready
  device.flush();
  CHECK(pictures.recorder().sceneReady());

  // A later scene, the picture only held: every step in one poll.
  stage.release();
  CHECK(!stage.inPlace() && !pictures.hasScene() && !pictures.replacing());
  stage.load();
  toHandover(true);
  CHECK(stage.handingOver() || stage.inPlace());
  if (!stage.inPlace()) CHECK(stage.poll(true) && stage.inPlace() && pictures.hasScene());
  device.flush();

  // A finish in the middle of the steps does the ones left; a release in the middle drops the handover with the scene.
  stage.release();
  stage.load();
  toHandover(false);
  CHECK(stage.handingOver());
  CHECK(!stage.poll(false) || stage.inPlace());   // (one step)
  CHECK(stage.finish().ok() && stage.inPlace() && pictures.hasScene() && !pictures.replacing());
  device.flush();
  stage.release();
  stage.load();
  toHandover(false);
  CHECK(stage.handingOver());
  stage.release();   // the steps stop; the scene it named is freed
  CHECK(!stage.handingOver() && !pictures.replacing() && !stage.inPlace() && !pictures.hasScene());
  device.flush();
}

// The pictures prepared on another thread and submitted here (`preparePictures`): the textures are the ones `uploadPictures` makes, and a set dropped before its submit retires what it made at once, on any thread.
void preparedPicturesSubmitLater(rhi::Device& device) {
  std::vector<std::uint8_t> texels(8 * 4 * 4);
  for (std::size_t i = 0; i < texels.size(); ++i) texels[i] = static_cast<std::uint8_t>(i * 7);
  render::PictureView view;
  view.width = 8;
  view.height = 4;
  view.rgba = texels;
  const render::PictureView views[2] = {view, view};
  render::PreparedPictures prepared;
  std::thread([&] { prepared = render::preparePictures(device, views, "prepared test"); }).join();
  CHECK(prepared.size() == 2 && !prepared.empty());
  const auto textures = prepared.submit(/*wait=*/false);
  CHECK(textures.size() == 2 && prepared.empty() && textures[0]->width() == 8 && textures[1]->height() == 4);
  device.flush();
  render::PreparedPictures dropped;
  std::thread([&] { dropped = render::preparePictures(device, views, "dropped test"); }).join();
  std::thread([&] { render::PreparedPictures gone = std::move(dropped); }).join();   // dropped on another thread, never submitted
  device.flush();
  CHECK(render::uploadPictures(device, views, "upload test").size() == 2);
}

}  // namespace

int main() {
  host::RaceOptions options;
  const std::string disc = host::discPath(options);
  if (disc.empty()) {
    std::printf("no disc: skipped\n");
    return 77;
  }
  rhi::DeviceOptions deviceOptions;
  deviceOptions.debug = true;
  std::unique_ptr<rhi::Device> device;
  try {
    device = rhi::Device::create(rhi::builtBackend(), deviceOptions);
  } catch (const rhi::Error& e) {
    std::printf("no device: %s\n", e.what());
    return e.code == rhi::kUnsupportedAdapter ? 77 : 1;
  }
  try {
    run(*device, disc);
    heldWaitsAreShort(*device, disc);
    firstSceneComesThroughTheStage(*device, disc);
    handoverIsSpreadOverPolls(*device, disc);
    preparedPicturesSubmitLater(*device);
    device->flush();
  } catch (const rhi::Error& e) {
    std::printf("ERROR: %s\n", e.what());
    return 1;
  }
  std::printf("host_cinematic_stage: %s on %s\n", g_failures == 0 ? "passed" : "FAILED", device->adapterName().c_str());
  return g_failures == 0 ? 0 : 1;
}

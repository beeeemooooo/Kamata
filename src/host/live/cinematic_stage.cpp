#include "host/live/cinematic_stage.h"

#include <exception>
#include <string>
#include <utility>

#include "host/cinematic_run.h"

namespace kamata::host::live {

CinematicStage::CinematicStage(rhi::Device& device, CinematicPictures& pictures, std::unique_ptr<CinematicScene> first, Loader loader, bool holdLateLoad)
    : device_(device), pictures_(pictures), current_(std::move(first)), loader_(std::move(loader)), holdLateLoad_(holdLateLoad) {}

CinematicStage::~CinematicStage() {
  if (handingOver_) pictures_.abortReplace();   // (the pictures outlive the stage and must not keep what it frees)
}

void CinematicStage::load() {
  if (current_ || load_.pending() || loaded_) return;
  // The copy ring of the scene before is used again once the GPU is past it (its free in the driver, 16 ms, is then never paid while the stage lives).
  std::shared_ptr<rhi::Buffer> ring = ring_ && device_.completed() >= ring_.fence() ? ring_.takeBuffer() : nullptr;
  load_.launch([device = &device_, loader = loader_, hints = pictures_.prepHints(), ring = std::move(ring)](const std::atomic<bool>& dropped) -> core::Outcome<Loaded> {
    using Result = core::Outcome<Loaded>;
    try {
      auto scene = loader();
      if (!scene.ok()) return Result::failure(scene.error);
      if (dropped.load()) return Result::failure("dropped");   // dropped while it ran: freed here, nothing staged
      Loaded loaded;
      loaded.scene = std::move(scene.value);
      loaded.staged = std::make_unique<render::StagedScene>(*device, loaded.scene->frames().scene(), render::kTextureRingBytes, /*keepRing=*/true, ring);   // (its copies read the city's texels slice by slice: released once in place)
      if (dropped.load()) return Result::failure("dropped");   // (the staged scene goes to the retire queue)
      loaded.prep = CinematicPictures::prepare(*device, *loaded.scene, hints);   // what the swap needs and costs (the cards' pictures, the skin pass): made here, not on the drawing thread
      if (dropped.load()) return Result::failure("dropped");   // (what was prepared retires itself)
      return Result::success(std::move(loaded));
    } catch (const std::exception& e) {
      return Result::failure(std::string("the cinematic: ") + e.what());
    }
  });
}

void CinematicStage::release() {
  load_.abandon();
  // (the copy ring of the scene put in place is kept: its free in the driver, ~16 ms, would land in a picture of the logo or the demo's move; the next load uses it again and the stage's end frees it)
  if (handingOver_) {
    pictures_.abortReplace();   // before the scene it names is freed
    handingOver_ = false;
  }
  if (loaded_) {
    load_.freeLater(std::move(*loaded_));   // the city and its staged scene (1.2 GB): not freed on the drawing thread
    loaded_.reset();
  }
  if (!current_) return;
  pictures_.dropScene();
  load_.freeLater(std::move(current_));
}

void CinematicStage::takeFinishedLoad() {
  if (!loaded_ && load_.ready()) loaded_ = load_.take();
}

// A tick of the logo or of the wait. The copies go a slice a tick (all the ring takes when the picture is only held); once they are all submitted, the scene is put in place a step a tick (`stepReplace`: each under
// about 2 ms, where the whole was 60 and dropped 16 pictures behind the logo) or, when the picture is only held, all at once.
bool CinematicStage::poll(bool held) {
  if (current_) return true;
  takeFinishedLoad();
  if (!loaded_) return !holdLateLoad_;
  if (!loaded_->ok()) return true;   // `finish` says why
  try {
    Loaded& loaded = loaded_->value;
    if (!handingOver_) {
      render::StagedScene& staged = *loaded.staged;
      if (held) pictures_.recorder().uploadRest(staged, kHeldWaits);
      else pictures_.recorder().uploadSlice(staged, kSliceBytes);
      if (staged.copiesSubmitted()) {
        pictures_.beginReplace(*loaded.scene, staged, std::move(loaded.prep));
        handingOver_ = true;
      }
    } else {
      bool done = pictures_.stepReplace();
      while (held && !done) done = pictures_.stepReplace();
      if (done) placed();
    }
  } catch (const std::exception& e) {
    pictures_.abortReplace();
    handingOver_ = false;
    if (loaded_) load_.freeLater(std::move(*loaded_));
    loaded_ = core::Outcome<Loaded>::failure(e.what());
  }
  return current_ != nullptr || !holdLateLoad_ || (loaded_ && !loaded_->ok());
}

// The scene is in place: its texels (1.2 GB, 9 ms to free) go to a task of their own, its copy ring is kept (see `retireRing`).
void CinematicStage::placed() {
  Loaded loaded = std::move(loaded_->value);
  loaded_.reset();
  handingOver_ = false;
  current_ = std::move(loaded.scene);   // (first: whatever throws below, the recorder's scene stays alive)
  load_.freeLater(current_->frames().takeTexels());   // every copy is submitted: the texels are not read any more
  ring_ = loaded.staged->takeRing();   // kept until `release` (or the next scene's)
  // (the staged scene, spent, is destroyed here: nothing of it is left to free)
}

core::Status CinematicStage::place() {
  try {
    Loaded& loaded = loaded_->value;
    if (!handingOver_) {
      pictures_.beginReplace(*loaded.scene, *loaded.staged, std::move(loaded.prep));   // (the copies left, if any, are submitted by the swap step, waiting for the ring's room)
      handingOver_ = true;
    }
    while (!pictures_.stepReplace()) {}
  } catch (const std::exception& e) {
    pictures_.abortReplace();
    handingOver_ = false;
    load_.freeLater(std::move(*loaded_));
    loaded_.reset();
    return core::failed(std::string("the cinematic's scene on the GPU: ") + e.what());
  }
  placed();
  return core::done();
}

core::Status CinematicStage::finish() {
  if (current_) return core::done();
  if (!loaded_ && !load_.pending()) load();   // never asked for (a flow that reaches the cinematic another way): loaded now
  if (!loaded_) loaded_ = load_.take();       // a reproducible run joins the load here
  if (!loaded_->ok()) {
    const std::string error = loaded_->error;
    loaded_.reset();
    return core::failed(error);
  }
  return place();
}

core::Outcome<CinematicLive> startCinematic(rhi::Device& device, const std::string& disc, std::span<const assets::HudSheet> sheets, const render::Settings& settings, unsigned threads, std::uint32_t width, std::uint32_t height,
                                            const core::Clock& clock, bool holdLateLoad, CharacterSkinPolicy characterSkinPolicy, render::AntiAliasing antiAliasing, render::TextureEncoder* textureEncoder) {
  using Result = core::Outcome<CinematicLive>;
  auto plan = loadCinematicPlan(disc);
  if (!plan.ok()) return Result::failure(plan.error);
  CinematicLive live;
  live.plan = std::move(plan.value);
  live.pictures = std::make_unique<CinematicPictures>(device, sheets, width, height, clock, CinematicFraming::FillOutput, characterSkinPolicy, antiAliasing);   // the band fills a wide window (playtest 1.2)
  const TextureCompressionLoad compression{device.supports(rhi::Format::BC7, rhi::FormatSample), textureEncoder};
  CinematicStage::Loader loader = [disc, settings, threads, compression]() { return loadCinematicScene(disc, settings, threads, compression); };
  live.stage = std::make_unique<CinematicStage>(device, *live.pictures, nullptr, std::move(loader), holdLateLoad);
  live.stage->load();
  return Result::success(std::move(live));
}

}  // namespace kamata::host::live

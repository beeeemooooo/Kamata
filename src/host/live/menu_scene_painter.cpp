#include "host/live/menu_scene_painter.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <exception>
#include <span>
#include <string>
#include <utility>

#include "assets/game_files.h"
#include "host/menu_layers.h"
#include "render/frontend/layer2d.h"
#include "render/menu/menu_layer.h"

namespace kamata::host::live {

namespace {

constexpr unsigned kFrameSlots = 2;   // the recorders' frames in flight (`render::FrameRecorder`'s default)

bool sameCars(const MenuCarPlan& a, const MenuCarPlan& b) { return menuSameCars(a, b); }
bool covers(const MenuCarPlan& have, const MenuCarPlan& want) { return menuPlanCovers(have, want); }

}  // namespace

core::Outcome<std::unique_ptr<MenuScenePainter>> MenuScenePainter::make(rhi::Device& device, MenuData& data, render::MenuRecorder& twoD, const core::Clock& clock, unsigned threads, render::AntiAliasing aa, bool waitForSets, std::uint32_t warmWidth,
                                                                       std::uint32_t warmHeight) {
  using Result = core::Outcome<std::unique_ptr<MenuScenePainter>>;
  auto look = readMenuSceneLook(data.image, data.game->release().menu.scene);
  if (!look.ok()) return Result::failure(look.error);
  std::unique_ptr<MenuScenePainter> painter(new MenuScenePainter(device, data, twoD, clock, threads, look.value, waitForSets, aa));
  if (warmWidth > 0 && warmHeight > 0) painter->recorder_ = painter->newRecorder(warmWidth, warmHeight);   // the pipelines and targets of the scene's pictures, made before the first picture: a first 3D picture that made them would take 25 ms
  return Result::success(std::move(painter));
}

std::unique_ptr<render::FrameRecorder> MenuScenePainter::newRecorder(std::uint32_t width, std::uint32_t height) {
  render::Settings settings;
  settings.renderWidth = width;
  settings.renderHeight = height;
  auto empty = makeEmptyMenuFrames(settings);   // the recorder first holds a scene of nothing (cheap to make), so that a set's scene is staged by the worker and swapped in, never uploaded on the drawing thread
  if (!empty.ok()) return nullptr;
  try {
    auto recorder = std::make_unique<render::FrameRecorder>(device_, empty.value->scene(), empty.value->hudArt().sheets, width, height, clock_, aa_, kFrameSlots, targets_);
    adopt(*recorder);
    return recorder;
  } catch (const std::exception& e) {
    std::fprintf(stderr, "menus: the 3D scene's recorder could not be made: %s\n", e.what());
    return nullptr;
  }
}

MenuScenePainter::MenuScenePainter(rhi::Device& device, MenuData& data, render::MenuRecorder& twoD, const core::Clock& clock, unsigned threads, MenuSceneLook look, bool waitForSets, render::AntiAliasing aa)
    : device_(device), data_(data), twoD_(twoD), clock_(clock), threads_(threads), look_(look), waitForSets_(waitForSets), aa_(aa), facts_(std::make_unique<view::ViewFacts>()), overFacts_(std::make_unique<view::ViewFacts>()), dissolve_(device) {
  for (std::atomic<std::int32_t>& model : readyModels_) model.store(kSlotWaiting, std::memory_order_relaxed);
}

void MenuScenePainter::setSceneParts(unsigned parts, std::uint32_t minWeight) {
  sceneParts_ = parts;
  minPartWeight_ = minWeight;
  for (render::FrameRecorder* recorder : {recorder_.get(), pendingRecorder_.get()})
    if (recorder != nullptr) adopt(*recorder);
  if (parked_ && parked_->recorder) adopt(*parked_->recorder);
}

void MenuScenePainter::shareTargets(std::shared_ptr<render::FrameTargetPool> pool) {
  targets_ = std::move(pool);
  for (render::FrameRecorder* recorder : {recorder_.get(), pendingRecorder_.get()})
    if (recorder != nullptr) adopt(*recorder);
  if (parked_ && parked_->recorder) adopt(*parked_->recorder);
}

MenuCarGate::State MenuScenePainter::carState(std::uint32_t slot, std::uint32_t model) const {
  if (slot >= readyModels_.size()) return State::Unavailable;
  const std::int32_t held = readyModels_[slot].load(std::memory_order_acquire);
  if (held == kSlotUnavailable) return State::Unavailable;
  return held == static_cast<std::int32_t>(model) ? State::Ready : State::Waiting;
}

MenuCarGate::State MenuScenePainter::planState() const { return static_cast<State>(planState_.load(std::memory_order_acquire)); }

void MenuScenePainter::publishReady(const std::optional<MenuCarPlan>& plan) {
  const bool failed = failedPlan_ && plan && sameCars(*failedPlan_, *plan);   // the latest plan's build or swap failed: it is not tried again
  const bool drawable = set_ && recorder_ && recorder_->sceneReady() && !building_ && !ready_ && plan && sameCars(set_->plan(), *plan);
  State whole = State::Waiting;   // the whole plan, its engines too (playtest 2.3)
  if (failed) whole = State::Unavailable;
  else if (drawable && plan && covers(set_->plan(), *plan)) whole = State::Ready;
  planState_.store(static_cast<std::uint8_t>(whole), std::memory_order_release);
  const std::span<const MenuCarShape> shapes = set_ ? set_->shapes() : std::span<const MenuCarShape>{};
  for (std::size_t slot = 0; slot < readyModels_.size(); ++slot) {
    std::int32_t value = kSlotWaiting;
    if (failed) value = kSlotUnavailable;
    else if (drawable) value = slot < shapes.size() ? static_cast<std::int32_t>(shapes[slot].model) : kSlotUnavailable;   // past the set's cars (a plan holds six: D1857)
    readyModels_[slot].store(value, std::memory_order_release);
  }
}

MenuScenePainter::~MenuScenePainter() {
  if (building_) building_->result.wait();   // the worker reads the data and the device: it ends before they can
}

void MenuScenePainter::startBuild(const MenuCarPlan& plan, std::uint32_t width, std::uint32_t height) {
  render::Settings settings;
  settings.renderWidth = width;
  settings.renderHeight = height;
  settings.textureFiltering = textureFiltering_;
  settings.textureCompression = textureCompression_;
  const TextureCompressionLoad compression{device_.supports(rhi::Format::BC7, rhi::FormatSample), textureEncoder_};
  if (!recorder_) recorder_ = newRecorder(width, height);   // (a painter made without a size makes it here, on the first list picture)
  // K8 U5: the garage demo's turntable over a list's set: its scene goes to a recorder of its own, made now (about 25 ms, while the demo's NOW LOADING shows), so that its copies are sliced while the list's
  // recorder still draws and the list's set and recorder can be kept whole at the install (`Parked`).
  const bool park = recorder_ != nullptr && menuParksSet(plan, set_ ? std::optional<MenuCarPlan>(set_->plan()) : std::nullopt);
  if (park && !pendingRecorder_) pendingRecorder_ = newRecorder(width, height);
  const bool stage = recorder_ != nullptr;   // a recorder in place takes the scene staged away from the frames; without one the set's own scene makes it (the first set, when the empty one failed)
  auto work = [device = &device_, data = &data_, plan, settings, threads = threads_, stage, compression]() -> core::Outcome<Built> {
    using Result = core::Outcome<Built>;
    try {
      auto game = assets::GameFiles::open(data->disc);   // a game is not shared between threads
      if (!game.ok()) return Result::failure("the game for the cars: " + game.error);
      auto made = MenuCarSet::make(*game.value, data->image, data->art.colours.words, plan, settings, threads, compression);
      if (!made.ok()) return Result::failure(made.error);
      Built built;
      built.set = std::move(made.value);
      if (stage) {
        built.staged = std::make_unique<render::StagedScene>(*device, built.set->frames().scene());   // (its copies read the set's texels slice by slice: released once it is in place)
      }
      return Result::success(std::move(built));
    } catch (const std::exception& e) {
      return Result::failure(e.what());
    } catch (...) {
      return Result::failure("an unknown failure");
    }
  };
  building_.emplace(Building{plan, std::async(std::launch::async, std::move(work)), park && pendingRecorder_ != nullptr});
  ++buildsStarted_;
}

core::Status MenuScenePainter::finishBuild(bool wait) {
  if (!building_) return core::done();
  if (!wait && building_->result.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return core::done();
  Building done = std::move(*building_);
  building_.reset();
  auto built = done.result.get();
  if (!built.ok()) {
    std::fprintf(stderr, "menus: the 3D scene's cars could not be made: %s\n", built.error.c_str());
    failedPlan_ = done.plan;
    return done.park ? releaseRecorder(std::move(pendingRecorder_), device_.mark()) : core::done();
  }
  ready_.emplace(Ready{std::move(done.plan), std::move(built.value), done.park && pendingRecorder_ != nullptr});
  return core::done();
}

core::Status MenuScenePainter::installReady(bool allAtOnce, std::uint32_t width, std::uint32_t height) {
  if (!ready_) return core::done();
  // A parking set is staged into `pendingRecorder_`; every other set into the recorder in place (as the race's swap does).
  std::unique_ptr<render::FrameRecorder>& target = ready_->park ? pendingRecorder_ : recorder_;
  try {
    const bool staged = ready_->built.staged != nullptr;   // (the worker staged the scene when a recorder was in place)
    if (!allAtOnce && staged && target && !ready_->built.staged->copiesSubmitted()) {   // the scene's copies go to the GPU a slice a picture while the old scene is still the one drawn
      target->uploadSlice(*ready_->built.staged, kSliceBytes);
      if (!ready_->built.staged->copiesSubmitted()) return core::done();   // (the picture of the last slice puts the set in place, with nothing left to copy)
    }
    if (staged && target) {
      target->replaceScene(*ready_->built.staged);
      ready_->built.set->frames().releaseTexels();   // every copy is submitted: the texels are not read any more (docs/status/k8/memory.md)
    } else {
      target = std::make_unique<render::FrameRecorder>(device_, ready_->built.set->frames().scene(), ready_->built.set->frames().hudArt().sheets, width, height, clock_, aa_, kFrameSlots, targets_);
      adopt(*target);
      ready_->built.set->frames().releaseTexels();   // the recorder has uploaded them
    }
  } catch (const std::exception& e) {
    std::fprintf(stderr, "menus: the 3D scene's cars could not be put on the GPU: %s\n", e.what());
    failedPlan_ = ready_->plan;
    const bool park = ready_->park;
    ready_.reset();
    return park ? releaseRecorder(std::move(pendingRecorder_), device_.mark()) : core::done();
  }
  core::Status status = dropParked();   // a set put in place drops the kept one (the parking set keeps the list's below)
  if (ready_->park) {
    if (set_ && recorder_ && !set_->plan().turntable) {   // the list's set still in place: kept whole, the turntable's drawn by its own recorder
      parked_.emplace(Parked{std::move(set_), std::move(recorder_), device_.mark()});
      recorder_ = std::move(pendingRecorder_);
    } else {   // (nothing of a list's to keep any more: the pending recorder takes the place of the one in place)
      std::unique_ptr<render::FrameRecorder> old = std::move(recorder_);
      recorder_ = std::move(pendingRecorder_);
      const core::Status released = releaseRecorder(std::move(old), device_.mark());
      if (status.ok()) status = released;
    }
  }
  retire(std::move(set_));
  set_ = std::move(ready_->built.set);
  ready_.reset();
  set_->frames().setRenderSize(recorder_->width(), recorder_->height());   // (the builder was made for the first plan's size; `draw` checks the output's size again before the set draws)
  ++generation_;   // the new set is a cut of the whole picture
  return status;
}

void MenuScenePainter::retire(std::unique_ptr<MenuCarSet> set, std::unique_ptr<render::FrameRecorder> recorder) {
  if (!set && !recorder) return;
  // A set's pictures and meshes are hundreds of megabytes of memory, and a recorder's release (its targets, pipelines and buffers) about 25 ms: both freed on a thread of their own, the recorder first (it may
  // draw the set's own scene). A recorder comes here only latched by `FrameRecorder::noteGpuDone` (`releaseRecorder`, `dropParked`), which waited past all its lists: its destruction makes no device call,
  // so it may go off the drawing thread [read: render/execute/executor.cpp, render/frame/frame_recorder.cpp; the rhi's descriptor pools lock their frees]. Each free has its own task, so a second one does
  // not wait for the first.
  std::erase_if(freeing_, [](const std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
  struct Old {
    std::unique_ptr<render::FrameRecorder> recorder;
    std::unique_ptr<MenuCarSet> set;
  };
  const auto old = std::make_shared<Old>(Old{std::move(recorder), std::move(set)});
  const auto free = [old]() {
    old->recorder.reset();
    old->set.reset();
  };
  try {
    freeing_.push_back(std::async(std::launch::async, free));
  } catch (...) {   // no thread to be had: freed here, as before
    free();
  }
}

core::Status MenuScenePainter::waitPast(std::uint64_t fence) {
  // The GPU must be done with a recorder's lists before its targets and scene go. Its last list is long past for a parked recorder (it stopped drawing when the demo began or ended): no wait then. Otherwise
  // the wait of `FlushOnExit` (device_support.cpp), whose throw on a lost device becomes the failure here.
  try {
    if (device_.completed() < fence) device_.wait(fence);
  } catch (const std::exception& e) {
    return core::failed(std::string("the menus' 3D scene: the wait for a recorder's last pictures failed: ") + e.what());
  }
  return core::done();
}

core::Status MenuScenePainter::releaseRecorder(std::unique_ptr<render::FrameRecorder> recorder, std::uint64_t fence) {
  if (!recorder) return core::done();
  const core::Status waited = waitPast(fence);
  const core::Status noted = recorder->noteGpuDone();   // waits for whatever is left of its own lists and latches it
  retire(nullptr, std::move(recorder));
  return waited.ok() ? noted : waited;
}

core::Status MenuScenePainter::dropParked() {
  if (!parked_) return core::done();
  Parked kept = std::move(*parked_);
  parked_.reset();
  core::Status status = waitPast(kept.fence);
  if (kept.recorder) {
    const core::Status noted = kept.recorder->noteGpuDone();   // waits for whatever is left of its own lists (nothing, past the fence above) and latches it
    if (status.ok()) status = noted;
  }
  retire(std::move(kept.set), std::move(kept.recorder));   // both on a thread of their own, the recorder first
  return status;
}

core::Status MenuScenePainter::dropSets() {
  core::Status status = dropParked();
  if (building_) {   // a worker still building: its result is freed by a task of its own when it is done (a staged scene freed off the drawing thread gives its GPU objects to the device's retire queue)
    auto abandoned = std::make_shared<std::future<core::Outcome<Built>>>(std::move(building_->result));
    building_.reset();
    std::erase_if(freeing_, [](const std::future<void>& f) { return f.wait_for(std::chrono::seconds(0)) == std::future_status::ready; });
    try {
      freeing_.push_back(std::async(std::launch::async, [abandoned]() { abandoned->get(); }));
    } catch (...) {   // no thread to be had: waited for here
      abandoned->get();
    }
  }
  if (ready_) {   // a set on its way: its staged scene goes to the device's retire queue (some of its slices may still be copying), the set to a freeing task
    retire(std::move(ready_->built.set));
    ready_.reset();
  }
  if (pendingRecorder_) {   // the recorder a parking set was being staged into
    const core::Status released = releaseRecorder(std::move(pendingRecorder_), device_.mark());
    if (status.ok()) status = released;
  }
  if (set_) {
    if (recorder_) recorder_->dropScene();   // (the executor's scene of nothing in its place; the old scene's GPU objects retire past their lists)
    retire(std::move(set_));
    ++generation_;   // the next set is a cut
  }
  failedPlan_.reset();   // a build tried again after the race is a new load
  publishReady(std::nullopt);   // the gate answers Waiting until a set is in place again
  return status;
}

core::Status MenuScenePainter::applyParked(const std::optional<MenuCarPlan>& plan) {
  if (!parked_ || !plan) return core::done();   // a tick with no plan changes nothing (the demo names none for a tick or two between its halves)
  switch (menuParkedAction(parked_->set->plan(), set_ ? std::optional<MenuCarPlan>(set_->plan()) : std::nullopt, *plan)) {
    case MenuParkedAction::Keep: return core::done();
    case MenuParkedAction::Drop: return dropParked();
    case MenuParkedAction::Unpark: break;
  }
  if (building_ || ready_ || !recorder_) return core::done();   // (a set on its way: its install decides; tried again next tick)
  std::swap(set_, parked_->set);
  std::swap(recorder_, parked_->recorder);
  parked_->fence = device_.mark();   // the turntable's recorder stops drawing here
  set_->frames().setRenderSize(recorder_->width(), recorder_->height());
  // N2: a failure noted for the plan now back in place is stale (its set is whole and drawn), and `publishReady` would answer Unavailable for it; a failure of another plan (the demo's) stays.
  if (failedPlan_ && menuSameCars(*failedPlan_, *plan)) failedPlan_.reset();
  ++generation_;   // a cut, as a new set is
  return core::done();
}

core::Outcome<std::uint64_t> MenuScenePainter::draw(const MenuScenePicture& picture, const render::menu::MenuLayerResult& built, rhi::Texture& output, std::uint32_t finalUse, bool newTick) {
  return draw(picture, LayerSupply([&built]() -> const render::menu::MenuLayerResult& { return built; }), output, finalUse, newTick);
}

core::Outcome<std::uint64_t> MenuScenePainter::draw(const MenuScenePicture& picture, const LayerSupply& layer, rhi::Texture& output, std::uint32_t finalUse, bool newTick) {
  using Fence = core::Outcome<std::uint64_t>;
  const view::MenuCallFrame& frame = *picture.frame;
  drewScene_ = false;   // (set again below by a picture that records a 3D scene)
  if (const core::Status s = finishBuild(false); !s.ok()) return Fence::failure(s.error);
  if (const core::Status s = installReady(waitForSets_, output.width(), output.height()); !s.ok()) return Fence::failure(s.error);
  const std::optional<MenuCarPlan> plan = menuTickPlan(frame, planMemory_);   // the cars, engines, awards or turntable the tick's requests name (`menu_scene_facts.h`)
  if (const core::Status s = applyParked(plan); !s.ok()) return Fence::failure(s.error);   // K8 U5: the garage's demo back in its view puts the list's kept set back; another plan drops it
  if (plan && !building_ && !ready_ && !(set_ && covers(set_->plan(), *plan)) && !(failedPlan_ && *failedPlan_ == *plan)) startBuild(*plan, output.width(), output.height());
  if (waitForSets_) {
    if (const core::Status s = finishBuild(true); !s.ok()) return Fence::failure(s.error);
    if (const core::Status s = installReady(true, output.width(), output.height()); !s.ok()) return Fence::failure(s.error);
  }
  publishReady(plan);
  // The set draws only for the cars of this tick's list (a new plan under way leaves the old set, whose slots are not the new list's places), and when its scene is whole on the GPU.
  if (set_ && recorder_ && waitForSets_ && !recorder_->sceneReady()) device_.flush();
  // K8 U5: the factory's car page edits its car's paint and pattern a step at a time; the set built for the last step stands in until the new one is made (D1946).
  if (set_ && recorder_ && recorder_->sceneReady() && (!plan || sameCars(set_->plan(), *plan) || menuSameFactoryCar(set_->plan(), *plan))) {
    if (const std::optional<Fence> scene = drawPosedScene(picture, plan, layer, output, finalUse, newTick)) return *scene;
  }
  if (recorder_) {
    recorder_->noteForeignPicture();   // the next 3D picture is a cut: no history crosses a 2D-only one
    recorder_->warmIfCold();           // this recorder is the one shown: its context, given back during a race or a long 2D screen, is made before its next 3D picture
  }
  const auto built = layerFor(layer, output);
  if (!built.ok()) return Fence::failure(built.error);
  return twoD_.draw(built.value->layer, built.value->trail, built.value->figure, newTick, true, output, finalUse);
}

// The layer, when the picture needs it: the one built for the output's width (the tick's `MenuLayers::build`, which the caller made or is making beside the scene's frame).
core::Outcome<const render::menu::MenuLayerResult*> MenuScenePainter::layerFor(const LayerSupply& layer, const rhi::Texture& output) const {
  using Result = core::Outcome<const render::menu::MenuLayerResult*>;
  const float width = render::menu::menuLayerWidth(output.width(), output.height());
  const render::menu::MenuLayerResult* built = &layer();
  if (built->layer.width != width) return Result::failure("the menus' 3D scene: the layer was built for a width of " + std::to_string(built->layer.width) + ", the output needs " + std::to_string(width));
  return Result::success(built);
}

// The scene of a posed picture (the list's cars, an engine, an award or the turntable's shot): the tick's facts and floor, the dissolve's first shot into a picture of its own, the scene's frame, the layer into the 2D
// recorder's HUD target, the scene's recording and the layer over it. The fence the picture ends at (or its failure), or nothing when the tick poses no scene or its frame has no camera: the picture then draws as a 2D-only one.
std::optional<core::Outcome<std::uint64_t>> MenuScenePainter::drawPosedScene(const MenuScenePicture& picture, const std::optional<MenuCarPlan>& plan, const LayerSupply& layer, rhi::Texture& output, std::uint32_t finalUse, bool newTick) {
  using Fence = core::Outcome<std::uint64_t>;
  const view::MenuCallFrame& frame = *picture.frame;
  if (recorder_->width() != output.width() || recorder_->height() != output.height()) {
    set_->frames().setRenderSize(output.width(), output.height());
    recorder_->resize(output.width(), output.height());
  }
  bool posed = false;
  TurntablePicture shot;
  if (const MenuTurntableScene* turntable = set_->turntable(); turntable != nullptr && plan && plan->turntable) {
    shot = turntableViewFacts(frame, look_, *turntable, set_->shapes(), generation_, *facts_, floor_, overFacts_.get());   // playtest 4: the path's camera, the car or the engine
    posed = shot.posed;
  } else if (menuViewFacts(frame, look_, set_->shapes(), generation_, *facts_)) {
    menuFloorFrame(set_->floorArt(), look_.reflectionLight, frame, floor_);
    menuEngineFrames(frame, look_, set_->engines(), floor_);
    menuAwardFrames(frame, look_, set_->awards(), set_->firstAward(), floor_);
    posed = true;
  } else if (const std::optional<std::uint32_t> row = menuMissingVsCamera(frame, look_); row && row != reportedVsCamera_) {
    reportedVsCamera_ = *row;   // once a row: the page asks every tick
    std::fprintf(stderr, "menus: the VS car page's car row %u has no camera row (the executable's table was not read): no car is drawn\n", *row);
  }
  if (!posed) return std::nullopt;
  bool firstDrawn = false;   // O1: a dissolve between two car shots: the first, with a builder history and a recorder of its own, into a picture of its own, laid over the second below
  if (shot.overAlpha) {
    // The game runs the sweep in each shot's picture with that shot's key: the first shot's matrix here, the second's below.
    const auto first = set_->frames().buildSecondPicture(*overFacts_, *overFacts_, 1.0f, render::Layer2d{}, &floor_, shot.overSweep ? &*shot.overSweep : nullptr);
    if (!first.ok()) return Fence::failure("the menus' 3D scene: " + first.error);
    if (first.value != nullptr) {
      const auto drawn = recorder_->recordSecondPicture(*first.value, dissolve_.scratch(output.width(), output.height()), rhi::UseShaderRead);
      if (!drawn.ok()) return drawn;
      firstDrawn = true;
    }
  }
  const auto stream = set_->frames().build(*facts_, *facts_, 1.0f, render::Layer2d{}, nullptr, nullptr, &floor_, shot.sweep ? &*shot.sweep : nullptr);
  if (!stream.ok()) return Fence::failure("the menus' 3D scene: " + stream.error);
  if (stream.value == nullptr) return std::nullopt;
  // The layer is ready now (a worker built it while the frame was): its pass is submitted before the scene's recording, while the GPU is idle, and only the layer's laying over the scene comes after.
  const auto built = layerFor(layer, output);
  if (!built.ok()) return Fence::failure(built.error);
  const auto hud = twoD_.prepare(built.value->layer, built.value->trail, built.value->figure, newTick, output.width(), output.height());
  if (!hud.ok()) return hud;
  const auto scene = recorder_->record(*stream.value, output, rhi::UseRenderTarget);
  if (!scene.ok()) return scene;
  lastScene_ = recorder_->lastTimes();
  lastScene_.firstFence = hud.value;   // the layer's list is the first of the scene's own; the frame log's row starts there (a dissolve's first shot, drawn above, comes before it: its list is not in the row)
  drewScene_ = true;
  lastDraws_ = 0;
  for (const auto& pass : stream.value->draws) lastDraws_ += pass.size();
  lastWeight_ = render::weightOfPart(*stream.value, render::wholeScene());
  if (firstDrawn) {
    const auto laid = dissolve_.blend(output, *shot.overAlpha, rhi::UseRenderTarget);
    if (!laid.ok()) return laid;
  }
  return twoD_.compose(false, output, finalUse);
}

}  // namespace kamata::host::live

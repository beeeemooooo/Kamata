#include "host/frame_builder.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <utility>
#include <vector>

#include "render/frontend/build_frame.h"
#include "render/frontend/layer2d.h"
#include "render/frontend/prepare_scene.h"
#include "render/frontend/rt_lighting.h"
#include "render/hud/hud_layer.h"

namespace kamata::host {

namespace {

// The intro ticks carry an unposed camera (`view::isPosed`): no picture of the race.
bool hasCamera(const view::ViewFacts& facts) { return view::isPosed(facts.camera); }

}  // namespace

core::Outcome<std::unique_ptr<FrameBuilder>> FrameBuilder::make(const assets::RenderAssets& assets, assets::HudArt hudArt, const render::Settings& settings, render::MipRule rule, bool menuFloor, const assets::CinematicCharacter* character) {
  using Result = core::Outcome<std::unique_ptr<FrameBuilder>>;
  auto prepared = render::prepareSceneAndCrops(assets, rule, menuFloor, character, render::CropOptions{settings.textureFiltering});   // (texture filtering keeps the repeating axes whole: texture_crop_stats.h)
  if (!prepared.ok()) return Result::failure("the scene: " + prepared.error);
  return Result::success(std::unique_ptr<FrameBuilder>(new FrameBuilder(std::move(prepared.value.scene), prepared.value.crops, std::move(hudArt), settings)));
}

void FrameBuilder::releaseTexels() {
  for (render::SceneTexture& texture : scene_.textures) {
    for (render::SceneTextureLevel& level : texture.levels) {   // (`clear` would keep the capacity)
      std::vector<std::uint32_t>().swap(level.texels);
      std::vector<std::uint8_t>().swap(level.blocks);
      std::vector<std::uint8_t>().swap(level.alpha);
    }
  }
}

FrameBuilder::Texels FrameBuilder::takeTexels() {
  Texels taken;
  for (render::SceneTexture& texture : scene_.textures) {
    for (render::SceneTextureLevel& level : texture.levels) {   // (a moved-from vector is empty: the level keeps its size)
      taken.texels.push_back(std::move(level.texels));
      taken.bytes.push_back(std::move(level.blocks));
      taken.bytes.push_back(std::move(level.alpha));
    }
  }
  return taken;
}

void FrameBuilder::setRenderSize(std::uint32_t width, std::uint32_t height) {
  settings_.renderWidth = width;
  settings_.renderHeight = height;
  history_ = {};
  secondHistory_ = {};
}

void FrameBuilder::setScreenFill(const render::ScreenFill& fill) {
  if (settings_.fill == fill) return;
  settings_.fill = fill;
  history_ = {};
  secondHistory_ = {};
}

// The frame's 2D layer: the HUD, which the flyover before the countdown does not have (an empty layer).
core::Outcome<render::Layer2d> FrameBuilder::hudLayerOf(const view::ViewFacts& facts) const { return hudLayerOf(facts, settings_.renderWidth, settings_.renderHeight); }

core::Outcome<render::Layer2d> FrameBuilder::hudLayerOf(const view::ViewFacts& facts, std::uint32_t width, std::uint32_t height) const {
  if (!facts.hud.shown) return core::Outcome<render::Layer2d>::success(render::Layer2d{});
  return render::hud::buildHudLayer(facts.hud, facts.carCount, hudArt_, static_cast<float>(width) / static_cast<float>(height));
}

core::Outcome<const render::CommandStream*> FrameBuilder::build(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha) {
  if (!hasCamera(current)) {
    ++skipped_;
    return core::Outcome<const render::CommandStream*>::success(nullptr);
  }
  auto layer = hudLayerOf(current);
  if (!layer.ok()) return core::Outcome<const render::CommandStream*>::failure("frame " + std::to_string(frameIndex_) + ": the HUD: " + layer.error);
  return build(previous, current, alpha, layer.value);
}

core::Outcome<render::FrameViews> FrameBuilder::buildViews(const view::FrameFacts& previous, const view::FrameFacts& current, float alpha) {
  using Result = core::Outcome<render::FrameViews>;
  if (previous.viewCount < 1 || current.viewCount < 1 || current.viewCount > view::kMaxViews) return Result::failure("a frame of facts has no views or too many");
  render::FrameViews out;
  if (current.viewCount == 1) {   // the one picture: as it always was
    if (lastViews_ != 1) {
      history_ = {};   // the last picture was a split one
      secondHistory_ = {};
    }
    lastViews_ = 1;
    auto stream = build(previous.views[0], current.views[0], alpha);
    if (!stream.ok()) return Result::failure(stream.error);
    if (stream.value == nullptr) return Result::success(out);
    out.count = 1;
    out.stream[0] = stream.value;
    out.rect[0] = {0, 0, settings_.renderWidth, settings_.renderHeight};
    return Result::success(out);
  }
  return buildSplit(previous, current, alpha);
}

// The split frame (K6 H1a). Apart from `buildViews` so that a one-view frame does not carry the stack of this one (a frame's facts and stream are some 190 KB each, and a sanitised build's frames are larger).
core::Outcome<render::FrameViews> FrameBuilder::buildSplit(const view::FrameFacts& previous, const view::FrameFacts& current, float alpha) {
  using Result = core::Outcome<render::FrameViews>;
  render::FrameViews out;
  for (std::uint32_t i = 0; i < current.viewCount; ++i) {
    if (!hasCamera(current.views[i])) {
      ++skipped_;
      return Result::success(out);
    }
  }
  // Each view is drawn as a picture of its viewport's size, with the facts of its own place in both ticks (a view the last tick lacked is a cut: its facts stand for both).
  if (lastViews_ != current.viewCount) {
    history_ = {};
    secondHistory_ = {};
  }
  render::FrameHistory* const histories[view::kMaxViews] = {&history_, &secondHistory_};
  render::CommandStream* const streams[view::kMaxViews] = {&stream_, &secondStream_};
  for (std::uint32_t i = 0; i < current.viewCount; ++i) {
    const view::ViewFacts& now = current.views[i];
    const render::PictureRect rect = render::pixelRectOf(now.viewport, settings_.renderWidth, settings_.renderHeight);
    if (rect.width == 0 || rect.height == 0) return Result::failure("frame " + std::to_string(frameIndex_) + ": view " + std::to_string(i) + " has an empty viewport");
    const view::ViewFacts& before = i < previous.viewCount && hasCamera(previous.views[i]) ? previous.views[i] : now;
    if (const core::Status built = buildView(i, before, now, alpha, rect, *histories[i]); !built.ok()) return Result::failure("frame " + std::to_string(frameIndex_) + ": view " + std::to_string(i) + ": " + built.error);
    out.rect[i] = rect;
  }
  for (std::uint32_t i = 0; i < current.viewCount; ++i) {   // adopted only when every view was built
    std::swap(*streams[i], built_[i]);   // (the view's last stream goes to `built_`: the next frame is built into its capacity)
    *histories[i] = std::move(nextHistory_[i]);
    out.stream[i] = streams[i];
  }
  out.count = current.viewCount;
  lastViews_ = current.viewCount;
  ++frameIndex_;
  return Result::success(out);
}

// One view of a split frame into `built_` and `nextHistory_`: the HUD for the view's size, the frame for its rectangle's size.
core::Status FrameBuilder::buildView(std::uint32_t index, const view::ViewFacts& before, const view::ViewFacts& now, float alpha, const render::PictureRect& rect, const render::FrameHistory& history) {
  const auto hud = hudLayerOf(now, rect.width, rect.height);
  if (!hud.ok()) return core::failed("the HUD: " + hud.error);
  render::Settings viewSettings = settings_;
  viewSettings.renderWidth = rect.width;
  viewSettings.renderHeight = rect.height;
  auto frame = render::buildFrame({before, now, alpha, frameIndex_, hud.value, nullptr, nullptr, nullptr, nullptr, nullptr, rayTracing_, &rtState_, &built_[index]}, history, viewSettings, scene_);   // (`built_[index]` holds the stream this view had before: its capacity is built into)
  if (!frame.ok()) return core::failed(frame.error);
  built_[index] = std::move(frame.value.stream);
  nextHistory_[index] = std::move(frame.value.history);
  return core::done();
}

core::Outcome<const render::CommandStream*> FrameBuilder::build(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha, const render::Layer2d& layer, render::CharacterTick* character, const render::Layer2d* preGradeLayer, const render::MenuFloorFrame* menuFloor,
                                                                const core::Mat4* turntableSweep, const std::vector<view::CinematicParticle>* cinematicParticles) {
  using Result = core::Outcome<const render::CommandStream*>;
  if (!hasCamera(current)) {
    ++skipped_;
    return Result::success(nullptr);
  }
  auto frame = render::buildFrame({hasCamera(previous) ? previous : current, current, alpha, frameIndex_, layer, character, preGradeLayer, menuFloor, turntableSweep, cinematicParticles, rayTracing_, &rtState_, &spareStream_}, history_, settings_, scene_);
  if (!frame.ok()) return Result::failure("frame " + std::to_string(frameIndex_) + ": " + frame.error);
  if (character != nullptr) render::recycleCharacterTick(*character, stream_);   // the frame took the tick's vectors: the last stream's go back to it (D894)
  spareStream_ = std::move(stream_);   // the last stream is no longer read (its picture is drawn): its storage is what the next frame is built into
  stream_ = std::move(frame.value.stream);
  history_ = std::move(frame.value.history);
  ++frameIndex_;
  return Result::success(&stream_);
}

void FrameBuilder::prepareTextureFiltering() {
  if (!settings_.textureFiltering) return;   // the player's texture filtering: the mip levels and the materials' flags, before the scene is uploaded (they need no ray queries and no course)
  const auto start = std::chrono::steady_clock::now();
  filtering_ = render::prepareTextureFiltering(scene_);
  mipBytes_ = filtering_->mipBytes;
  std::printf("texture filtering: %zu of %zu textured materials read anisotropically at 16x (%zu point-filtered by the game, %zu mipmapped by the game, %zu alpha-tested; %zu left out for region wraps); %.1f MiB of mip levels added to the scene's pictures in %.0f ms\n",
              filtering_->anisotropic, filtering_->textured, filtering_->pointFiltered, filtering_->mipmapped, filtering_->alphaTested, filtering_->regionWraps, static_cast<double>(mipBytes_) / 1048576.0,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

void FrameBuilder::compressTextures(const TextureCompressionLoad& load) {
  if (!settings_.textureCompression) return;
  if (!load.deviceSamplesBc7) {
    std::printf("texture compression: the device cannot sample BC7 textures; the scene's pictures stay uncompressed\n");
    return;
  }
  const auto start = std::chrono::steady_clock::now();
  const unsigned workers = std::max(1u, std::min(8u, std::thread::hardware_concurrency()));   // (as texture filtering's mip levels: the loader's other work goes on beside it)
  compression_ = render::compressSceneTextures(scene_, render::TextureCodecOptions{}, workers, load.encoder);
  const render::SceneCompressionStats& s = *compression_;
  if (!s.encoderFailure.empty()) std::printf("texture compression: the GPU encoder failed (%s); the textures it had not made were encoded on the processor\n", s.encoderFailure.c_str());
  std::printf("texture compression: %zu of %zu textures held as BC7 with an exact alpha (%zu on the GPU; %zu left uncompressed); %.1f MiB of pictures, %.1f MiB before, in %.0f ms\n",
              s.compressed, s.compressed + s.kept, s.onEncoder, s.kept, static_cast<double>(s.bytesAfter) / 1048576.0, static_cast<double>(s.bytesBefore) / 1048576.0,
              std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
}

render::RtOptions FrameBuilder::decideSceneLoad(bool deviceHasRayQuery, const char** downgrade) {
  prepareTextureFiltering();
  const auto start = std::chrono::steady_clock::now();
  const render::RtChoice choice = render::chooseRayTracing(settings_, scene_, deviceHasRayQuery, startLight_ ? &*startLight_ : nullptr, textureClasses_.empty() ? nullptr : &textureClasses_, tunnelNodes_.empty() ? nullptr : &tunnelNodes_);   // (it also makes the reflections' mip levels, and with RT lighting the bake's input)
  if (downgrade != nullptr) *downgrade = choice.downgrade;
  rtState_ = choice.state;
  mipBytes_ += choice.mipBytes;
  if (choice.options.reflections) {
    std::printf("ray-traced reflections: %.1f MiB of mip levels added to the scene's pictures in %.0f ms\n", static_cast<double>(choice.mipBytes) / 1048576.0,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }
  if (const render::RtLightingBake* bake = choice.options.bake.get()) {
    const render::CourseNormalStats& n = bake->normals;
    std::printf("RT lighting: course normals for %llu vertices (%llu welded positions, %llu split at the crease, %llu vertices straddle it, %llu degenerate triangles of %llu); %zu street lamps (%zu listed, duplicates removed), "
                "sun %s; the load's whole ray-tracing decision (the K9 occluder and the bake's input) %.0f ms\n",
                static_cast<unsigned long long>(n.vertices), static_cast<unsigned long long>(n.weldedPositions), static_cast<unsigned long long>(n.splitPositions), static_cast<unsigned long long>(n.straddlingVertices),
                static_cast<unsigned long long>(n.degenerateTriangles), static_cast<unsigned long long>(n.triangles), bake->lamps.lamps.size(), bake->rawLamps, bake->sunOn ? "at load" : "none",
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
    std::printf("RT lighting: sun colour (%.3f, %.3f, %.3f), sky ambient colour (%.3f, %.3f, %.3f), %zu of %zu materials lit by the course pipeline; %zu blinking-strip triangles in %zu batches and %zu glares (no area emitter yet)\n",
                bake->sunColour[0], bake->sunColour[1], bake->sunColour[2], bake->skyColour[0], bake->skyColour[1], bake->skyColour[2],
                static_cast<std::size_t>(std::count_if(bake->albedoFactor.begin(), bake->albedoFactor.end(), [](float f) { return f > 0.0f; })), bake->albedoFactor.size(), bake->stripTriangles, bake->stripBatches, bake->glares);
  }
  rtTable_ = choice.table;
  tunnelNodes_.clear();   // (the bake has taken what it needs)
  return rayTracing_ = choice.options;
}

core::Outcome<const render::CommandStream*> FrameBuilder::buildSecondPicture(const view::ViewFacts& previous, const view::ViewFacts& current, float alpha, const render::Layer2d& layer, const render::MenuFloorFrame* menuFloor,
                                                                             const core::Mat4* turntableSweep) {
  using Result = core::Outcome<const render::CommandStream*>;
  if (!hasCamera(current)) {
    ++skipped_;
    return Result::success(nullptr);
  }
  // The same frame index as the picture it goes with (it is not advanced here), the second slot's history and stream: no swap of the histories, which are large.
  auto frame = render::buildFrame({hasCamera(previous) ? previous : current, current, alpha, frameIndex_, layer, nullptr, nullptr, menuFloor, turntableSweep, nullptr, rayTracing_, &rtState_, &spareSecondStream_}, secondHistory_, settings_, scene_);
  if (!frame.ok()) return Result::failure("second picture, frame " + std::to_string(frameIndex_) + ": " + frame.error);
  spareSecondStream_ = std::move(secondStream_);
  secondStream_ = std::move(frame.value.stream);
  secondHistory_ = std::move(frame.value.history);
  return Result::success(&secondStream_);
}

}  // namespace kamata::host

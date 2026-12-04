#pragma once
// The frame sink over `render::FrameRecorder` (race_loop.h): the presenter's target gets the picture (or black for a tick with no camera) and `finalUse` as its last use: present for
// a swap chain's buffer, copy source for a readback.
#include <array>
#include <cstdint>
#include <optional>

#include "host/live/screen_pictures.h"
#include "host/menu_layers.h"
#include "host/overlay_picture.h"
#include "host/race_loop.h"
#include "render/menu/menu_layer.h"
#include "render/frame/frame_recorder.h"
#include "render/present/presenter.h"

namespace kamata::host::live {

class RecorderSink final : public FrameSink {
 public:
  // `recorder` (the race's scene), `presenter`, `screens` (the pictures of the screens before the race; null: the sink draws no screen) and `demo` (the recorder of the demo's scene; null: the run has no demo) must
  // outlive the sink.
  RecorderSink(render::FrameRecorder& recorder, render::Presenter& presenter, std::uint32_t finalUse, ScreenPictures* screens = nullptr, render::FrameRecorder* demo = nullptr)
      : recorder_(recorder), demo_(demo), presenter_(presenter), finalUse_(finalUse), screens_(screens) {}

  core::Outcome<std::uint64_t> draw(const render::CommandStream* stream, SceneId scene) override {
    rhi::Texture& target = presenter_.target();
    render::FrameRecorder* const chosen = scene == SceneId::Demo ? demo_ : &recorder_;
    if (chosen == nullptr) return core::Outcome<std::uint64_t>::failure("the sink has no recorder for the demo's scene");
    last_ = chosen;
    overlayLast_ = sceneLast_ = false;
    // The demo's scene may still be being copied to the GPU (its upload outlasted the wait): a picture of nothing until it is whole; the simulation does not wait for it (docs/behaviour/demo-selector.md 6).
    return stream != nullptr && chosen->sceneReady() ? chosen->record(*stream, target, finalUse_) : chosen->recordBlank(target, finalUse_);
  }
  core::Outcome<std::uint64_t> drawViews(const render::FrameViews& views, SceneId scene) override {
    if (views.count <= 1) return draw(views.count == 0 ? nullptr : views.stream[0], scene);
    rhi::Texture& target = presenter_.target();
    render::FrameRecorder* const chosen = scene == SceneId::Demo ? demo_ : &recorder_;
    if (chosen == nullptr) return core::Outcome<std::uint64_t>::failure("the sink has no recorder for the demo's scene");
    last_ = chosen;
    overlayLast_ = sceneLast_ = false;
    return chosen->sceneReady() ? chosen->recordViews(views, target, finalUse_) : chosen->recordBlank(target, finalUse_);
  }
  core::Outcome<std::uint64_t> drawScreen(const ScreenPicture& picture, bool newTick) override {
    if (screens_ == nullptr) return core::Outcome<std::uint64_t>::failure("the sink has no pictures of the screens");
    const auto fence = screens_->draw(picture, newTick, presenter_.target(), finalUse_);
    sceneLast_ = false;
    overlayLast_ = fence.ok() && isOverlay(picture);   // the pause menu over the race's picture: its row is its own list alone (`firstFence` is 0 after it), the race picture's lists belong to no row
    if (fence.ok() && !isOverlay(picture)) {   // the pause menu is drawn over the race's picture: the scene's history is untouched and there is no cut after it
      last_ = &recorder_;   // the picture is not a scene's: each scene's history is dropped, no pass was timed
      recorder_.noteForeignPicture();
      if (demo_ != nullptr) demo_->noteForeignPicture();
      if (const render::RecordTimes* scene = fence.ok() ? screens_->lastSceneTimes() : nullptr) {   // a menu's 3D scene: its times and lists are the row's (K10 deck pacing: the painter's recorders go through the same collector)
        sceneTimes_ = *scene;
        sceneLast_ = true;
      }
    }
    return fence;
  }
  // The settings menu's page over the picture just drawn (`OverlayPicture`): its layer is built for the target's width when the page changed, or the width did, and drawn over what the target holds with the menu's own
  // recorder (no clear, no scene, no screen of the sink's: it works in `--race` and before any menus have loaded). Like the pause menu over a race it leaves the scenes' history alone; its list is its own row.
  core::Outcome<std::uint64_t> drawOverlay(const OverlayPicture& picture) override {
    rhi::Texture& target = presenter_.target();
    const float width = render::menu::menuLayerWidth(target.width(), target.height());
    if (picture.changed || !overlayLayer_ || overlayWidth_ != width) {
      overlayLayer_.emplace(picture.layers->build(*picture.frame, width));
      overlayWidth_ = width;
    }
    const auto fence = picture.recorder->draw(overlayLayer_->layer, overlayLayer_->trail, overlayLayer_->figure, picture.changed, false, target, finalUse_);
    overlayLast_ = fence.ok();
    return fence;
  }
  const std::array<std::int64_t, render::kLoggedPassCount>& passTimes() const override { return sceneLast_ ? sceneTimes_.pass : last_->lastTimes().pass; }   // the recorder the last picture used
  std::uint64_t firstFence() const override { return overlayLast_ ? 0 : sceneLast_ ? sceneTimes_.firstFence : last_->lastTimes().firstFence; }

 private:
  render::FrameRecorder& recorder_;
  render::FrameRecorder* demo_;
  render::FrameRecorder* last_ = &recorder_;   // the recorder of the last picture
  render::RecordTimes sceneTimes_;             // the menus' 3D scene of the last picture (`sceneLast_`)
  bool sceneLast_ = false;
  bool overlayLast_ = false;                 // the last picture drawn was the pause menu over the race's
  render::Presenter& presenter_;
  std::uint32_t finalUse_;
  ScreenPictures* screens_;
  std::optional<render::menu::MenuLayerResult> overlayLayer_;   // the settings menu's layer, kept for the pictures the page does not change in
  float overlayWidth_ = 0;
};

}  // namespace kamata::host::live

#include "host/live/screen_pictures.h"

#include <cassert>
#include <utility>

#include "host/live/menu_scene_painter.h"
#include "host/menu_layers.h"
#include "render/frontend/screen_fill.h"
#include "render/menu/menu_layer.h"
#include "view/title_frame.h"

namespace kamata::host::live {

namespace {

using Fence = core::Outcome<std::uint64_t>;

}  // namespace

ScreenPictures::ScreenPictures(rhi::Device& device, std::unique_ptr<const render::LogoArt> logoArt, std::unique_ptr<const render::TitlePictures> titlePictures,
                               std::unique_ptr<const render::LoadingPictures> loadingPictures)
    : logoArt_(std::move(logoArt)),
      logo_(device, *logoArt_),
      title_(device, std::move(titlePictures)),
      loading_(device, std::move(loadingPictures)) {}

core::Outcome<std::unique_ptr<ScreenPictures>> ScreenPictures::make(rhi::Device& device, const FlowData& data) {
  using Result = core::Outcome<std::unique_ptr<ScreenPictures>>;
  auto logoArt = render::LogoArt::make(data.logo.file, data.logo.sceneWords);
  if (!logoArt.ok()) return Result::failure("the logo's art: " + logoArt.error);
  auto titlePictures = render::TitlePictures::make(data.title.art);
  if (!titlePictures.ok()) return Result::failure("the title's pictures: " + titlePictures.error);
  return Result::success(std::unique_ptr<ScreenPictures>(new ScreenPictures(device, std::move(logoArt.value), std::move(titlePictures.value), render::LoadingPictures::make(data.loading))));
}

const render::RecordTimes* ScreenPictures::lastSceneTimes() const {
  if (cinematicLast_) return cinematic_ != nullptr ? cinematic_->lastSceneTimes() : nullptr;   // (the cinematic's scene picture: its recorder's times and lists are the row's)
  return menuScenes_ != nullptr ? menuScenes_->lastSceneTimes() : nullptr;
}

void ScreenPictures::releasePictures() {
  logo_.releasePictures();
  title_.recorder.releasePicture();
  loading_.recorder.releasePicture();
  if (menuArt_ != nullptr) menuArt_->releasePictures();
}

core::Outcome<std::uint64_t> ScreenPictures::draw(const ScreenPicture& picture, bool newTick, rhi::Texture& output, std::uint32_t finalUse) {
  struct Drawer {
    ScreenPictures& self;
    bool newTick;
    rhi::Texture& output;
    std::uint32_t finalUse;

    Fence operator()(const view::LogoFrame* frame) const { return newTick ? self.logo_.drawField(*frame, output, finalUse) : self.logo_.repeatField(*frame, output, finalUse); }
    Fence operator()(const view::TitleFrame* frame) const {
      const auto list = self.title_.art->draw(*frame);
      if (!list.ok()) return Fence::failure(list.error);
      // The title is letterboxed as the cinematic is (its bars' solid lines 46 and 406): in a window wider than 4:3 the band between them fills the height (playtest 1.2, the owner's choice; render/frontend/screen_fill.h).
      const render::ScreenFill fill = render::letterboxFillOf(output.width(), output.height(), view::kTitleBars[0].solidLine, view::kTitleBars[1].solidLine);
      return self.title_.recorder.draw(list.value, output, finalUse, fill);
    }
    Fence operator()(const view::LoadingFrame* frame) const {
      const auto list = self.loading_.art->draw(*frame);
      if (!list.ok()) return Fence::failure(list.error);
      return self.loading_.recorder.draw(list.value, output, finalUse);
    }
    // The game's menus (K8 H0): the tick's calls through the layer builder for the output's aspect, drawn by the HUD pass on black (scene requests and the dot lattice are not drawn yet and are counted by the builder).
    Fence operator()(const MenuScenePicture* picture) const {
      if (picture->overlay) {   // the race's pause (K8 H3): over the race's picture, no band, no scene, nothing cleared
        if (self.menuArt_ == nullptr || picture->layers == nullptr || picture->frame == nullptr) return Fence::failure("the game's pause has no menu pictures to draw with");
        const render::menu::MenuLayerResult& built = self.menuLayerNow(*picture, render::menu::menuLayerWidth(output.width(), output.height()), newTick);
        return self.menuArt_->draw(built.layer, built.trail, built.figure, newTick, false, output, finalUse);
      }
      if (self.menuArt_ == nullptr || picture->layers == nullptr || picture->frame == nullptr) return self.loading_.recorder.draw(render::ScreenDraw{}, output, finalUse);
      if (self.modeBand_) self.modeBand_->sync(*picture->frame);   // the band's sheet holds the picture this frame names before the layer is drawn
      if (self.endingPictures_) self.endingPictures_->sync(*picture->frame);   // and the ending's slots theirs
      const float width = render::menu::menuLayerWidth(output.width(), output.height());
      if (self.menuScenes_ != nullptr) {   // the scene of the requests, then the 2D over it; the layer is built on the worker while the painter builds the scene's frame, and the painter asks for it when it needs it
        self.startMenuLayer(*picture, width, newTick);
        const TailWorker::Joined joined(self.layerWorker_);   // (whatever way the draw ends, the worker is done with the frame and the layers before the caller can change them; a failure of the build is dropped here: `finishMenuLayer` has it or the draw did not want it)
        ScreenPictures& pictures = self;
        return self.menuScenes_->draw(*picture, [&pictures]() -> const render::menu::MenuLayerResult& { return pictures.finishMenuLayer(); }, output, finalUse, newTick);
      }
      const render::menu::MenuLayerResult& built = self.menuLayerNow(*picture, width, newTick);
      return self.menuArt_->draw(built.layer, built.trail, built.figure, newTick, true, output, finalUse);
    }
    // The cinematic's 3D picture (D873); with no scene given, a black picture (the screen pass's empty draw).
    Fence operator()(const view::CinematicFrame* frame) const {
      if (self.cinematic_ != nullptr) return self.cinematic_->draw(*frame, output, finalUse);
      return self.loading_.recorder.draw(render::ScreenDraw{}, output, finalUse);
    }
  };
  if (!std::holds_alternative<const MenuScenePicture*>(picture)) {   // another screen in between: the next menu picture builds again
    assert(layerWorker_.idle());   // (every draw ends with the worker joined: nothing writes the layer beside this)
    menuLayer_.reset();
  }
  const auto fence = std::visit(Drawer{*this, newTick, output, finalUse}, picture);
  cinematicLast_ = fence.ok() && std::holds_alternative<const view::CinematicFrame*>(picture);   // (a failed picture has no times)
  return fence;
}

void ScreenPictures::startMenuLayer(const MenuScenePicture& picture, float width, bool newTick) {
  layerWorker_.wait();   // (idle: every draw ends with it joined)
  if (!newTick && menuLayer_ && menuLayer_->layers == picture.layers && menuLayer_->frame == picture.frame && menuLayer_->width == width) return;
  // The build reads the picture's frame and layers (their memos: the figure's, the course card's, the text tables' counters) and writes nothing else; the draw's other thread reads the frame and builds the scene's from
  // facts of its own, and nothing writes either until `TailWorker::Joined` has waited (the ticks, which write them, run between draws). `menuLayer_` is written by the worker alone until the wait. The last layer goes first: a build that
  // fails must not leave the previous tick's layer under a key that matches the next picture's.
  assert(layerWorker_.idle());
  menuLayer_.reset();
  layerWorker_.submit([this, layers = picture.layers, frame = picture.frame, width] { menuLayer_.emplace(BuiltMenuLayer{layers, frame, width, layers->build(*frame, width)}); });
}

const render::menu::MenuLayerResult& ScreenPictures::finishMenuLayer() {
  layerWorker_.wait();   // (rethrows a failure of the build)
  return menuLayer_->result;
}

const render::menu::MenuLayerResult& ScreenPictures::menuLayerNow(const MenuScenePicture& picture, float width, bool newTick) {
  startMenuLayer(picture, width, newTick);
  return finishMenuLayer();
}

}  // namespace kamata::host::live

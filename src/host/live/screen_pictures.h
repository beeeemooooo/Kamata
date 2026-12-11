#pragma once
// The pictures of the screens before the race on the GPU (register D522): the art and the recorder of each screen that draws (the Namco logo's, the title's, the loading screen's), made once from the flow's data, and the
// one place that turns a `ScreenPicture` into a recorded picture. The sink hands it what the loop handed the sink; which pass draws which screen is known here and nowhere else in the host.
#include <cstdint>
#include <memory>
#include <optional>

#include "core/outcome.h"
#include "host/flow_data.h"
#include "host/live/cinematic_pictures.h"
#include "host/live/ending_picture_writer.h"
#include "host/live/mode_band_pictures.h"
#include "host/screen_picture.h"
#include "host/tail_worker.h"
#include "render/frame/frame_recorder.h"
#include "render/frame/menu_recorder.h"
#include "render/frontend/loading_pictures.h"
#include "render/menu/menu_layer.h"
#include "render/frontend/title_pictures.h"
#include "render/logo_pass/logo_art.h"
#include "render/logo_pass/logo_recorder.h"
#include "render/screen_pass/screen_recorder.h"
#include "rhi/gpu.h"

namespace kamata::host::live {

// A screen drawn by the screen pass: its art (which makes the draw list of a frame) and the recorder made over the art's images. The art is declared first: the recorder reads its images when it is made.
template <class Art>
struct PassScreen {
  PassScreen(rhi::Device& device, std::unique_ptr<const Art> artOf) : art(std::move(artOf)), recorder(device, art->images()) {}
  std::unique_ptr<const Art> art;
  render::ScreenRecorder recorder;
};

class MenuScenePainter;

class ScreenPictures {
 public:
  // Makes the art of every screen from `data` and uploads it. Fails, saying which, for art that cannot be made; throws rhi::Error for a device failure. `device` must outlive the object.
  static core::Outcome<std::unique_ptr<ScreenPictures>> make(rhi::Device& device, const FlowData& data);

  // The cinematic's pictures (its scene on the GPU), which the cinematic's frames are drawn with; null (the first state: a run with no cinematic) draws them black. Not owned; they outlive this object.
  void useCinematic(CinematicPictures* pictures) { cinematic_ = pictures; }

  // The game's menus (K8 H0): `recorder` draws their layers (the HUD pass over the menus' own pictures, `assets::MenuArt::sheets`; the layer built for the output's aspect by the picture's `MenuLayers`). Not owned.
  // `band` (null: no mode band) is written over the band's sheet of the art before each draw (K8 H2); `ending` (null: none) writes the ending's slot sheets the same way (K8); both outlive this.
  void useMenuArt(render::MenuRecorder& recorder, const MenuModeBand* band, const EndingPictureFill* ending) {
    menuArt_ = &recorder;
    modeBand_.reset();
    endingPictures_.reset();
    if (band != nullptr) modeBand_.emplace(recorder, *band);
    if (ending != nullptr) endingPictures_.emplace(recorder, *ending);
  }
  // What the mode band's writes have cost so far (null: no band).
  const ModeBandPictures::Stats* modeBandStats() const { return modeBand_ ? &modeBand_->stats() : nullptr; }

  // The 3D scenes of the game's menus (K8 R1): the painter draws the scene of the picture's requests and then the layer through the recorder given to `useMenuArt`. Not owned. Without it the menus are the 2D alone.
  void useMenuScenes(MenuScenePainter& painter) { menuScenes_ = &painter; }
  // The times of the 3D scene the last `draw` recorded (K10 deck pacing: the menus' rows carry the scene's CPU and GPU times like the race's, through the sink; K10 cinematic parts: the cinematic's too); null when that picture drew no 3D scene.
  const render::RecordTimes* lastSceneTimes() const;

  // Draws `picture` into `output` and gives `output` `finalUse`. The logo draws a new field when `newTick` and shows its last one again otherwise (its glow reads the field before it); the title and the loading screen have no
  // history and are drawn whole every time. Returns the fence value the GPU reaches after the picture.
  core::Outcome<std::uint64_t> draw(const ScreenPicture& picture, bool newTick, rhi::Texture& output, std::uint32_t finalUse);

  // The screens' output-sized pictures go: the logo's, the title's and the loading screen's, and the game's menus' (the recorder given to `useMenuArt`) (memory audit 2026-12-10, C: called when a race begins,
  // which draws none of them). The next picture of each makes its own again; the logo begins again.
  void releasePictures();

 private:
  ScreenPictures(rhi::Device& device, std::unique_ptr<const render::LogoArt> logoArt, std::unique_ptr<const render::TitlePictures> titlePictures, std::unique_ptr<const render::LoadingPictures> loadingPictures);

  std::unique_ptr<const render::LogoArt> logoArt_;
  render::LogoRecorder logo_;
  PassScreen<render::TitlePictures> title_;
  PassScreen<render::LoadingPictures> loading_;
  CinematicPictures* cinematic_ = nullptr;
  bool cinematicLast_ = false;   // the last `draw` was a cinematic picture (`lastSceneTimes`)
  render::MenuRecorder* menuArt_ = nullptr;   // the game's menus
  MenuScenePainter* menuScenes_ = nullptr;
  std::optional<ModeBandPictures> modeBand_;  // the band's sheet of the game's menus
  std::optional<EndingPictureWriter> endingPictures_;   // the ending's three slot sheets

  // The game's menus' layer for `frame` at `width`: built on a new tick (or another frame or width) and kept for the repeats of the tick, so that a faster output does not build the same layer again on
  // every picture (four pictures a tick at 240 Hz). A frame's contents change only on a new tick (`RaceSink::drawScreen`'s promise), so the frame's and the layers' addresses and the width are the key.
  // K10 car selection: the build runs on `layerWorker_` (`startMenuLayer`) and `finishMenuLayer` waits for it and hands the layer over, so that a picture with a 3D scene builds the scene's frame meanwhile (the scene
  // painter asks for the layer when it needs it). The worker reads the frame and the picture's `MenuLayers` and writes `menuLayer_`; the draw's own thread touches none of them in between (the painter reads the frame; the
  // ticks that change it and the layers run outside the draw), and every draw ends with the worker joined. `menuLayerNow` is the two at once, for the pictures with no scene to build beside.
  void startMenuLayer(const MenuScenePicture& picture, float width, bool newTick);
  const render::menu::MenuLayerResult& finishMenuLayer();
  const render::menu::MenuLayerResult& menuLayerNow(const MenuScenePicture& picture, float width, bool newTick);
  struct BuiltMenuLayer {
    const MenuLayers* layers = nullptr;
    const view::MenuCallFrame* frame = nullptr;
    float width = 0;
    render::menu::MenuLayerResult result;
  };
  std::optional<BuiltMenuLayer> menuLayer_;
  TailWorker layerWorker_;   // last: it ends first, while the layer it writes still exists
};

}  // namespace kamata::host::live

#pragma once
// The opening cinematic's pictures on the GPU (register D873): the city's scene and its recorder, and the one place that turns a `view::CinematicFrame` into a recorded picture (the frame builder's stream, drawn by
// `render::FrameRecorder`, with the bars and the flash in its 2D layer). A card tick is the card's own picture (the screen pass: `render::cinematicCardDraw`); a tick with no 3D scene and no card (the set-up, a pre-roll tick) is a black picture. The recorder is registered with
// the window host, which resizes it with the window; the scene's frame builder follows its size here, at the next picture.
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "assets/hud/hud_art.h"
#include "core/clock.h"
#include "core/outcome.h"
#include "host/cinematic_scene.h"
#include "host/live/character_skin_check.h"
#include "render/frame/frame_recorder.h"
#include "render/picture_view.h"
#include "render/screen_pass/screen_recorder.h"
#include "render/targets/picture_upload.h"
#include "rhi/gpu.h"
#include "view/cinematic_frame.h"

namespace kamata::host::live {

// How a wide output shows the letterboxed cinematic: the game's picture, bars and all (the shots, the oracle comparisons), or the band between the bars filling the output's height (the window; render/frontend/screen_fill.h).
enum class CinematicFraming : bool { Game, FillOutput };

class CinematicPictures {
 public:
  // A recorder of `width` x `height` over a scene of nothing and `sheets` (any HUD art: the first scene's own sheets are put in place with it), and no cards' pass until a scene is placed. `draw` fails until then.
  // `aa`: the anti-aliasing of the recorder. Throws rhi::Error for a device failure. `device`, `sheets` and `clock` must outlive the object. `framing`: an output wider than 4:3 shows the letterboxed picture enlarged to its height (`FillOutput`: the band
  // between the bars; the window's, playtest 1.2); `Game` draws the game's picture, bars and all (the shots and the comparisons with the oracle).
  CinematicPictures(rhi::Device& device, std::span<const assets::HudSheet> sheets, std::uint32_t width, std::uint32_t height, const core::Clock& clock, CinematicFraming framing,
                    CharacterSkinPolicy characterSkinPolicy, render::AntiAliasing aa);
  ~CinematicPictures();

  // The first scene put on the GPU at once, all its copies submitted and its texels released (a tool or a test that has the scene made: the window's stages it behind the logo and calls `replaceScene`). `scene` must
  // outlive its time in place. Submit thread; throws rhi::Error for a device failure.
  void placeFirst(CinematicScene& scene);

  // Draws `frame` into `output` and gives it `finalUse`. Returns the fence value the GPU reaches after the picture. A frame of the 3D scene with no scene in place fails (it is put in place before the cinematic
  // is shown: `CinematicStage`); one whose scene's copies the GPU has not finished is a picture of nothing (the simulation does not wait for the GPU, as `RecorderSink`).
  core::Outcome<std::uint64_t> draw(const view::CinematicFrame& frame, rhi::Texture& output, std::uint32_t finalUse);

  render::FrameRecorder& recorder() { return recorder_; }

  // K10 cinematic parts: the scene's recorder draws in at most `parts` command lists, each submitted as soon as it is recorded (`FrameRecorder::setSceneParts`, the race's and the menus' rule and `--scene-parts`); the picture is the
  // same whatever the number. The pre-grade layer's own list goes first whatever it is. From the next picture.
  void setSceneParts(unsigned parts, std::uint32_t minWeight = render::kMinWeightPerPart) { recorder_.setSceneParts(parts, minWeight); }
  // The recorder's times of the last `draw` when it recorded a scene (the frame log's row of the picture reads them, through `ScreenPictures` and the sink); null when it was a card or a picture of nothing.
  const render::RecordTimes* lastSceneTimes() const { return drewScene_ ? &recorder_.lastTimes() : nullptr; }

  // The scene is dropped (docs/status/k8/memory.md P4): a scene of nothing in the recorder (`FrameRecorder::dropScene`) until `replaceScene`. The cards stay (their pictures are the pass's own copies). Submit thread.
  void dropScene();
  // `scene` (the first city, or loaded again after a drop: the same city) in place; the first one also makes the cards' pass over its pictures and puts its HUD sheets in place, its GPU part `staged` (made over `scene`'s frames; its copies submitted now, waiting for the ring's room when the slices before left more). `scene` must
  // outlive its time in place. Submit thread.
  void replaceScene(CinematicScene& scene, render::StagedScene& staged);
  bool hasScene() const { return scene_ != nullptr; }

  // The same in steps, so that the picture that is on screen meanwhile (the logo) is not stalled by 60 ms of work in one call (measured 2026-11-27: the first scene's HUD sheets 2 ms, the cards' pictures 15, the swap 1,
  // the pass of the character's skinning 9 and its check 7, in one tick of the logo: 16 pictures dropped at 240 Hz). What costs and needs no submit thread is made ahead on the loader's (`prepare`); each step left is
  // under about 2 ms. `beginReplace` takes what was prepared (empty: the steps make it themselves, as `replaceScene` does), each `stepReplace` does one piece and says whether the scene is in place; the scene and its
  // staged scene must outlive the steps. `abortReplace` drops a handover that is not done (the scene is to be freed). Submit thread, like `replaceScene`.
  struct ScenePrep {
    std::optional<render::PreparedPictures> cards;   // the cards' pictures (only for the first scene)
    CharacterSkinPrepared skin;                      // the skin pass the check will want
  };
  struct PrepHints {   // what the loader's thread may know of this object, copied on the drawing thread when the load starts
    bool cards = false;   // the cards' pass is not made yet
    CharacterSkinCacheView skinCache;
    unsigned frameSlots = 0;
    CharacterSkinPolicy policy = CharacterSkinPolicy::Auto;
  };
  PrepHints prepHints() const;
  // Any thread, with the hints taken before (`scene` is the caller's alone until it is handed over). Throws rhi::Error for a device failure.
  static ScenePrep prepare(rhi::Device& device, CinematicScene& scene, const PrepHints& hints);
  void beginReplace(CinematicScene& scene, render::StagedScene& staged, ScenePrep&& prep);
  bool stepReplace();
  bool replacing() const { return handover_ != nullptr; }
  void abortReplace();

 private:
  void makeCards(CinematicScene& scene, std::optional<render::PreparedPictures>&& prepared);   // the cards' pass over `scene`'s pictures (it has its own copies of them: the views keep only their sizes)
  struct Handover;

  rhi::Device& device_;
  CinematicScene* scene_;   // null while dropped, or before the first
  CharacterSkinCache skinCheck_;   // the verdict and the pass of the character's GPU skinning (character_skin_check.h): kept over scenes, as the cards are. Declared before the recorder, which borrows the pass: it is destroyed after it
  render::FrameRecorder recorder_;
  std::vector<render::PictureView> pictures_;   // the sizes of the set the card pass was made with (the card draw reads them; the texels are the pass's, not kept here)
  std::optional<render::ScreenRecorder> cards_;   // the cards' pictures: the pass that keeps the previous picture the bars read (made with the first scene)
  bool drewScene_ = false;   // the last `draw` recorded the scene (`lastSceneTimes`)
  CinematicFraming framing_ = CinematicFraming::Game;
  CharacterSkinPolicy characterSkinPolicy_ = CharacterSkinPolicy::Auto;
  std::unique_ptr<Handover> handover_;   // a `beginReplace` that is not done
};

}  // namespace kamata::host::live

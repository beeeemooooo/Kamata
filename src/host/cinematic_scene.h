#pragma once
// The opening cinematic's 3D picture (docs/behaviour/cinematic.md 3.4 and 3.5; register D873): the city of R5.ALL entry 896 as a scene of the renderer's own (the ten models' blocks one after the other, the sky,
// the textures played from the pack's chain, section 2), and the facts of a cinematic tick made into the frontend's `ViewFacts` (camera, the scene chunk's blocks, fog, depth of field) and a 2D layer (the bars and
// the flash). It is the one place that knows both the cinematic's frame and the frontend's facts; `render` and `ui` know neither. Reads the user's disc at load and keeps nothing of the game outside memory.
//
// What is drawn: the scene chunk's model, all of its blocks (the game's `0x23E668` takes its block list from a copy that no code of the cinematic selects by node: [assumed], docs/behaviour/cinematic.md 3.5), farthest
// first as the course pass walks them, and the sky, under the cinematic's fog (near 4000, far 50000, the words at `0x3030B0`) and the shot's depth of field. Drawn since D874, D875 and D877: the colour grade, the character and the two cars. Drawn since D879: the banner, the flare, the particles of shots 13 and 36 and shot 37's flash. The cards are drawn by `host::live::CinematicPictures` (the screen pass, `render::cinematicCardDraw`; D881). Not drawn: shot 37's ring particles.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/cinematic_textures.h"
#include "assets/game_files.h"
#include "core/outcome.h"
#include "host/character_skin_check_input.h"
#include "host/character_skin_data.h"
#include "host/cinematic_cars.h"
#include "host/cinematic_character.h"
#include "host/frame_builder.h"
#include "render/frontend/cinematic_layer.h"
#include "render/frontend/settings.h"
#include "render/picture_view.h"
#include "view/cinematic_frame.h"
#include "view/view_facts.h"

namespace kamata::host {

struct CinematicLoad;

class CinematicScene {
 public:
  // Reads the city (entry 896: the models, the skies and the texture chain), lifts them on `threads` threads and prepares the scene for pictures of `settings' size; the cinematic's 2D pictures are `loaded`'s. Fails, saying which part.
  // `compression`: the device's BC7 support and the store, for `settings.textureCompression` (the scene's last step, `FrameBuilder::compressTextures`); none: not here (a caller whose device is made after
  // the load compresses then, or nothing does).
  static core::Outcome<std::unique_ptr<CinematicScene>> load(assets::GameFiles& game, const CinematicLoad& loaded, const render::Settings& settings, unsigned threads,
                                                             const std::optional<TextureCompressionLoad>& compression);

  // The command stream of `frame`'s picture, or null for a tick with no 3D scene (a pre-roll tick, a card, the set-up: the caller draws black, or the bars alone). Valid until the next call. A new screen entry (the frame's
  // tick going back) and each shot start a cut, so no history crosses them. `fill` enlarges the letterboxed picture, the 3D and its 2D layers alike (render/frontend/screen_fill.h; none: the game's picture).
  core::Outcome<const render::CommandStream*> build(const view::CinematicFrame& frame, const render::ScreenFill& fill = {});

  // The pictures of the cards and the flare as the screen pass takes them (images of the set, by index; the views point into the scene and stay valid as long as it does).
  std::vector<render::PictureView> pictureViews() const;

  // The one thing the start-up check of the character's skinning (live/character_skin_check.h) takes of the scene: the poser, the static geometry, the GPU's data the load made (`makeCharacterSkinSource`: the loader's
  // thread pays for it; the data is null once the skin pass has taken it, or there is none: `error` says why) and the mode every tick is posed with, which the check sets (the CPU until it has passed).
  CharacterSkinCheckInput characterSkinCheck() { return {*character_, *frames_->scene().cinematic.character.geometry, skinSource_, skinning_}; }

  FrameBuilder& frames() { return *frames_; }
  const FrameBuilder& frames() const { return *frames_; }

 private:
  CinematicScene() = default;

  std::unique_ptr<FrameBuilder> frames_;
  std::array<std::uint16_t, 10> firstBlock_{};   // the scene chunk's first block in the scene's one list of blocks
  std::array<std::uint16_t, 10> blockCount_{};
  float fogRed_ = 0.0f, fogGreen_ = 0.0f, fogBlue_ = 0.0f;   // 0 to 1
  std::unique_ptr<view::ViewFacts> facts_;
  std::unique_ptr<CinematicCharacterPoser> character_;
  std::unique_ptr<CinematicCars> cars_;
  assets::CinematicTextures textures_;   // the load's pictures, kept for the card pass (the 2D layer's sheets are copies)
  render::CinematicLayerPictures pictures_;   // the banner's and the flare's pictures in the frame builder's sheets
  CharacterSkinSource skinSource_;
  CharacterSkinning skinning_ = CharacterSkinning::Cpu;
  render::CharacterTick characterTick_;   // the tick's character, refilled each tick (its table and parts are the stream's once the frame is built)
  std::uint32_t lastTick_ = 0;
  std::uint32_t entries_ = 0;   // the screen's entries seen: a cut of the whole picture
};

}  // namespace kamata::host

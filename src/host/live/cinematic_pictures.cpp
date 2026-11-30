#include "host/live/cinematic_pictures.h"

#include <cstdio>

#include "core/contract.h"
#include "host/live/character_skin_check.h"
#include "render/frontend/cinematic_card_draw.h"
#include "render/frontend/screen_fill.h"

namespace kamata::host::live {

CinematicPictures::CinematicPictures(rhi::Device& device, std::span<const assets::HudSheet> sheets, std::uint32_t width, std::uint32_t height, const core::Clock& clock, CinematicFraming framing, CharacterSkinPolicy characterSkinPolicy, render::AntiAliasing aa)
    : device_(device), scene_(nullptr), recorder_(device, render::sceneOfNothing(), sheets, width, height, clock, aa), framing_(framing), characterSkinPolicy_(characterSkinPolicy) {}

CinematicPictures::~CinematicPictures() = default;

void CinematicPictures::makeCards(CinematicScene& scene, std::optional<render::PreparedPictures>&& prepared) {
  pictures_ = scene.pictureViews();
  if (prepared.has_value() && prepared->size() == pictures_.size()) cards_.emplace(device_, std::move(*prepared), 2u);   // (made ahead on the loader's thread: only their copy list is made here)
  else cards_.emplace(device_, pictures_);
  for (render::PictureView& picture : pictures_) picture.rgba = {};   // the card pass has its own copies; the sizes stay (the scene may be dropped: P4)
}

void CinematicPictures::placeFirst(CinematicScene& scene) {
  render::StagedScene staged(device_, scene.frames().scene());
  replaceScene(scene, staged);   // every copy submitted
  scene.frames().releaseTexels();
}

void CinematicPictures::dropScene() {
  recorder_.dropScene();
  scene_ = nullptr;
}

// A handover's state: the steps in order, what each needs of the one before, and what is left of the loader's preparation.
struct CinematicPictures::Handover {
  enum class Step : std::uint8_t { Sheets, Cards, Swap, SkinStart, SkinFrames };
  Handover(CinematicScene& s, render::StagedScene& st, ScenePrep&& p) : scene(s), staged(st), prep(std::move(p)) {}
  CinematicScene& scene;
  render::StagedScene& staged;
  ScenePrep prep;
  Step step = Step::Sheets;
  bool swapped = false;   // the recorder holds the scene
  std::optional<CharacterSkinCheckRun> skin;
};

void CinematicPictures::replaceScene(CinematicScene& scene, render::StagedScene& staged) {
  beginReplace(scene, staged, {});
  try {
    while (!stepReplace()) {}
  } catch (...) {
    abortReplace();   // (the staged scene is the caller's and goes with the throw)
    throw;
  }
}

CinematicPictures::PrepHints CinematicPictures::prepHints() const {
  PrepHints hints;
  hints.cards = !cards_.has_value();
  hints.skinCache = viewOf(skinCheck_);
  hints.frameSlots = recorder_.frameSlots();
  hints.policy = characterSkinPolicy_;
  return hints;
}

CinematicPictures::ScenePrep CinematicPictures::prepare(rhi::Device& device, CinematicScene& scene, const PrepHints& hints) {
  ScenePrep prep;
  if (hints.cards) prep.cards = render::preparePictures(device, scene.pictureViews(), "screen image");
  prep.skin = prepareCharacterSkinPass(device, scene.characterSkinCheck().source, hints.frameSlots, hints.policy, hints.skinCache);
  return prep;
}

void CinematicPictures::beginReplace(CinematicScene& scene, render::StagedScene& staged, ScenePrep&& prep) {
  if (handover_) core::contractViolation("CinematicPictures::beginReplace: a handover is not done");
  handover_ = std::make_unique<Handover>(scene, staged, std::move(prep));
}

// One piece of the swap. The first scene's HUD sheets and cards come first (the banner's and the flare's pictures are in the sheets; the cards' pass copies the scene's card pictures), then the swap (the copies left, if any,
// submitted now), then the check of the character's skinning, a frame a step, which decides last whether the GPU skins it (the CPU does until then).
bool CinematicPictures::stepReplace() {
  if (!handover_) return true;
  Handover& h = *handover_;
  using Step = Handover::Step;
  for (;;) {   // (a step with nothing to do goes on to the next in the same call: the later scenes have their cards already)
    switch (h.step) {
      case Step::Sheets:
        h.step = Step::Cards;
        if (cards_) continue;
        recorder_.useHudSheets(recorder_.makeHudSheets(h.scene.frames().hudArt().sheets));
        return false;
      case Step::Cards:
        h.step = Step::Swap;
        if (!cards_) {
          makeCards(h.scene, std::move(h.prep.cards));
          h.prep.cards.reset();
          return false;
        }
        h.prep.cards.reset();
        continue;
      case Step::Swap:
        recorder_.replaceScene(h.staged);
        scene_ = &h.scene;
        h.swapped = true;
        h.step = Step::SkinStart;
        return false;
      case Step::SkinStart:
        h.skin.emplace(device_, h.scene.characterSkinCheck(), recorder_.frameSlots(), characterSkinPolicy_, skinCheck_, std::move(h.prep.skin));
        h.step = Step::SkinFrames;
        if (h.skin->done()) continue;   // (a kept verdict, the CPU's policy: nothing to compare)
        return false;
      case Step::SkinFrames:
        h.skin->step();
        if (!h.skin->done()) return false;
        {
          const CharacterSkinChoice& choice = h.skin->choice();
          recorder_.setCharacterSkin(choice.gpu ? choice.pass : nullptr);
          std::printf("%s\n", choice.why.c_str());
        }
        handover_.reset();
        return true;
    }
  }
}

void CinematicPictures::abortReplace() {
  if (!handover_) return;
  const bool swapped = handover_->swapped;
  handover_.reset();
  if (swapped) dropScene();   // (the scene is to be freed: the recorder must not hold it)
}

core::Outcome<std::uint64_t> CinematicPictures::draw(const view::CinematicFrame& frame, rhi::Texture& output, std::uint32_t finalUse) {
  using Result = core::Outcome<std::uint64_t>;
  drewScene_ = false;

  // The band between the cinematic's two bars (lines 46 to 406 of the 448).
  const render::ScreenFill fill =
      framing_ == CinematicFraming::FillOutput ? render::letterboxFillOf(output.width(), output.height(), view::kCinematicBars[0].bottomLine, view::kCinematicBars[1].topLine) : render::ScreenFill{};
  if (frame.shotKind == view::CinematicShot::Card && !frame.cardPrimitives.empty()) {
    const auto list = render::cinematicCardDraw(frame, pictures_);
    if (!list.ok()) return Result::failure("the card: " + list.error);
    if (!cards_) return Result::failure("the cinematic's cards are not in place");
    return cards_->draw(list.value, output, finalUse, fill);
  }
  if (scene_ == nullptr) return Result::failure("the cinematic's scene is not in place");
  CinematicScene& scene = *scene_;
  if (scene.frames().settings().renderWidth != recorder_.width() || scene.frames().settings().renderHeight != recorder_.height()) scene.frames().setRenderSize(recorder_.width(), recorder_.height());   // the window was resized
  const auto stream = scene.build(frame, fill);
  if (!stream.ok()) return Result::failure(stream.error);
  if (stream.value == nullptr || !recorder_.sceneReady()) return recorder_.recordBlank(output, finalUse);
  const auto fence = recorder_.record(*stream.value, output, finalUse);
  drewScene_ = fence.ok();
  return fence;
}

}  // namespace kamata::host::live

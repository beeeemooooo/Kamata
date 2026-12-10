#include "host/cinematic_scene.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_city.h"
#include "assets/cinematic_pictures.h"
#include "assets/cinematic_words.h"
#include "assets/geometry/course_redraw_texture.h"
#include "assets/geometry/course_texture_requests.h"
#include "assets/hud/hud_art.h"
#include "assets/render_assets.h"
#include "assets/render_assets_build.h"
#include "host/cinematic_plan.h"
#include "assets/texture/cpu_texture.h"
#include "assets/texture/course_textures.h"
#include "render/frontend/cinematic_layer.h"
#include "render/frontend/command_stream.h"
#include "sim/draw_select_fog.h"

namespace kamata::host {

namespace {

namespace geo = assets::geometry;

// The scene draw `0x23E668` sets the fog's distances to the literals 4000 and 50000 (`0x334D7C`, `0x334D9C`), its colour from the words at `0x3030B0`.
constexpr std::int32_t kFogNear = 4000, kFogFar = 50000;

// A cut is the screen's entry and the shot together: an entry spans this many shot numbers.
constexpr std::uint32_t kShotsPerEntry = 64;
static_assert(ui::kCinematicShotSlots <= kShotsPerEntry, "a shot number must fit in an entry's span");

// The smoke's pictures the scene always carries (the cars' and the race's effects: nothing of the cinematic draws them): one transparent texel each, so that no texture of the scene is empty.
assets::RenderTexture onePixel() {
  assets::RenderTexture texture;
  texture.width = texture.height = 1;
  texture.levels.push_back({0u});
  return texture;
}

// The cinematic's 2D pictures as the frame builder's sheets (`kFirstHudTexture` plus the sheet, in the order the sheets are pushed): the banner (section 0x93), then the pictures of the load's set the layer reads (the flare's and the rings'), in their index order. The
// game draws the flare with the fixed-alpha blend `Cs * FIX + Cd`, which ignores the picture's alpha, so the sheets the plan's flare names are opaque.
core::Status addLayerPictures(std::span<const std::uint8_t> pack, const CinematicLoad& loaded, assets::HudArt& art, render::CinematicLayerPictures& pictures) {
  const auto banner = assets::readCinematicBanner(pack);
  if (!banner.ok()) return core::failed("the banner: " + banner.error);
  if (banner.value.pictures.size() != 1) return core::failed("the banner chain holds " + std::to_string(banner.value.pictures.size()) + " pictures, not 1");
  const auto push = [&](assets::HudSheet sheet) {
    art.sheets.push_back(std::move(sheet));
    return render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + static_cast<std::uint32_t>(art.sheets.size() - 1)};
  };
  assets::HudSheet bannerSheet;
  bannerSheet.width = banner.value.pictures[0].texture.width;
  bannerSheet.height = banner.value.pictures[0].texture.height;
  bannerSheet.rgba = assets::toRgba8(banner.value.pictures[0].texture);
  pictures.banner = push(std::move(bannerSheet));
  // Only the pictures the 2D layer reads are sheets (the flare's and the rings'); the cards' pictures are the screen pass's own, so the other indices map to no texture.
  const auto& flare = loaded.plan.flare.pictures;
  for (std::size_t i = 0; i < loaded.pictures.pictures.size(); ++i) {
    const bool flareOne = std::find(flare.begin(), flare.end(), static_cast<std::uint16_t>(i)) != flare.end();
    if (!flareOne && i != loaded.plan.ringPicture) {
      pictures.pictures.push_back(render::kNoTexture);
      continue;
    }
    const assets::CinematicTexture& texture = loaded.pictures.pictures[i];
    assets::HudSheet sheet;
    sheet.width = texture.width;
    sheet.height = texture.height;
    sheet.rgba = texture.rgba;
    if (flareOne) {
      for (std::size_t k = 3; k < sheet.rgba.size(); k += 4) sheet.rgba[k] = 255;
    }
    pictures.pictures.push_back(push(std::move(sheet)));
  }
  return core::done();
}

}  // namespace

core::Outcome<std::unique_ptr<CinematicScene>> CinematicScene::load(assets::GameFiles& game, const CinematicLoad& loaded, const render::Settings& settings, unsigned threads, const std::optional<TextureCompressionLoad>& compression) {
  using Result = core::Outcome<std::unique_ptr<CinematicScene>>;
  const assets::ReleaseInfo& release = game.release();
  auto bytes = assets::readWholeFile(game.files(), release.bootExecutable);
  if (!bytes.ok()) return Result::failure(bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure(image.error);
  const auto words = assets::readCinematicWords(image.value, release);
  if (!words.ok()) return Result::failure(words.error);

  const auto pack = game.archive().readUnpacked(release.cinematic.cityEntry);
  if (!pack.ok()) return Result::failure("the city's pack: " + pack.error);
  const auto sections = assets::splitCinematicCity(pack.value);
  if (!sections.ok()) return Result::failure("the city's pack: " + sections.error);
  auto city = assets::liftCinematicCity(sections.value, threads);
  if (!city.ok()) return Result::failure("the city: " + city.error);

  std::unique_ptr<CinematicScene> scene(new CinematicScene());
  assets::RenderAssets assets;
  for (std::uint32_t chunk = 0; chunk < assets::kCinematicScenes; ++chunk) {
    std::vector<geo::CourseBlock>& blocks = city.value.scenes[chunk].model.blocks;
    scene->firstBlock_[chunk] = static_cast<std::uint16_t>(assets.course.geometry.blocks.size());
    scene->blockCount_[chunk] = static_cast<std::uint16_t>(blocks.size());
    for (geo::CourseBlock& block : blocks) assets.course.geometry.blocks.push_back(std::move(block));
  }
  assets.course.geometry.sky = std::move(city.value.scenes[0].sky);   // the ten skies are the same bytes (docs/formats/CINEMATIC.md 3.4)

  // The textures: every key the blocks name, played from the pack's chain (section 2, sent by the script's first step).
  const auto textureRequests = geo::courseTextureRequests(assets.course.geometry);
  if (!textureRequests.ok()) return Result::failure("the city's texture requests: " + textureRequests.error);
  const auto redraw = geo::readRedrawTexture(game.files(), release, geo::RedrawSite::Cinematic);
  if (!redraw.ok()) return Result::failure("the redraw texture: " + redraw.error);
  std::vector<geo::TextureRequest> asked = textureRequests.value.requests;
  asked.push_back({redraw.value, 0});
  assets.course.redrawTexture = redraw.value;
  const std::span<const std::uint8_t> chains[] = {sections.value.textureChain};
  auto textures = assets::liftCourseTextures(chains, asked, threads);
  if (!textures.ok()) return Result::failure("the city's textures: " + textures.error);
  assets.courseTextures = std::move(textures.value);   // indexed: the renderer expands each in the rectangle its draws sample (docs/status/k8/memory.md P1)
  assets.smoke.mask = assets.smoke.layerOne = assets.smoke.layerTwo = onePixel();
  const auto effects = assets::readEffectWords(image.value, release);   // the particles are drawn as the race's sparks (the sparks' distance limits read the reference focal length)
  if (!effects.ok()) return Result::failure("the effects' constants: " + effects.error);
  assets.effects = effects.value;
  if (const core::Status sky = assets::addRenderReflectionSky(game, release.reflection.firstEntry, assets); !sky.ok()) return Result::failure("the cars' reflection sky: " + sky.error);   // the cinematic builds no strips (cinematic.md 3.8)

  // The character: its pack's parts and the pictures and modes of its passes (the scene holds their materials; the poser skins the parts each tick).
  const auto characterPack = game.archive().readUnpacked(release.cinematic.characterEntry);
  if (!characterPack.ok()) return Result::failure("the character's pack: " + characterPack.error);
  auto character = assets::readCinematicCharacter(characterPack.value);
  if (!character.ok()) return Result::failure("the character: " + character.error);
  auto characterDraw = assets::readCinematicCharacterDraw(characterPack.value, character.value, image.value, release);
  if (!characterDraw.ok()) return Result::failure("the character's draw: " + characterDraw.error);
  assets.characterDraw = characterDraw.value;

  // The two cars: the race's own car assets for models 8 and 4 painted as the set-up paints them (set-up cases 3 and 4), and the light they are lit with (case 2).
  const auto requests = CinematicCars::requests();
  if (const core::Status cars = assets::addRenderCars(game, image.value, nullptr, requests, threads, assets); !cars.ok()) return Result::failure("the cars: " + cars.error);
  auto carFacts = CinematicCars::make(game, image.value, std::move(city.value.nodes));
  if (!carFacts.ok()) return Result::failure(carFacts.error);
  scene->cars_ = std::move(carFacts.value);
  scene->textures_ = loaded.pictures;

  assets::HudArt art;
  if (const core::Status layer = addLayerPictures(characterPack.value, loaded, art, scene->pictures_); !layer.ok()) return Result::failure(layer.error);
  auto frames = FrameBuilder::make(assets, std::move(art), settings, render::MipRule::FirstLevel, false, &character.value);   // (the parts are lent for the call: the static rows are made from them; then the poser takes them)   // the cinematic reads its course pictures at the first level (D970)
  if (!frames.ok()) return Result::failure(frames.error);
  scene->frames_ = std::move(frames.value);
  scene->skinSource_ = makeCharacterSkinSource(character.value, *scene->frames_->scene().cinematic.character.geometry);   // before the poser takes the parts; why there is none is kept (`characterSkinSource`)
  auto poser = CinematicCharacterPoser::make(std::move(character.value), std::move(characterDraw.value), scene->frames_->scene().cinematic.character);
  if (!poser.ok()) return Result::failure(poser.error);
  scene->character_ = std::move(poser.value);
  scene->fogRed_ = static_cast<float>(words.value.fogColour[0]) / 255.0f;
  scene->fogGreen_ = static_cast<float>(words.value.fogColour[1]) / 255.0f;
  scene->fogBlue_ = static_cast<float>(words.value.fogColour[2]) / 255.0f;
  scene->facts_ = std::make_unique<view::ViewFacts>();
  if (compression) scene->frames_->compressTextures(*compression);   // last: nothing above reads the scene's texels after the builder is made
  return Result::success(std::move(scene));
}

core::Outcome<const render::CommandStream*> CinematicScene::build(const view::CinematicFrame& frame, const render::ScreenFill& fill) {
  if (frame.tick < lastTick_) ++entries_;   // a new entry of the screen: the picture jumped
  lastTick_ = frame.tick;
  if (!frame.scene || frame.sceneChunk >= firstBlock_.size()) return core::Outcome<const render::CommandStream*>::success(nullptr);

  view::ViewFacts& facts = *facts_;
  facts.camera = frame.camera;
  facts.camera.cut = entries_ * kShotsPerEntry + frame.shot;   // every shot starts a new picture: no history crosses a cut
  facts.sceneCut = entries_;
  facts.course.blockCount = blockCount_[frame.sceneChunk];
  for (std::uint16_t i = 0; i < facts.course.blockCount; ++i) facts.course.blocks[i] = {static_cast<std::uint16_t>(firstBlock_[frame.sceneChunk] + i), 0};
  sim::Fog fog;
  fog.nearWord = kFogNear;
  fog.farWord = kFogFar;
  facts.fog.nearDistance = static_cast<float>(kFogNear);
  facts.fog.farDistance = static_cast<float>(kFogFar);
  facts.fog.rampStart = sim::fogRampStart(fog, frame.lens);
  facts.fog.colour = {fogRed_, fogGreen_, fogBlue_};
  cars_->apply(frame, facts);
  facts.depthOfField = frame.depthOfField;
  facts.grade = frame.grade;   // the grade runs in every main tick, with the scene
  facts.grade.on = true;
  facts.grade.flashAdd = static_cast<float>(frame.flashStrength) / render::kGameAlphaOne;   // the flashes are before the grade in the game's draw order and in the oracle's frames (cinematic.md 3.6)
  facts.grade.flashMix = static_cast<float>(frame.ringFlashAlpha) / render::kGameAlphaOne;
  const float aspect = static_cast<float>(frames_->settings().renderWidth) / static_cast<float>(frames_->settings().renderHeight);
  if (auto s = character_->pose(frame, characterTick_, skinning_); !s.ok()) return core::Outcome<const render::CommandStream*>::failure("the character: " + s.error);
  frames_->setScreenFill(fill);
  const render::Layer2d preGrade = render::cinematicPreGradeLayer(frame, aspect, pictures_, fill);
  return frames_->build(facts, facts, 1.0f, render::cinematicLayer(frame, aspect, pictures_, fill), frame.character.present ? &characterTick_ : nullptr, preGrade.quads.empty() ? nullptr : &preGrade, nullptr, nullptr,
                        frame.particles.empty() ? nullptr : &frame.particles);   // the particles are the scene's sparks: the cars hide them
}

std::vector<render::PictureView> CinematicScene::pictureViews() const {
  std::vector<render::PictureView> views;
  views.reserve(textures_.pictures.size());
  for (const assets::CinematicTexture& t : textures_.pictures) views.push_back({t.width, t.height, t.rgba});
  return views;
}

}  // namespace kamata::host

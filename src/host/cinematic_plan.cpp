#include "host/cinematic_plan.h"

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_character.h"
#include "assets/cinematic_character_shots.h"
#include "assets/cinematic_script.h"
#include "assets/cinematic_shots.h"
#include "assets/cinematic_words.h"
#include "load/camera_constants_load.h"

namespace kamata::host {
namespace {

constexpr float kNearDistance = 1.0f;   // the cinematic's near plane: the projection block's word (observed in the oracle, 0x220A90 reads it) and the literal 0x240CA0 gives the depth of field

constexpr float kParticleProjectionXScale = 1.0f;   // the projection block's x scale when the particles run (observed in the oracle's clip matrix, docs/behaviour/cinematic.md 4.4); its y scale is the race's word

ui::CinematicOp opOf(assets::CinematicOp op) { return static_cast<ui::CinematicOp>(static_cast<std::uint8_t>(op)); }

ui::CinematicCardPicture cardPictureOf(const assets::CinematicCardPicture& p) { return {p.picture, p.u, p.v, p.du, p.dv, p.left, p.top, p.cx, p.cy, p.threshold}; }

std::vector<ui::CinematicCardPicture> cardPicturesOf(const std::vector<assets::CinematicCardPicture>& list) {
  std::vector<ui::CinematicCardPicture> out;
  out.reserve(list.size());
  for (const assets::CinematicCardPicture& p : list) out.push_back(cardPictureOf(p));
  return out;
}

// The cards' words and tables, field for field (the registers are gone: `picture` is the index the resolver gave).
ui::CinematicCardsPlan cardsPlanOf(const assets::CinematicCards& cards) {
  const assets::CinematicCardWords& w = cards.words;
  ui::CinematicCardsPlan out;
  ui::CinematicCardWords& o = out.words;
  o.waveSlope = w.waveSlope;
  o.waveLimit = w.waveLimit;
  o.waveDamp = w.waveDamp;
  o.cosineRate = w.cosineRate;
  o.farPlane = w.farPlane;
  o.depthMax = w.depthMax;
  o.gridTop = w.gridTop;
  o.columnStep = w.columnStep;
  o.rowStep = w.rowStep;
  o.card0ScaleRate = w.card0ScaleRate;
  o.card0Offset = w.card0Offset;
  o.card1BlendRate = w.card1BlendRate;
  o.card1OffsetRate = w.card1OffsetRate;
  o.card1Scale = w.card1Scale;
  o.card2BlendRate = w.card2BlendRate;
  o.card2OffsetRate = w.card2OffsetRate;
  o.card2Scale = w.card2Scale;
  o.card3BlendRate = w.card3BlendRate;
  o.card3OffsetRate = w.card3OffsetRate;
  o.card4ScaleRate = w.card4ScaleRate;
  o.card4Offset = w.card4Offset;
  for (std::size_t i = 0; i < w.looks.size(); ++i) o.looks[i] = {w.looks[i].rise, w.looks[i].fall, w.looks[i].growRate};
  o.waveRate = w.waveRate;
  o.waveHeightBase = w.waveHeightBase;
  o.waveScaleExtra = w.waveScaleExtra;
  o.waveHeightScale = w.waveHeightScale;
  o.sizeTable = w.sizeTable;
  for (std::size_t card = 0; card < cards.tables.size(); ++card) {
    const assets::CinematicCardTable& t = cards.tables[card];
    out.tables[card] = {cardPicturesOf(t.coming), cardPictureOf(t.grid), cardPicturesOf(t.flying), cardPicturesOf(t.settled)};
  }
  return out;
}

// The shot rules, with the camera tracks' rows of the shots that are camera shots.
void fillShotPlans(ui::CinematicPlan& plan, const assets::CinematicCameras& cameras) {
  for (std::uint32_t n = 0; n < assets::kCinematicShotSlots; ++n) {
    const assets::CinematicShotRule& rule = assets::cinematicShotRule(n);
    ui::CinematicShotPlan& out = plan.shots[n];
    out.preroll = rule.preroll;
    out.cars = rule.cars;
    out.flashDecay = rule.flashDecay;
    if (rule.kind == assets::CinematicShotKind::Camera) {
      out.kind = ui::CinematicShotKind::Camera;
      for (const assets::CinematicCameraRow& r : cameras.track(rule.section).rows) out.rows.push_back({r.eye, r.lens, r.target, r.reference});
    } else if (rule.kind == assets::CinematicShotKind::Card) {
      out.kind = ui::CinematicShotKind::Card;
      out.card = static_cast<std::uint8_t>(rule.section - assets::kCardFirstSection);
    }
  }
}

// The per-view shot tables: the depth of field and the grade of every shot in every view.
void fillViewPlans(ui::CinematicPlan& plan, const assets::CinematicShots& shots) {
  for (std::uint32_t v = 0; v < assets::kCinematicViews; ++v) {
    for (std::uint32_t n = 0; n < assets::kCinematicShotSlots; ++n) {
      const assets::CinematicShotTables& t = shots.at(v, n);
      ui::CinematicShotView& out = plan.views[v][n];
      out.present = t.present;
      out.rectangle = t.depthOfField.rectangle;
      out.roundTrips = static_cast<std::uint8_t>(t.depthOfField.roundTrips);
      out.gain = t.grade.gain;
      out.blend = t.grade.blend;
      out.curveA = t.grade.curveA;
      out.curveB = t.grade.curveB;
    }
  }
}

// The character shots: the rule of each slot with its tables.
void fillCharacterPlans(ui::CinematicPlan& plan, const assets::CinematicCharacterShots& characters) {
  for (std::uint32_t n = 0; n < assets::kCinematicShotSlots; ++n) {
    const assets::CharacterShotRule& rule = assets::characterShotRule(n);
    const assets::CharacterShotTables& t = characters.at(n);
    ui::CharacterShotPlan& out = plan.characters[n];
    out.character = rule.character;
    out.animation = rule.animation;
    out.keyAnimation = rule.keyAnimation;
    out.extraPassesOff = rule.extraPassesOff;
    out.shadow = rule.shadow;
    out.hideLaterAt = rule.hideLaterAt;
    out.cars = {rule.carA, rule.carB};
    for (std::size_t i = 0; i < out.hide.size(); ++i) {
      out.hide[i] = static_cast<std::uint8_t>(t.hide[i]);
      out.hideLater[i] = static_cast<std::uint8_t>(t.hideLater[i]);
    }
    out.placement = t.placement;
    out.hasLight = t.hasLight;
    out.light = t.light;
    out.hasPhases = t.hasPhases;
    out.phases = t.phases;
  }
}

// The car's skeleton (rest offsets, hierarchy) and its animations (rotations with translations).
void fillCarRig(ui::CinematicPlan& plan, const assets::CinematicCharacter& rigs) {
  plan.carRig.skeleton.parent = rigs.carHierarchy.parent;
  plan.carRig.skeleton.offsetFromTrack = rigs.carHierarchy.offsetFromTrack;
  for (const auto& o : rigs.carRestOffsets) {
    plan.carRig.skeleton.restOffset.push_back({o[0], o[1], o[2], o[3]});
    plan.carRig.skeleton.restPosition.push_back({});   // `0x230CC0` has no rest-position term
  }
  for (std::size_t k = 0; k < rigs.carRotations.size() && k < rigs.carTranslations.size(); ++k) {
    ui::RigAnimation a;
    a.bones = rigs.carRotations[k].bones;
    a.frames = rigs.carRotations[k].frames;
    a.angles = rigs.carRotations[k].angles;
    a.entries = rigs.carTranslations[k].entries;
    a.offsets = rigs.carTranslations[k].offsets;
    plan.carRig.animations.push_back(std::move(a));
  }
}

}  // namespace

core::Outcome<CinematicLoad> cinematicLoadOf(assets::GameFiles& game) {
  using Result = core::Outcome<CinematicLoad>;
  const assets::ReleaseInfo& release = game.release();
  auto bytes = assets::readWholeFile(game.files(), release.bootExecutable);
  if (!bytes.ok()) return Result::failure(bytes.error);
  auto image = assets::ExecutableImage::parse(std::move(bytes.value));
  if (!image.ok()) return Result::failure(image.error);
  const auto script = assets::readCinematicScript(image.value, release);
  if (!script.ok()) return Result::failure(script.error);
  const auto shots = assets::readCinematicShots(image.value, release);
  if (!shots.ok()) return Result::failure(shots.error);
  auto words = assets::readCinematicWords(image.value, release);
  if (!words.ok()) return Result::failure(words.error);
  const auto characters = assets::readCinematicCharacterShots(image.value, release);
  if (!characters.ok()) return Result::failure(characters.error);
  const auto camera = load::loadCameraConstants(image.value);
  if (!camera.ok()) return Result::failure(camera.error);
  const auto pack = game.archive().readUnpacked(release.cinematic.characterEntry);
  if (!pack.ok()) return Result::failure(pack.error);
  const auto cameras = assets::readCinematicCameras(pack.value);
  if (!cameras.ok()) return Result::failure(cameras.error);

  const auto character = assets::readCinematicCharacter(pack.value);
  if (!character.ok()) return Result::failure(character.error);

  // The one route from a texture register to a picture: the cards' and the flare's chains are played once, here, and nothing of the registers goes into the plan.
  assets::CinematicTextureResolver resolver(pack.value);
  if (const core::Status resolved = assets::resolveCinematicWords(words.value, resolver); !resolved.ok()) return Result::failure(resolved.error);

  ui::CinematicPlan plan;
  for (const assets::CinematicStep& s : script.value.steps) plan.steps.push_back({opOf(s.op), s.arg});
  fillShotPlans(plan, cameras.value);
  for (std::size_t i = 0; i < plan.cardTicks.size(); ++i) plan.cardTicks[i] = static_cast<std::uint16_t>(assets::kCinematicCardTicks[i]);
  fillViewPlans(plan, shots.value);
  fillCharacterPlans(plan, characters.value);
  fillCarRig(plan, character.value);
  plan.constants = {words.value.projectionXScale, words.value.projectionYScale, kNearDistance, camera.value.farDistance, words.value.ringAngleScale, words.value.ringOffsetY, words.value.ringFlashStep, words.value.ringProjectionY};
  plan.flare.light = words.value.flareLight;
  plan.flare.colours = words.value.flareColours;
  plan.flare.pictures = words.value.flarePictures;
  plan.ringPicture = words.value.ringPicture;
  plan.cards = cardsPlanOf(words.value.cards);
  const auto& pw = words.value.particleWords;
  plan.constants.particles = {pw[0], pw[1], pw[2], pw[3], pw[4], pw[5], kParticleProjectionXScale, camera.value.projectionYScale};
  return Result::success({std::move(plan), resolver.take()});
}

core::Outcome<ui::CinematicPlan> cinematicPlanOf(assets::GameFiles& game) {
  auto loaded = cinematicLoadOf(game);
  if (!loaded.ok()) return core::Outcome<ui::CinematicPlan>::failure(loaded.error);
  return core::Outcome<ui::CinematicPlan>::success(std::move(loaded.value.plan));
}

}  // namespace kamata::host

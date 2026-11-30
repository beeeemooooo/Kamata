#include "ui/cinematic/cinematic_machine.h"

#include <algorithm>
#include <string>

#include "ui/cinematic/car_rig.h"
#include "ui/cinematic/cinematic_camera.h"
#include "ui/cinematic/cinematic_effects.h"

namespace kamata::ui {
namespace {

constexpr std::uint8_t kSetupStreamCase = 4;   // `0x23DF50` case 4 prepares the stream, case 5 polls it
constexpr std::uint8_t kSetupPollCase = 5;
constexpr std::uint16_t kFlagsThreeD = 3;      // `0x23E3C8`: `flags & 3` runs `0x233240`
constexpr std::uint16_t kFlagsCars = 2;        // `flags & 2` draws the cars
constexpr std::uint16_t kFlagsCard = 8;        // `flags & 8` runs `0x235F00`
constexpr float kFlashStart = 127.0f;          // `0x42FE0000`, stored in `0x334F54` by the shots that flash
constexpr float kFlashFloor = 0.5f;            // the step never falls below it (`0x23CC88`)

}  // namespace

core::Status checkCinematicPlan(const CinematicPlan& plan) {
  if (plan.steps.empty() || plan.steps.back().op != CinematicOp::End) return core::failed("the cinematic's script does not end with End");
  bool pending = false;
  for (std::size_t i = 0; i < plan.steps.size(); ++i) {
    const CinematicStep& step = plan.steps[i];
    const std::string where = "script step " + std::to_string(i) + ": ";
    switch (step.op) {
      case CinematicOp::SelectScene:
        if (step.arg >= 10) return core::failed(where + "scene chunk " + std::to_string(step.arg) + " is past the ten");
        break;
      case CinematicOp::Shot: {
        if (pending || step.arg >= kCinematicShotSlots) return core::failed(where + "a shot out of place or out of range");
        const CinematicShotPlan& shot = plan.shots[step.arg];
        if (shot.kind == CinematicShotKind::None) return core::failed(where + "shot " + std::to_string(step.arg) + " has no case");
        if (shot.kind == CinematicShotKind::Camera) {
          if (shot.rows.empty()) return core::failed(where + "a camera shot with no rows");
          for (const auto& view : plan.views) {
            if (!view[step.arg].present) return core::failed(where + "a camera shot with no depth-of-field and grade record in a view");
          }
        } else if (shot.card >= kCinematicCards || plan.cardTicks[shot.card] == 0) {
          return core::failed(where + "a card with no length");
        } else if (!cinematicCardTablesComplete(plan.cards, shot.card)) {
          return core::failed(where + "a card with no tables of pictures");
        }
        pending = true;
        break;
      }
      case CinematicOp::Wait:
        if (!pending) return core::failed(where + "a wait with no shot");
        pending = false;
        break;
      case CinematicOp::End:
        if (pending) return core::failed(where + "the script ends inside a shot");
        break;
      default: break;
    }
  }
  return core::done();
}

CinematicTick CinematicMachine::step(const CinematicInput& input, CinematicServices& services) {
  CinematicTick tick;
  view::CinematicFrame& frame = tick.frame;
  frame.tick = ticks_++;
  frame.view = view_;
  if (ended_) {
    frame.phase = view::CinematicPhase::Ended;
    frame.exit = view::CinematicExit::Title;
    return tick;
  }
  if (!scripting_) {   // the set-up: one case of `0x23DF50` a tick; the last polls the stream until it is ready, then the script starts in the next tick
    frame.phase = view::CinematicPhase::Setup;
    if (setupCase_ == kSetupStreamCase) frame.sounds.push_back(view::CinematicSound::PrepareStream);
    if (setupCase_ < kSetupPollCase) {
      ++setupCase_;
    } else if (services.streamReady()) {
      frame.sounds.push_back(view::CinematicSound::StartStream);
      scripting_ = true;
    }
    return tick;
  }
  frame.phase = view::CinematicPhase::Script;
  if (input.start) {   // tested at the top of the step, before anything else: it ends the cinematic in this tick
    finish(frame);
    return tick;
  }
  if (!shotRunning_) {
    runScript(frame);
    if (ended_) return tick;
  }
  frame.shot = shot_;
  frame.shotKind = kind_;
  frame.shotTick = shotTick_;
  frame.flags = flags_;
  frame.sceneChunk = scene_;
  frame.card = cardNumber_;
  frame.cardCounter = static_cast<std::uint16_t>(card_);
  if ((flags_ & kFlagsThreeD) != 0 && kind_ == view::CinematicShot::Camera) threeDTick(input, services, tick);
  if ((flags_ & kFlagsCars) != 0) frame.cars = cars_;
  if ((flags_ & kFlagsCard) != 0 && kind_ == view::CinematicShot::Card) cardTick();
  frame.view = view_;
  ++shotTick_;
  if (shotEnded_) {   // `0x23E3C8`'s last test: a non-zero `0x334E90` sends the next tick to the script
    shotRunning_ = false;
    shotEnded_ = false;
  }
  return tick;
}

void CinematicMachine::runScript(view::CinematicFrame& frame) {
  for (;;) {
    const CinematicStep& step = plan_.steps[position_];
    switch (step.op) {
      case CinematicOp::SendChain:
      case CinematicOp::SendChainAlt:
        frame.chains.push_back(static_cast<std::uint8_t>(step.arg));
        ++position_;
        break;
      case CinematicOp::SelectScene:
        scene_ = static_cast<std::uint8_t>(step.arg);
        ++position_;
        break;
      case CinematicOp::SetFlags:
        flags_ = step.arg;
        ++position_;
        break;
      case CinematicOp::Shot:
        startShot(static_cast<std::uint8_t>(step.arg));
        ++position_;
        break;
      case CinematicOp::Wait:
        ++position_;
        shotRunning_ = true;
        return;
      case CinematicOp::End:
        finish(frame);
        return;
    }
  }
}

// `0x234300`: the shot's words. The view's tables are the machine's reading of `plan_.views[view_]` at each tick (the game copies them at the shot's start and again when the view changes: the same values).
void CinematicMachine::startShot(std::uint8_t shot) {
  const CinematicShotPlan& rule = plan_.shots[shot];
  shot_ = shot;
  kind_ = rule.kind == CinematicShotKind::Camera ? view::CinematicShot::Camera : view::CinematicShot::Card;
  shotTick_ = 0;
  preroll_ = rule.preroll;
  row_ = 0;
  card_ = 0;
  cars_ = rule.cars;
  cardNumber_ = rule.card;
  shotEnded_ = false;
  if (shot == kParticleShotA || shot == kParticleShotB) particles_.reset();   // `0x234300` calls `0x2A2C18` in these two shots' cases
  if (rule.flashDecay != 0) {
    flashLevel_ = kFlashStart;
    flashStep_ = static_cast<float>(rule.flashDecay);
  }
}

// `0x233240`: a pre-roll tick draws the bars and counts down; a main tick takes the pad's view keys, the camera's next row, and draws the grade, the depth of field and the flash.
void CinematicMachine::threeDTick(const CinematicInput& input, CinematicServices& services, CinematicTick& tick) {
  view::CinematicFrame& frame = tick.frame;
  frame.letterbox = true;
  if (preroll_ != 0) {
    --preroll_;
    frame.preroll = true;
    return;
  }
  if (input.viewNext) view_ = static_cast<std::uint8_t>((view_ + 1) % kCinematicViews);   // bit 0x8 is tested first
  if (input.viewBack) view_ = static_cast<std::uint8_t>((view_ + 3) % kCinematicViews);   // then bit 0x4
  const std::size_t rows = plan_.shots[shot_].rows.size();
  tick.row = static_cast<std::int32_t>(row_);
  ++row_;
  if (row_ >= rows) {   // `0x22CC50` wraps its counter and returns -1 on the tick that reads the last row
    row_ = 0;
    shotEnded_ = true;
  }
  frame.scene = true;
  for (std::size_t car = 0; car < frame.carRigs.size() && (flags_ & kFlagsCars) != 0; ++car) {   // `0x23E870`'s two cars: the rigs' matrices of this tick (`0x230CC0` ran in `0x233240`)
    if ((cars_ & (1u << car)) == 0) continue;
    const std::vector<core::Mat4> bones = carRigBones(plan_.carRig, static_cast<std::uint32_t>(plan_.characters[shot_].cars[car]), static_cast<std::uint32_t>(tick.row));
    if (bones.size() != view::kCinematicRigBones) continue;
    frame.carRigs[car].drawn = true;
    std::copy(bones.begin(), bones.end(), frame.carRigs[car].bones.begin());
  }
  // `0x235BA8` (the shot's effects), called with the counter before its increment: this tick's row.
  if (shot_ == kBannerShot) frame.bannerAlpha = cinematicBannerAlpha(tick.row);
  if (shot_ == kRingsShot) {
    CinematicRingsOut rings = cinematicRings(tick.row, plan_.constants, services.random(), draws_);
    frame.rings = std::move(rings.rings);
    frame.ringPicture = plan_.ringPicture;
    frame.ringFlashAlpha = rings.flashAlpha;
  }
  if (shot_ == kParticleShotA || shot_ == kParticleShotB) {   // `0x235BA8`'s cases 0xD and 0x24: the particles start at the first car's bone 9
    // The projection the particles use is the block of the tick before: `0x23E720` builds it after the shot's tick, so `0x2A2EF0` sees the camera of the previous row [measured: the clip matrix at its entry].
    const CinematicCameraRow& row = plan_.shots[shot_].rows[static_cast<std::size_t>(tick.row > 0 ? tick.row - 1 : 0)];
    ParticleFeed feed;
    feed.shot = shot_;
    feed.counter = tick.row;
    const core::Vec4 point = carRigBonePosition(plan_.carRig, static_cast<std::uint32_t>(plan_.characters[shot_].cars[0]), static_cast<std::uint32_t>(tick.row), kRigEmitterBone);
    feed.point = {point.x, point.y, point.z};
    feed.lens = row.lens;
    feed.eye = row.eye;
    feed.heading = cinematicHeading(row);
    particles_.step(feed, plan_.constants, services.random(), draws_, frame.particles);
  }
  if (flashLevel_ != 0.0f) {   // `0x23CC88`: the flash is drawn at the integer part of its level, then the level falls by the step and the step by a twentieth
    const int level = static_cast<int>(flashLevel_);
    frame.flashStrength = static_cast<std::uint8_t>(level > 255 ? 255 : level);
    flashLevel_ = flashLevel_ - flashStep_;
    flashStep_ = (flashStep_ * 19.0f) / 20.0f;
    if (flashStep_ < kFlashFloor) flashStep_ = kFlashFloor;
    if (flashLevel_ < 0.0f) flashLevel_ = 0.0f;
  }
}

// `0x235F00`: the counter ends the card when, after its increment, it reaches the card's length.
void CinematicMachine::cardTick() {
  ++card_;
  if (card_ >= plan_.cardTicks[cardNumber_]) shotEnded_ = true;
}

void CinematicMachine::finish(view::CinematicFrame& frame) {
  frame.phase = view::CinematicPhase::Ended;
  frame.exit = view::CinematicExit::Title;
  frame.sounds.push_back(view::CinematicSound::StopStream);
  position_ = 0;
  flags_ = 0;
  shotRunning_ = false;
  ended_ = true;
}

}  // namespace kamata::ui

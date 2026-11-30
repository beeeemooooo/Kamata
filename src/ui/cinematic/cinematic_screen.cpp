#include "ui/cinematic/cinematic_screen.h"

#include "ui/cinematic/cinematic_camera.h"
#include "ui/cinematic/cinematic_cards.h"
#include "ui/cinematic/cinematic_effects.h"
#include "ui/cinematic/cinematic_flare.h"

namespace kamata::ui {
namespace {
constexpr std::uint16_t kCardFlag = 8;   // the script's flags word: `flags & 8` runs `0x235F00`, which calls `0x2456C8`
}  // namespace

const view::CinematicFrame& CinematicScreen::step(const CinematicInput& input, CinematicServices& services) {
  CinematicTick tick = machine_.step(input, services);
  frame_ = std::move(tick.frame);
  if (frame_.shotKind == view::CinematicShot::Card && (frame_.flags & kCardFlag) != 0 && frame_.phase == view::CinematicPhase::Script) frame_.cardPrimitives = cinematicCard(plan_.cards, frame_.card, frame_.cardCounter, input.fieldOffset);
  if (tick.row >= 0) {
    const CinematicShotPlan& shot = plan_.shots[frame_.shot];
    const CinematicCameraRow& row = shot.rows[static_cast<std::size_t>(tick.row)];
    frame_.camera = cinematicCameraFacts(row, plan_.constants);
    frame_.lens = row.lens;
    frame_.heading = cinematicHeading(row);
    const CinematicShotView& tables = plan_.views[frame_.view][frame_.shot];
    frame_.depthOfField.roundTrips = tables.roundTrips;
    frame_.depthOfField.rect = tables.rectangle;
    frame_.depthOfField.projectionNear = plan_.constants.nearDistance;   // `0x240CA0` gives `0x240CB0` the literal 1.0 for its near plane
    frame_.depthOfField.projectionFar = plan_.constants.farDistance;
    frame_.grade.gain = tables.gain;
    frame_.grade.blend = tables.blend;
    frame_.grade.curveA = tables.curveA;
    frame_.grade.curveB = tables.curveB;
    frame_.character = characterFacts(plan_.characters[frame_.shot], static_cast<std::uint32_t>(tick.row));
    if (frame_.shot == kFlareShot) frame_.flare = cinematicFlare(plan_.flare, plan_.constants, row.lens, frame_.camera.pose);   // `0x235BA8`'s case 2: this tick's camera
  }
  return frame_;
}

}  // namespace kamata::ui

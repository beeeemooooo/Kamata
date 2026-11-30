#include "assets/cinematic_timeline.h"

#include <optional>
#include <string>

#include "assets/cinematic_city.h"

namespace kamata::assets {

core::Outcome<CinematicTimeline> buildCinematicTimeline(const CinematicScript& script, const CinematicCameras& cameras, std::uint32_t firstTick) {
  using Result = core::Outcome<CinematicTimeline>;
  CinematicTimeline out;
  std::uint32_t tick = firstTick;
  std::optional<std::uint32_t> scene;
  std::uint16_t flags = 0;
  std::optional<CinematicTimelineShot> pending;  // a Shot step waiting for its Wait
  for (std::size_t i = 0; i < script.steps.size(); ++i) {
    const CinematicStep& step = script.steps[i];
    const std::string where = "step " + std::to_string(i) + ": ";
    switch (step.op) {
      case CinematicOp::SendChain:
      case CinematicOp::SendChainAlt:
        if (const auto section = cinematicPackWordSection(step.arg); !section.ok()) return Result::failure(where + section.error);
        break;
      case CinematicOp::SelectScene:
        if (step.arg >= kCinematicScenes) return Result::failure(where + "scene chunk " + std::to_string(step.arg) + " is past the ten");
        scene = step.arg;
        break;
      case CinematicOp::SetFlags:
        flags = step.arg;
        break;
      case CinematicOp::Shot: {
        if (pending) return Result::failure(where + "a shot starts before the last one is waited for");
        const CinematicShotRule& rule = cinematicShotRule(step.arg);
        if (rule.kind == CinematicShotKind::None) return Result::failure(where + "shot " + std::to_string(step.arg) + " has no case in the game");
        CinematicTimelineShot shot;
        shot.shot = step.arg;
        shot.kind = rule.kind;
        shot.firstTick = tick;
        shot.section = rule.section;
        shot.preroll = rule.preroll;
        shot.cars = rule.cars;
        shot.flags = flags;
        // A shot ends only through the tick that plays it: a 3D shot through `0x233240` (flags bit 0 or 1), a card through the counter `0x235F00` (bit 3). Under other flags the game never ends it.
        const bool played = rule.kind == CinematicShotKind::Camera ? (flags & 3u) != 0 : (flags & 8u) != 0;
        if (!played) return Result::failure(where + "shot " + std::to_string(step.arg) + " would never end under the flags " + std::to_string(flags));
        if (rule.kind == CinematicShotKind::Camera) {
          if (!scene) return Result::failure(where + "a 3D shot with no scene selected");
          shot.sceneChunk = static_cast<std::uint8_t>(*scene);
          shot.cameraRows = static_cast<std::uint32_t>(cameras.track(rule.section).rows.size());
          shot.ticks = shot.cameraRows + rule.preroll;
        } else {
          shot.ticks = kCinematicCardTicks[rule.section - kCardFirstSection];
        }
        pending = shot;
        break;
      }
      case CinematicOp::Wait:
        if (!pending) return Result::failure(where + "a wait with no shot");
        tick += pending->ticks;
        out.cameraRows += pending->cameraRows;
        if (pending->kind == CinematicShotKind::Camera) out.threeDTicks += pending->ticks;
        out.shots.push_back(*pending);
        pending.reset();
        break;
      case CinematicOp::End:
        if (pending) return Result::failure(where + "the script ends inside a shot");
        out.endTick = tick;
        out.nextModeTick = tick + 1;
        return Result::success(std::move(out));
    }
  }
  return Result::failure("the script has no End step");
}

}  // namespace kamata::assets

// The computer driver's functions and the drivetrain (docs/behaviour/simstate.md 8.9).
#include <cstddef>
#include <optional>

#include "sim/aim_stage.h"
#include "sim/approach_stage.h"
#include "sim/avoid_stage.h"
#include "sim/catch_up_stage.h"
#include "sim/chase_stage.h"
#include "sim/gap_stage.h"
#include "sim/bound_support.h"
#include "sim/bound_tree.h"
#include "sim/driver_input_stage.h"
#include "sim/drivetrain_stage.h"
#include "sim/lane_plan_stage.h"
#include "sim/look_ahead_stage.h"
#include "sim/pulse_stage.h"
#include "sim/pulse_target_stage.h"
#include "sim/race.h"
#include "sim/race_mode_rules.h"
#include "sim/rev_band_stage.h"

namespace kamata::sim {

using bound::fail;

void BoundTree::lanePlanning(std::uint32_t car) { stepCarLanePlan(carAt(car), data_.constants.lanePlan, world(), bound::LanePlanners{*this, car}); }

void BoundTree::pulse(std::uint32_t car) { stepCarPulse(carAt(car), data_.constants.timeStep); }

void BoundTree::lookAhead(std::uint32_t car) {
  const LookAheadGlobals course{state_.race.reverse != 0, course_.count()};
  if (course.nodeCount == 0) fail("lookAhead", "the course has no nodes");
  stepCarLookAhead(
      carAt(car), course, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneStep(node); },
      [this](std::int32_t node) { return course_.segmentRecord(node); });
}

void BoundTree::driverInput(std::uint32_t car) {
  const bool done = stepCarDriverInput(
      carAt(car), bodyAt(car), data_.constants.driverInput, world(), [this](std::uint32_t ref) { return specAt(ref).lookAhead; }, [this](std::int32_t node) { return course_.segmentRecord(node).length; },
      [this](std::int32_t node) { return course_.segmentRecord(node).angle; });
  if (!done) fail("driverInput", "the course has no nodes");
}

void BoundTree::clutchLoad(std::uint32_t car) {
  Car& c = carAt(car);
  const GearTableRead read = stepCarDrivetrain(c, bodyAt(car), engineAt(bodyAt(car).engineData), data_.constants.drivetrain, world(), [this](std::uint32_t ref) {
    const CarSpec& spec = specAt(ref);
    return LaunchTuning{spec.aiFactor, spec.launchShare};
  });
  if (read == GearTableRead::GearOutsideTables) fail("clutchLoad", "a gear is not one of the engine data's gears");
}

void BoundTree::followAim(std::uint32_t car) {
  if (!stepCarFollowAim(carAt(car), data_.constants.follow, world(), bound::AimCourseView(course_), table())) fail("followAim", "the course has no nodes");
}

void BoundTree::revBand(std::uint32_t car) {
  stepCarRevBand(carAt(car), bodyAt(car), world(), [this](std::uint32_t ref) {
    const EngineData& engine = engineAt(ref);
    return EngineBand{engine.redline, downshiftRevs(engine)};
  });
}

void BoundTree::avoidance(std::uint32_t car) {
  stepCarAvoid(
      carAt(car), bodyAt(car), data_.constants.avoid, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); },
      [this](std::int32_t node) { return course_.nodeRoom(node); },
      [this](std::uint32_t other) {
        const Car& c = carAt(other);
        const CarBody& b = bodyAt(other);
        return NeighbourCar{b.footprint[0].z, b.footprint[2].z, c.lateral};
      });
}

void BoundTree::approachingCars(std::uint32_t car) {
  const ApproachOutcome outcome = stepCarApproach(carAt(car), bodyAt(car), data_.constants.approach, world(), [this](std::uint32_t listed) {
    const Car& c = carAt(listed);
    const CarBody& b = bodyAt(listed);
    return ListedCarView{{b.footprint[0].z, b.footprint[2].z}, c.carPosition, c.positionBefore, b.playerFlag != 0, c.lateral};
  });
  if (outcome == ApproachOutcome::Trapped) fail("approachingCars", "more than two soonest values are kept");
}

std::optional<float> BoundTree::gapPlanner(std::uint32_t car) {
  Car& c = carAt(car);
  if (c.carsInWay > kMaxCarsInWay) fail("gapPlanner", "more cars in the way than the car keeps");
  return pickCarGap(c, [this](std::int32_t node) { return course_.laneCenter(node); }, [this](std::int32_t node) { return course_.nodeRoom(node); });
}

void BoundTree::setUpPulse(std::uint32_t car, std::int32_t kind) {
  setUpCarPulse(carAt(car), kind, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); });
}

void BoundTree::chase(std::uint32_t car) {
  const World now = world();
  stepCarChase(
      carAt(car), bodyAt(car), data_.constants.chase, now, [this](std::int32_t node) { return course_.laneEntry(node); },
      [this, &now](std::uint32_t other) {
        // A race without a player has no leader and the original reads the low memory for it. Where the chase uses what it reads (the race modes it runs in) that is
        // a refusal; elsewhere the value is not used and zeros stand for it (ours, docs/behaviour/simstate.md 9.7).
        if (other == 0) {
          if (chaseRunsInRaceMode(now.raceMode)) fail("chase", "the race has no leader in a mode that uses it");
          return LeaderCar{};
        }
        const Car& c = carAt(other);
        return LeaderCar{c.lateral, c.laneFraction};
      });
}

void BoundTree::catchUp(std::uint32_t car) {
  const CatchUpGlobals race{raceModeOf(state_.race), state_.race.playerList[0], state_.race.lapThreshold};
  stepCarCatchUp(
      carAt(car), bodyAt(car), race, [this](std::uint32_t other) {
        if (other == 0) fail("catchUp", "the race has no leader in a mode that asks for its score");
        return static_cast<std::int32_t>(carAt(other).trackKey);
      },
      [this](std::uint32_t player, bool flagged) {
        if (player >= state_.status.size()) fail("catchUp", "the car's player is beyond the status table");
        state_.status[player].catchUp = flagged ? 1 : 0;
      });
}

void BoundTree::pulseTarget(std::uint32_t car) {
  Car& c = carAt(car);
  bound::withFirstRandom(state_, data_, car, c, [&](CarParticles& particles, RandomStream& random) {
    stepCarPulseTarget(c, bodyAt(car), random, data_.constants.pulseTarget, particles, [&](int kind) {
      setUpCarPulse(c, kind, data_.constants.timeStep, [this](std::int32_t node) { return course_.laneEntry(node); });
    });
  });
}

}  // namespace kamata::sim

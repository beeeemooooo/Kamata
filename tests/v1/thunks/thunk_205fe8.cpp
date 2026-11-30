#include "world_reader.h"
#include "step_globals.h"
#include "car_io.h"
#include "driver_globals.h"
#include "sim/lane_plan_stage.h"

namespace kamata::v1 {

namespace {

constexpr std::uint32_t kFrame = 0x50;            // the frame of the original, where the planner of the gaps puts its float

// The planners the stage calls, through the registry: each is a converted function over the same car, so the adapter stores what the stage has changed,
// calls, and reads the car again (simstate 7.3). The planner of the gaps leaves its float in a frame of the thunk's own (a1) and says in v0 whether it
// found one.
class LanePlanners {
 public:
  LanePlanners(Call& call, CarInFlight& car, std::uint32_t address, std::uint32_t frame) : call_(call), car_(car), address_(address), frame_(frame) {}

  void avoidance() { run(0x205798); }
  void approachingCars() { run(0x204F90); }
  std::optional<float> gapPlanner() {
    car_.flush();
    call_.setArgument(0, address_);
    call_.setArgument(1, frame_);
    call_.call(0x205348);
    const bool found = call_.result() != 0;
    const float gap = found ? call_.readFloat(frame_) : 0.0f;
    car_.reload();
    if (!found) return std::nullopt;
    return gap;
  }
  void setUpPulse(std::int32_t kind) {
    car_.flush();
    call_.setArgument(0, address_);
    call_.setArgument(1, static_cast<std::uint32_t>(kind));
    call_.call(0x204DB8);
    car_.reload();
  }
  void chase() { run(0x205AF0); }
  void catchUp() { run(0x205E90); }
  void pulseTarget() { run(0x205D38); }

 private:
  void run(std::uint32_t function) {
    car_.flush();
    call_.setArgument(0, address_);
    call_.call(function);
    car_.reload();
  }

  Call& call_;
  CarInFlight& car_;
  std::uint32_t address_, frame_;
};

}  // namespace

// sim::stepCarLanePlan on the car in a0 (the field map: car_map.h): the lane planning of a driver, in the order of the original, with the planners
// as the stage's callees (sim/lane_plan_stage.h has the decisions). Globals: the starting gap and gp - 0x7CC0 the scale of the draws (gp - 0x7A5C, their divisor, is the world's).
void thunk_205fe8(Call& call) {
  CarInFlight car(call, call.argument(0));
  const Frame scope(call, kFrame);  // the original keeps its frame over all the planners, as the gap planner's output slot
  LanePlanners planners(call, car, call.argument(0), scope.base());
  const sim::LanePlanGlobals globals = globals::lanePlanGlobals(call);
  sim::stepCarLanePlan(car.car(), globals, globals::gameWorld(call), planners);
  car.flush();
}

}  // namespace kamata::v1

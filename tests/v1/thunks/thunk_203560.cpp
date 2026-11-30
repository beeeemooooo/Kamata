#include "world_reader.h"
#include "step_globals.h"
#include <cstddef>

#include "atan_table_record.h"
#include "car_io.h"
#include "orientation_call.h"
#include "sim/body_stage.h"
#include "wheel_fields.h"
#include "world_globals.h"

namespace kamata::v1 {

namespace {

// The functions the body step calls, run through the registry between a flush and a reload of the records (simstate.md 7.3).
class BodyCallees {
 public:
  BodyCallees(Call& call, CarInFlight& records, std::uint32_t car, std::uint32_t work) : call_(call), records_(records), car_(car), work_(work) {}

  // 0x207570: the car's angles in and out, the change at the work record's +0xB0, where the original's function takes it from and the stage's argument is put.
  void orientationStep(const core::Vec4& change) {
    records_.flush();
    call_.writeVec4(work_ + kChangeInWork, change);
    call_.setArgument(0, car_ + kAnglesInCar);
    call_.setArgument(1, car_ + kAnglesInCar);
    call_.setArgument(2, work_ + kChangeInWork);
    call_.call(0x207570);
    records_.reload();
  }
  void wheelsOnGround() { onCar(0x2086A0); }
  void attitude() { onCar(0x203398); }
  void segmentChange() { onCar(0x20C358); }
  void wheelAngles() { onCar(0x2078C8); }
  // 0x20A0B8, entered by a jump: the original ends in it, so nothing is read after it.
  void steeringTuning() {
    records_.flush();
    call_.setArgument(0, car_);
    call_.tailCall(0x20A0B8);
  }

 private:
  void onCar(std::uint32_t function) {
    records_.flush();
    call_.setArgument(0, car_);
    call_.call(function);
    records_.reload();
  }

  Call& call_;
  CarInFlight& records_;
  std::uint32_t car_, work_;
};

}  // namespace

// sim::stepCarBody on the car in a0 (the field map: car_map.h). The game's values: gp - 0x7D68 the factor the rounded changes are scaled by, gp - 0x7D98 .. gp - 0x7D6C the three pull ranges of the angular change (four floats
// each), gp - 0x7D60 and gp - 0x7D64 the low and high end of the angles about x and z, gp - 0x7D5C the scale of the forward vector, gp - 0x7D58
// the divisor of the speeds; the time step and the game's mode word are the world's.
void thunk_203560(Call& call) {
  const std::uint32_t car = call.argument(0);
  CarInFlight f(call, car);
  const sim::BodyStepConstants setup = globals::bodyStepConstants(call);
  const sim::World world = globals::gameWorld(call);
  BodyCallees callees(call, f, car, globals::scratchAddress(call));
  sim::stepCarBody(f.car(), setup, world, atanTable(call), callees);
  f.flush();
}

}  // namespace kamata::v1

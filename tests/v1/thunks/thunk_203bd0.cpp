#include <array>

#include "car_io.h"
#include "player_globals.h"
#include "player_second_map.h"
#include "sim/spark_trigger_stage.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {

constexpr std::uint32_t kBurstFrame = 0x80;  // the frame of the original, where it keeps the two vectors it passes to the burst

// The burst of sparks (0x2A2CD8): the origin and the direction written into the frame of the original, the car stored first (the burst reads and
// draws from the library's random state and writes the spark slots of the guest, never the car, so nothing is read again).
class GuestBurst {
 public:
  GuestBurst(Call& call, CarInFlight& car) : call_(call), car_(car) {}

  void operator()(const core::Vec4& origin, const core::Vec4& direction) {
    car_.flush();
    const Frame scope(call_, kBurstFrame);
    const std::uint32_t frame = scope.base();
    call_.writeVec4(frame, direction);
    call_.writeVec4(frame + 0x10, origin);
    call_.setArgument(0, frame + 0x10);
    call_.setArgument(1, frame);
    call_.call(0x2A2CD8);
  }

 private:
  Call& call_;
  CarInFlight& car_;
};

}  // namespace

// sim::stepCarSparkTrigger on the car in a0 (the field map: car_map.h) and the two listeners of the players' second records (player_second_map.h).
// Globals: the speed limit (player_globals.h) and the node count. The burst (0x2A2CD8) is called with the origin and the direction in the frame
// of the original, in guest memory.
void thunk_203bd0(Call& call) {
  CarInFlight car(call, call.argument(0));
  std::array<sim::PlayerSecondRecord, sim::kPlayerSecondRecords> listeners{};
  for (std::uint32_t i = 0; i < listeners.size(); ++i) listeners[i] = readRecord<sim::PlayerSecondRecord>(call, player_second::recordOf(i), kPlayerSecondMap);
  GuestBurst burst(call, car);
  sim::stepCarSparkTrigger(car.car(), listeners, globals::sparkTriggerConstants(call), globals::nodeCount(call), burst);
  car.flush();
}

}  // namespace kamata::v1

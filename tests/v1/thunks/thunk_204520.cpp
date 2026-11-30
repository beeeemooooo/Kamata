#include "car_map.h"
#include "race_in_flight.h"
#include "sim/car_ring_stage.h"
#include "step_globals.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {


using RingRecords = RaceCarsInFlight<sim::Car, kCarMap>;

// The callees of the ring, as adapters (simstate.md 7.3): the race record and the cars in flight are stored before each call of a function of the tree and
// read again after it, in place, because the callee may have written any of them.
class RingCallees {
 public:
  RingCallees(Call& call, RingRecords& records) : call_(call), records_(records) {}

  void clearRestarts() { around(0x20C840); }
  void orderCars() { around(0x20C890); }
  void contacts(std::uint32_t car) { around(0x20D028, car); }
  void roadAlignment(std::uint32_t car) { around(0x203A80, car); }

 private:
  void around(std::uint32_t function) {
    records_.flush();
    call_.call(function);
    records_.reload();
  }
  void around(std::uint32_t function, std::uint32_t car) {
    records_.flush();
    call_.setArgument(0, car);
    call_.call(function);
    records_.reload();
  }

  Call& call_;
  RingRecords& records_;
};

}  // namespace

// sim::stepCarsInTurn on the race record and the cars of its ring (the ring of the world record: 0x01DC0B84, its cursor 0x01DC0BBC, the count of cars the
// word at 0x01DBFD14): 0x20C840 and 0x20C890, then for each car of the ring, from the cursor, 0x20D028 and 0x203A80 on the car, the car's vector at +0x10
// times the float at gp - 0x5910 into +0 and the halfword [0xD7E] cleared. 0x203A70 (two instructions, an empty function) is not called. The cursor is local.
void thunk_204520(Call& call) {
  RingRecords records(call);
  if (!records.ok()) return;
  RingCallees callees(call, records);
  const float scale = globals::positionScale(call);
  const bool done = sim::stepCarsInTurn(records.race(), scale, [&](std::uint32_t ref) -> sim::Car& { return records.carAt(ref); }, callees);
  records.flush();
  if (!done) call.trap("the ring of cars is entered at a cursor outside it");
}

}  // namespace kamata::v1

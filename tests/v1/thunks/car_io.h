#pragma once
// The car record and its body in guest memory (docs/behaviour/simstate.md 7.2, 7.3, 7.14). A `CarInFlight` reads the records through their maps, lends
// them to a stage function, and stores what changed (the body is read once and never stored: no function of the update tree writes it, which
// `v1_free_run --constancy` showed over both whole races); for a stage that calls a function of the tree the thunk's adapter calls `flush()` before the
// call and `reload()` after it (7.3). The work record the original's functions share (the scratchpad the global at gp - 0x5928 points at) is not a record
// of the port: no work word is read across a stage, a contact call, a car update or a tick (docs/behaviour/scratch-census.md), and the few that pass
// between functions inside a stage are the stage's arguments, which the thunk's adapter puts in the guest's words (orientation_call.h, thunk_208308.cpp).
#include <map>

#include "car_body_map.h"
#include "car_map.h"
#include "field_map.h"
#include "globals_fields.h"
#include "record_io.h"
#include "sim/car_body_record.h"
#include "sim/car_record.h"

namespace kamata::v1 {

class CarInFlight {
 public:
  CarInFlight(Call& call, std::uint32_t car) : call_(call), carAddress_(car) {
    reload();
    body_ = readRecord<sim::CarBody>(call, car, kCarBodyMap);
  }

  sim::Car& car() { return car_; }
  const sim::CarBody& body() const { return body_; }

  // Stores what the stage changed since the last flush or reload (before a call of another function of the tree, and at the end).
  void flush() {
    writeChanges(call_, carAddress_, carBefore_, car_, kCarMap);
    carBefore_ = car_;
  }

  // Reads the record again (after a call that may have written it).
  void reload() { car_ = carBefore_ = readRecord<sim::Car>(call_, carAddress_, kCarMap); }

 private:
  Call& call_;
  std::uint32_t carAddress_;
  sim::Car car_, carBefore_;
  sim::CarBody body_;
};


// The bodies of other cars, read where a stage asks for one (the contact reads the footprint and the number of every car of the ring): the body of the car at a
// guest address, read once through its map and kept for the call. Read-only, like `CarInFlight::body()`.
class GuestBodies {
 public:
  explicit GuestBodies(Call& call) : call_(call) {}
  const sim::CarBody& at(std::uint32_t car) {
    auto found = bodies_.find(car);
    if (found == bodies_.end()) found = bodies_.emplace(car, readRecord<sim::CarBody>(call_, car, kCarBodyMap)).first;
    return found->second;
  }

 private:
  Call& call_;
  std::map<std::uint32_t, sim::CarBody> bodies_;
};

}  // namespace kamata::v1

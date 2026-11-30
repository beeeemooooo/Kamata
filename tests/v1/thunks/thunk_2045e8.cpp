#include "race_map.h"
#include "record_io.h"
#include "sim/update_stage.h"
#include "thunk.h"
#include "world_globals.h"

namespace kamata::v1 {

namespace {

// The callees of the root as the registry runs them (simstate.md 7.3): each is a call of the generated or ported function with the registers the
// original sets, and the hub and the world record are read again after it, because the function may have written them. The last one is a jump.
class GuestCallees {
 public:
  GuestCallees(Call& call, sim::Race& race) : call_(call), race_(race) {}

  void neighboursOfAllCars() { run(0x215BD8); }
  void playerStep(std::uint32_t car, std::uint32_t index) { run(0x211778, car, index); }
  void carUpdate(std::uint32_t car) { run(0x204488, car); }
  void playerSound(std::uint32_t index) { run(0x216CC8, index); }
  void rumble(std::uint32_t car, std::uint32_t index) { run(0x204018, car, index); }
  void computerCarUpdate(std::uint32_t car) { run(0x207268, car); }
  void excursionMark(std::uint32_t index) { run(0x217420, index); }
  void carsInTurn() { run(0x204520); }
  void rankCars() { run(0x215758); }
  void statusSlots() { call_.tailCall(0x2289F8); }

 private:
  // The registers the original sets are the ones set here: a callee reads no argument the original does not give it.
  void run(std::uint32_t address) {
    call_.call(address);
    reload();
  }
  void run(std::uint32_t address, std::uint32_t first) {
    call_.setArgument(0, first);
    run(address);
  }
  void run(std::uint32_t address, std::uint32_t first, std::uint32_t second) {
    call_.setArgument(1, second);
    run(address, first);
  }
  void reload() { race_ = readRecord<sim::Race>(call_, world::kCourse, kRaceMap); }

  Call& call_;
  sim::Race& race_;
};

}  // namespace

// The root of the update tree, once a tick: the stage in sim/update_stage.h over the hub and the world record, with the functions it calls as
// the registry runs them. The stage changes nothing of the record.
void thunk_2045e8(Call& call) {
  sim::Race race = readRecord<sim::Race>(call, world::kCourse, kRaceMap);
  GuestCallees callees(call, race);
  if (!sim::stepUpdate(race, callees)) call.trap("a list of cars of the hub has a count beyond its room");
}

}  // namespace kamata::v1

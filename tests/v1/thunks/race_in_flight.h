#pragma once
// The race record (sim::Race, race_map.h) at its place in the game's memory: the hub at 0x01DBFCE0 followed by the world at 0x01DC0130, one block of
// 0xF20 bytes. `RaceInFlight` reads it through the map and stores what a stage changed (record_at.h). The functions over the race's list of cars
// (0x20C840, 0x20C890, 0x215758, 0x2158D8, 0x215BD8) use it with `RaceCarsInFlight`, which also holds the cars of the list as the narrow views of a function
// (car_list_view.h, car_neighbour_view.h).
#include "globals_fields.h"
#include "lazy_records.h"
#include "race_map.h"
#include "record_at.h"
#include "sim/race.h"
#include "world_globals.h"

namespace kamata::v1 {

inline constexpr std::uint32_t kRaceAddress = world::kCourse;
// The words the older thunks name by address (race_list.h: the count of cars 0x01DBFD14 and their pointers 0x01DBFD54) are the race record's, and so are
// the world's mode word, the ring of cars and its cursor.
static_assert(kRaceAddress + 0x34 == 0x1DBFD14 && kRaceAddress + 0x74 == 0x1DBFD54 && kRaceAddress + 0x460 == world::kMode &&
              kRaceAddress + 0xEA4 == world::kWorld + 0xA54 && kRaceAddress + 0xEDC == world::kWorld + 0xA8C);

using RaceInFlight = RecordAt<sim::Race, kRaceMap>;

// The race, and the cars its list names as views. Records of one call share no byte (7.5): a clash traps. A
// list longer than the original's arrays is a trap before anything is stored, and `ok()` says so.
template <class View, const auto& ViewMap>
class RaceCarsInFlight {
 public:
  explicit RaceCarsInFlight(Call& call)
      : guard_(call), race_(call, kRaceAddress), cars_(call, guard_) {
    guard_.add(kRaceAddress, kRaceMap);
    if (race_.record().carCount > sim::kMaxRaceCars) {
      call.trap("more cars than the race arrays hold");
      ok_ = false;
    }
  }

  bool ok() const { return ok_; }
  sim::Race& race() { return race_.record(); }
  // The view of the car a list entry names (a guest address in V1).
  View& carAt(std::uint32_t ref) { return cars_.at(ref); }

  AliasGuard& guard() { return guard_; }

  // Stores what a stage changed (before a call of another function of the tree, and at the end), and reads the records again after one: in place, so the
  // references handed out stay valid (simstate.md 7.3).
  void flush() {
    race_.flush();
    cars_.flush();
  }
  void reload() {
    race_.reload();
    cars_.reload();
  }

 private:
  AliasGuard guard_;
  RaceInFlight race_;
  LazyRecords<View, ViewMap> cars_;
  bool ok_ = true;
};

}  // namespace kamata::v1

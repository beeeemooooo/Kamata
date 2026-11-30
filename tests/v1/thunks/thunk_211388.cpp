#include "aim_course.h"
#include "atan_table_record.h"
#include "car_io.h"
#include "driver_globals.h"
#include "pad_slot_record.h"

namespace kamata::v1 {

// The autopilot for player a0 (sim::stepCarAutopilot, autopilot_stage.h): the car is the player's in the table of the hub (0x1DBFCE0 + 0x38 + 4 * player), the
// pad slot of the player is pointed at the car's own pad word (+0xE4A: the pad slot is the race's, so the pointer is the thunk's), and the stage gives the
// car its direction, the steering byte for the aim 18 nodes ahead and the cleared flag bits. A course of no nodes ends it with a trap after the slot and
// the direction are stored, as in the original.
void thunk_211388(Call& call) {
  // The car's own pad word is the high half of its `pulsePlanned` word (the same bytes, autopilot_stage.h `autopilotPadWord`).
  constexpr std::uint32_t kCarTable = 0x1DBFCE0 + 0x38, kPadWordInCar = KAMATA_GAME_OFFSET(kCarMap, sim::Car, pulsePlanned) + 2;
  const std::uint32_t player = call.argument(0);
  const std::uint32_t car = call.readU32(kCarTable + 4 * player);
  call.writeU32(padSlotAddress(player), car + kPadWordInCar);
  CarInFlight f(call, car);
  const bool done = sim::stepCarAutopilot(f.car(), globals::autopilotGlobals(call), GuestCourse(call), atanTable(call), [&](const core::Vec4& probe) {
    return groundHeightBelow(call, probe, [&] { f.flush(); }, [&] { f.reload(); });
  });
  f.flush();
  if (!done) call.trap("break 7: the course has no nodes");
}

}  // namespace kamata::v1

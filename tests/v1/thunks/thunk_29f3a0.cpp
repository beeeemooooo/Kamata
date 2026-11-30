#include "race_sound_globals.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::setNodeReverbs (race_sound_beds.h): the reverb depths of the course node of the first listener (and the second's). The two words the original keeps the depths in are at
// gp - 0x5620 and gp - 0x561C.
void thunk_29f3a0(Call& call) {
  constexpr std::uint32_t kLevelsFromGp = 0x5620;
  const std::int8_t mode = call.readS8(globals::kModeByteAddress);
  GuestSoundTables tables(call);
  const sim::NodeReverb levels = sim::setNodeReverbs(
      tables, globals::nodeWords(call), static_cast<std::uint16_t>(call.readU16(globals::kListeners + 0x44)),
      static_cast<std::uint16_t>(call.readU16(globals::kListeners + globals::kListenerBytes + 0x44)), mode, call.readU8(globals::kRequestsOffByte) != 0,
      mode == 1 ? sim::nearestCarDistance(globals::readCars(call, 0, sim::kEngineCars), globals::fromGp(call, 0x6D34)) : 0.0f);
  tables.flush();
  call.writeU32(call.globalPointer() - kLevelsFromGp, levels.first);
  call.writeU32(call.globalPointer() - kLevelsFromGp + 4, levels.second);
}

}  // namespace kamata::v1

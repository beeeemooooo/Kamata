#include "sound_map.h"

namespace kamata::v1 {

// Two entries of one function. 0x296D30(voice a0, a1, a2) (sim::setVoicePair): for a voice that is in use, the halfwords at +0x5C and +0x5E are
// set to a1 and a2, the pan mode to 1 and the levels worked out (0x294038); 0x296DA0(voice a0, a1) (sim::setVoiceGivenVolume): the halfword at
// +0x58 is set to a1 and the levels worked out. The slot word of the voice is then set to 1. The result in v0 is 1 when done; when the voice is not
// in use it is -1 for the first entry and the base of the voice table for the second, as the original leaves it. (The levels of mode 1 come from
// +0x60 and +0x62, not from the pair stored here.)
void thunk_296d30(Call& call) {
  if (call.entry() != 0 && call.entry() != 0x296D30 && call.entry() != 0x296DA0) {  // 0 is the first entry, as the caller reaches it
    call.trap("an entry of 0x296D30 that is not one of its two functions");
    return;
  }
  GuestSoundTables tables(call);
  const auto panTable = soundPanTable(call);
  const std::int32_t voice = static_cast<std::int32_t>(call.argument(0));
  std::int32_t result;
  if (call.entry() == 0x296DA0) {
    result = sim::setVoiceGivenVolume(tables, voice, static_cast<std::uint16_t>(call.argument(1)), panTable) ? 1 : static_cast<std::int32_t>(sound_memory::kVoices);
  } else {
    result = sim::setVoicePair(tables, voice, static_cast<std::uint16_t>(call.argument(1)), static_cast<std::uint16_t>(call.argument(2)), panTable) ? 1 : -1;
  }
  tables.flush();
  call.setResult(result);
}

}  // namespace kamata::v1

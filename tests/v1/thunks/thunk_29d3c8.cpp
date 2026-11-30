#include "car_effect_globals.h"
#include "library_record.h"
#include "sound_map.h"

namespace kamata::v1 {

// sim::soundCarContact (car_contact_voices.h): a0 the car (the player), a1 the listener. The car it is against is the sound record of the listener's view (its record's +0x48). The
// voice start (0x2963F0) and the game's request (0x2A0A50) are called through the registry; the word the crash alternates is at gp - 0x62B0.
void thunk_29d3c8(Call& call) {
  const std::uint32_t car = call.argument(0), listener = call.argument(1);
  sim::CarEffectVoices voices = globals::readCarEffectVoices(call, car);
  const sim::EffectListener view = globals::readEffectListener(call, listener);
  const std::uint32_t toggleAt = call.globalPointer() - globals::kToggleFromGp;
  std::int32_t toggle = call.readS32(toggleAt);
  const sim::ContactSoundConstants k{globals::fromGp(call, 0x6DC4), globals::fromGp(call, 0x6DC0), globals::fromGp(call, 0x6DBC), globals::panConstants(call)};
  const auto request = [&call](std::int32_t id, std::uint32_t volume, std::int32_t ramp) {
    call.callWith(0x2A0A50u, {static_cast<std::uint32_t>(id), volume, static_cast<std::uint32_t>(ramp)});
  };
  GuestSoundTables tables(call);
  library_record::LazyRandom random(call, tables.guard());
  const bool oneScreen = call.readS8(globals::kModeByteAddress) == 0, requestsOff = call.readU8(globals::kRequestsOffByte) != 0;
  sim::soundCarContact(tables, voices, toggle, static_cast<std::int32_t>(car), globals::readEffectCar(call, car), globals::readEffectCar(call, view.noted), view, oneScreen,
                       requestsOff, k, globals::volumeCap(call), globals::headingConstants(call), globals::voiceStart(call, tables, random), request);
  random.flush();
  tables.flush();
  globals::writeCarEffectVoices(call, car, voices);
  call.writeU32(toggleAt, static_cast<std::uint32_t>(toggle));
}

}  // namespace kamata::v1

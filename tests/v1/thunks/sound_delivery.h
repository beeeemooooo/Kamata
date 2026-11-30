#pragma once
// What the update tree asks of the sound driver and of the channel functions outside the tree, delivered as the original does (docs/behaviour/
// fields-sound.md 4): a channel request is a call of (or, as the last act of a function, a
// jump to) the channel function with a0 to a3 and t0 (for a stop, a0 only). The registry reaches the function in the tree; the V0 bench records
// the call.
#include <variant>

#include "library_record.h"
#include "sim/sound_channel.h"
#include "sound_map.h"
#include "thunk.h"

namespace kamata::v1 {

namespace sound_delivery {
// The channel functions the original jumps to, and the two arguments it always passes beside the request's own.
constexpr std::uint32_t kRestartFirst = 0x297F70, kRestartSecond = 0x2986F0, kStop = 0x298668;
constexpr std::uint32_t kRestartThird = 0, kRestartFourth = 0x100;

// The registers a channel request is made with; the address of the channel function.
inline std::uint32_t prepareChannelCall(Call& call, const sim::ChannelCall& event) {
  if (const auto* restart = std::get_if<sim::ChannelRestart>(&event)) {
    call.setArgument(0, restart->channel);
    call.setArgument(1, restart->id);
    call.setArgument(2, restart->value);
    call.setArgument(3, kRestartThird);
    call.setArgument(4, kRestartFourth);
    return restart->source == sim::ChannelRestart::Source::SoundMemory ? kRestartFirst : kRestartSecond;
  }
  call.setArgument(0, std::get<sim::ChannelStop>(event).channel);
  return kStop;
}
}  // namespace sound_delivery

// An event the function makes as its last act (the jump to the channel function): the thunk has stored its changes first.
inline void deliverSoundEvent(Call& call, const sim::ChannelCall& event) {
  call.tailCall(sound_delivery::prepareChannelCall(call, event));
}

// The sink a stage gives its events to when the original goes on after asking: a channel request is made after the
// changes so far are stored (the records and the library's random state) and both are read again after it (the channel function may have read and
// written them).
inline auto soundEventSink(Call& call, GuestSoundTables& tables, library_record::LazyRandom& random) {
  return [&call, &tables, &random](const sim::ChannelCall& event) {
    tables.flush();
    random.flush();
    const std::uint32_t function = sound_delivery::prepareChannelCall(call, event);
    call.call(function);
    tables.reload();
    random.reset();
  };
}

}  // namespace kamata::v1

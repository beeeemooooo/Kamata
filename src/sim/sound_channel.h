#pragma once
// The streamed channels of the game's sound (0x296F70, 0x2A0858, 0x2A0898, 0x2A13D0, 0x2A13F0) and the small tables beside them (0x2A0730,
// 0x2A0A20): the state of a channel, whether the current one is running, and the requests to restart or stop it. The channel functions
// themselves are in sound_stream.h; what the tree asks of them is a `ChannelCall`. The roles are assumed from the arithmetic. Pure
// functions of values; the records are in sim/sound_record.h, their field maps in tests/v1/thunks/sound_map.h and docs/behaviour/fields-sound.md 1 and 4.
#include <cstdint>
#include <optional>
#include <variant>


namespace kamata::sim {

// 0x2A13D0 and 0x2A13F0: what the tree asks of a streamed channel's functions, as the tree makes the calls: the channel is asked to restart with an id and a value, through the function
// that plays a clip kept in the sound memory (0x297F70, `id` a place and `value` its length in pages) or the one that plays a clip from the game's memory (0x2986F0, `id` its address
// and `value` its length in blocks of 0x800 bytes), or to stop (0x298668). The original passes two more values that never change (0, and 0x100: a clip's repeat flag and its page
// stride). Not a `SoundEvent`: the callee changes the records the caller reads next, so the caller applies it at once (`applyChannelCall`, sound_channel_stage.h).
struct ChannelRestart {
  enum class Source { SoundMemory, GameMemory };
  Source source;
  std::uint32_t channel;
  std::uint32_t id;
  std::uint32_t value;
};
struct ChannelStop {
  std::uint32_t channel;
};
using ChannelCall = std::variant<ChannelRestart, ChannelStop>;

// 0x296F70: the state of a channel is Silent (2) when its flag byte is not 1 and its word is the game's current token, else Sounding (1). (The token is the address of the silence block,
// so a silent channel is one that is playing silence: observed in the records of r4 at tick 2512, streams.md 3; the first port called the two Live and Idle.)
inline constexpr std::int32_t kChannelSounding = 1;
inline constexpr std::int32_t kChannelSilent = 2;
inline constexpr std::int8_t kChannelSoundingFlag = 1;

inline std::int32_t channelState(std::int8_t flag, std::uint32_t word, std::uint32_t token) {
  return flag == kChannelSoundingFlag ? kChannelSounding : (word == token ? kChannelSilent : kChannelSounding);
}

// 0x2A0858: the current channel counts as running when the game's handle word does not hold a voice (bit 0 clear) and the channel is silent.
inline bool channelRunning(std::uint32_t handleWord, std::int32_t state) { return (handleWord & 1u) == 0 && state == kChannelSilent; }

// 0x2A0898: a sounding channel is asked to stop (after the game's handle is stopped); a silent one is left.
inline std::optional<ChannelStop> stopRequestFor(std::uint32_t channel, std::int32_t state) {
  if (state != kChannelSounding) return std::nullopt;
  return ChannelStop{channel};
}

// 0x2A13D0 and 0x2A13F0.
inline ChannelRestart restartRequest(ChannelRestart::Source source, std::uint32_t channel, std::uint32_t id, std::uint32_t value) { return {source, channel, id, value}; }

// 0x2A0730 looks at the game's eight request slots (sound_channel_stage.h).
inline constexpr std::size_t kRequestSlotCount = 8;

// 0x2A0A20: the place of a sound entry in the table, which starts at id 0x1F40; ids below it have none.
inline constexpr std::int32_t kSoundTableFirstId = 0x1F40;
inline std::optional<std::int32_t> soundEntryIndex(std::int32_t id) {
  if (id < kSoundTableFirstId) return std::nullopt;
  return id - kSoundTableFirstId;
}

}  // namespace kamata::sim

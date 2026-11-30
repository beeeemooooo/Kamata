#pragma once
// The small helpers of the game's sound levels that the main loop's sound call (0x29F990) uses (docs/behaviour/car-sound.md 2, slice Q3d-1): the master volume record, the
// ramps' current level and activity, the level the options give a ramp, the reverb depth targets of a half of the voices, whether the announcer's channel is busy, the level of the
// voice a handle holds, one step of a fading handle and the music's ramp toward the options' level. Each is the body of one function of the original (its address in the comment).
// The roles are assumed from the arithmetic.
#include <array>
#include <cstdint>

#include "core/convert.h"
#include "sim/car_sound_constants.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_ramp_stage.h"
#include "sim/sound_tables.h"
#include "sim/voice_api.h"

namespace kamata::sim {

// 0x294440: the master volume is set to `left` and `right` and flagged to be sent at the next flush.
inline void setMasterVolume(SoundCommon& common, std::uint16_t left, std::uint16_t right) {
  common.left = static_cast<std::int16_t>(left);
  common.right = static_cast<std::int16_t>(right);
  common.fields |= 3;
}

// 0x294D20: ramp `ramp`'s level is set (the ramp is not started).
template <SoundTables Tables>
void setRampLevel(Tables& tables, std::int32_t ramp, std::uint16_t level) {
  tables.ramp(ramp).current = level;
}

// 0x294E68: ramp `ramp`'s level.
template <SoundTables Tables>
std::uint16_t rampLevel(Tables& tables, std::int32_t ramp) {
  return tables.ramp(ramp).current;
}

// 0x294E88: whether ramp `ramp` is moving.
template <SoundTables Tables>
bool rampActive(Tables& tables, std::int32_t ramp) {
  return tables.ramp(ramp).active != 0;
}

// 0x299388: the level the options give ramp `ramp`; ramp 4 is always the full level.
inline std::uint16_t optionLevel(const SoundLevelOptions& options, std::int32_t ramp) {
  if (ramp == 4) return 0xFFFF;
  return options.level[static_cast<std::size_t>(ramp)][options.choice[static_cast<std::size_t>(ramp)]];
}

// 0x295C58: the reverb depth targets of a half of the voices are set; with a mode (not -1) the reverb's mode is set too, flagged for the flush. The first level goes to the
// target the original keeps at +0x1C (`targetRight` here), the second to the one at +0x18.
inline constexpr std::uint32_t kNoReverbMode = 0xFFFFFFFFu;
inline constexpr std::uint32_t kReverbModeBits = 0x100;
inline void setReverbDepth(SoundReverb& reverb, std::int16_t first, std::int16_t second, std::uint32_t mode) {
  if (mode != kNoReverbMode) {
    reverb.mode = static_cast<std::int32_t>(mode | kReverbModeBits);
    reverb.targetLeft = second;
    reverb.flags |= 1;
    reverb.targetRight = first;
    return;
  }
  reverb.targetRight = first;
  reverb.targetLeft = second;
}

// 0x2A0818: whether the announcer is busy: the game's handle plays, or the current channel is not silent.
template <SoundTables Tables>
bool announcerBusy(Tables& tables) {
  if ((tables.handle(tables.gameHandle()).word & kHandlePlaying) != 0) return true;
  return channelStateAt(tables, tables.globals().currentChannel) != kChannelSilent;
}

// 0x294E00: the level of the voice a handle holds: the mean of the two sides for a voice of pan mode 1, else its volume; 0 for a handle that holds and plays nothing.
template <SoundTables Tables>
std::uint32_t handleLevel(Tables& tables, HandleRef handle) {
  if (handle == 0) return 0;
  const std::uint32_t word = tables.handle(handle).word;
  if ((word & (kHandleHolds | kHandlePlaying)) != (kHandleHolds | kHandlePlaying)) return 0;
  const SoundVoice& voice = tables.voice(heldVoice(word));
  if (voice.panMode != 0) return static_cast<std::uint32_t>((static_cast<std::int32_t>(static_cast<std::int16_t>(voice.targetLeft)) +
                                                              static_cast<std::int32_t>(static_cast<std::int16_t>(voice.targetRight))) / 2) & 0xFFFFu;
  return voice.targetVolume;
}

// The step of a fading handle's level, a tick (0x16C), and the field of the handle's word that tells how it fades (from bit 20: 1 down, 2 up).
inline constexpr std::int32_t kHandleFadeStep = 0x16C;
inline constexpr std::uint32_t kFadeShift = 20, kFadeDown = 1, kFadeUp = 2, kFadeMask = 0xFFFFFu;

// 0x2A2238: one step of a handle that fades: its voice's level moves 0x16C down (to 0) or up (to 0xFFFF); at 0 the fade is cleared and the voice stopped. A handle that is not
// playing, or has no fade, is left.
template <SoundTables Tables, class PanTable>
void stepFadingHandle(Tables& tables, HandleRef handle, PanTable panTable) {
  if (handle == 0) return;
  const std::uint32_t word = tables.handle(handle).word;
  if ((word & (kHandleHolds | kHandlePlaying)) != (kHandleHolds | kHandlePlaying)) return;
  const std::uint32_t fade = word >> kFadeShift;
  std::int32_t level;
  if (fade == kFadeDown) {
    level = static_cast<std::int32_t>(handleLevel(tables, handle)) - kHandleFadeStep;
    if (level < 0) level = 0;
  } else if (fade == kFadeUp) {
    level = static_cast<std::int32_t>(handleLevel(tables, handle)) + kHandleFadeStep;
    if (level > 0xFFFF) level = 0xFFFF;
  } else {
    return;
  }
  if (level != 0) {
    setHandleVolume(tables, handle, static_cast<std::uint16_t>(level), panTable);
    return;
  }
  tables.handle(handle).word &= kFadeMask;
  stopHandleAt(tables, handle);
}

// 0x2A2308: the five fading handles are stepped, in order.
template <SoundTables Tables, class PanTable>
void stepFadingHandles(Tables& tables, const std::array<HandleRef, 5>& handles, PanTable panTable) {
  for (const HandleRef handle : handles) stepFadingHandle(tables, handle, panTable);
}

// The ramp of the music's level, the sound ids whose playing lowers it (0x136 to 0x13C and 0x1F4D, 0x1F4E), the choice below which the announcer does not lower it, and the frames
// a ramp takes toward the options' level and toward the lowered one.
inline constexpr std::int32_t kMusicRamp = 2, kAnnouncerLowChoice = 6, kRampFramesToOption = 0x1E, kRampFramesToLowered = 4;
inline bool announcerSoundId(std::int32_t id) {
  return static_cast<std::uint32_t>(id) - 0x136u < 7u || static_cast<std::uint32_t>(id) - 0x1F4Du < 2u;
}

// 0x2A0590: unless the game's word (`SoundGlobals::musicHeld`, 0x3343A0, which ramp 2's fade raises) is 1, while an announcer sound is the one the game noted: the music's ramp moves toward the level the options give,
// or, when the announcer is busy and the choice of the second level is 6 or more, toward that level scaled by `loweredScale`. A ramp already moving is left.
template <SoundTables Tables>
void followMusicLevel(Tables& tables, const SoundLevelOptions& options, bool musicHeld, float loweredScale) {
  if (musicHeld || !announcerSoundId(tables.globals().soundId)) return;
  const bool busy = announcerBusy(tables);
  const std::int32_t level = rampLevel(tables, kMusicRamp);
  if (!busy || options.choice[1] < kAnnouncerLowChoice) {
    const std::uint16_t target = optionLevel(options, kMusicRamp);
    if (level != target && !rampActive(tables, kMusicRamp)) startSoundRamp(tables, kMusicRamp, optionLevel(options, kMusicRamp), kRampFramesToOption);
    return;
  }
  const std::int32_t lowered = core::softFloatToInt32(static_cast<float>(optionLevel(options, kMusicRamp)) * loweredScale);
  if (level != lowered && !rampActive(tables, kMusicRamp)) startSoundRamp(tables, kMusicRamp, static_cast<std::uint32_t>(lowered), kRampFramesToLowered);
}

}  // namespace kamata::sim

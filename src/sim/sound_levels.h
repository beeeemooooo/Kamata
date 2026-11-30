#pragma once
// The levels of a sound voice (0x294038): the left and right volumes of a voice from its pan and volume (or the two it was given), scaled
// by its group's volume and by a ramp, and mixed down to one when the game is not in stereo. All in integers, in halfwords as the
// voice record keeps them: each stage reads back what the stage before stored, so a result is cut to 16 bits between the stages. The
// roles are assumed from the arithmetic. A pure function of values; the records are in sim/sound_record.h, their field maps in tests/v1/thunks/sound_map.h and
// docs/behaviour/fields-sound.md 7.
#include <cstdint>

#include "sim/sound_voice.h"

namespace kamata::sim {

// The voice's pan mode: 0 takes the levels from the pan and the volume, 1 takes the two levels it was given, any other leaves them.
inline constexpr std::uint8_t kPanFromPosition = 0;
inline constexpr std::uint8_t kPanGiven = 1;
inline constexpr std::uint32_t kPanSideLast = 0x7F;  // the last entry of the pan table
inline constexpr std::uint32_t kPanLast = 0xFF;      // the last pan
inline constexpr std::uint32_t kPanWeightShift = 16;  // the pan table's weights are fractions of 65536
inline constexpr std::uint32_t kGroupVolumeShift = 7;
inline constexpr std::uint32_t kRampShift = 16;
inline constexpr std::uint32_t kLevelsUpdateBits = 3;  // the pending-update bits of the two levels

struct VoiceLevelInputs {
  std::uint8_t panMode;
  std::uint16_t pan;
  std::uint16_t volume;
  std::uint16_t givenLeft, givenRight;
  std::int16_t left, right;  // the levels the voice has now
  bool locked;               // a locked voice is not scaled by its group
  std::uint16_t groupVolume;
  std::uint16_t rampLevel;
  bool stereo;
};

struct VoiceLevels {
  std::int16_t left, right;
};

namespace sound_levels_detail {
inline std::int16_t half(std::uint32_t value) { return static_cast<std::int16_t>(static_cast<std::uint16_t>(value)); }
}  // namespace sound_levels_detail

// The group volume is read before the first stage here and after it in the original; the two differ only when the group record overlaps the
// voice's own levels, which no group number the game uses does.
// `panTable(i)` is the callable `std::uint16_t(std::uint32_t)` that reads the game's table of 128 pan weights; a pan of 256 or more
// reads below it, as in the original.
template <class PanTable>
VoiceLevels voiceLevels(const VoiceLevelInputs& in, PanTable panTable) {
  using sound_levels_detail::half;
  std::int16_t left = in.left, right = in.right;
  if (in.panMode == kPanFromPosition) {
    const std::uint32_t volume = in.volume;
    if (in.pan < static_cast<std::uint32_t>(kPanSplit)) {
      left = half((volume * panTable(in.pan)) >> kPanWeightShift);
      right = half((volume * panTable(kPanSideLast - in.pan)) >> kPanWeightShift);
    } else {
      const std::uint32_t nearSide = panTable(kPanLast - in.pan), farSide = panTable(in.pan - static_cast<std::uint32_t>(kPanSplit));
      left = half(0u - ((volume * nearSide) >> kPanWeightShift));
      right = half(0u - ((volume * farSide) >> kPanWeightShift));
    }
  } else if (in.panMode == kPanGiven) {
    left = static_cast<std::int16_t>(in.givenLeft);
    right = static_cast<std::int16_t>(in.givenRight);
  }
  if (!in.locked) {
    const std::uint32_t scaledRight = static_cast<std::uint32_t>(static_cast<std::int32_t>(right)) * in.groupVolume;
    const std::uint32_t scaledLeft = static_cast<std::uint32_t>(static_cast<std::int32_t>(left)) * in.groupVolume;
    right = half(static_cast<std::uint32_t>(static_cast<std::int32_t>(scaledRight) >> kGroupVolumeShift));
    left = half(static_cast<std::uint32_t>(static_cast<std::int32_t>(scaledLeft) >> kGroupVolumeShift));
  }
  const std::uint32_t rampedRight = static_cast<std::uint32_t>(static_cast<std::int32_t>(right)) * in.rampLevel;
  const std::uint32_t rampedLeft = static_cast<std::uint32_t>(static_cast<std::int32_t>(left)) * in.rampLevel;
  right = half(rampedRight >> kRampShift);
  left = half(rampedLeft >> kRampShift);
  if (!in.stereo) {
    const std::int32_t mixed = (static_cast<std::int32_t>(left) + static_cast<std::int32_t>(right)) / 2;
    left = right = half(static_cast<std::uint32_t>(mixed));
  }
  return {left, right};
}

}  // namespace kamata::sim

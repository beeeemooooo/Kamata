#pragma once
// The sound's mode byte (0x1E37440, `SoundCourse::soundMode`): 0 in a race; what other values the code gives it and which of its readers it stops.
#include <cstdint>

namespace kamata::sim {

inline constexpr std::int8_t kSoundModeReplay = 1;    // from 0x29A4B8 (the replay; also the two-player split's mix): the listeners' pans are split
inline constexpr std::int8_t kSoundModeEnded = -1;    // 0xFF from 0x29A4E0: the race's sound has ended; the positional sounds return
inline constexpr std::int8_t kSoundModeMusicPlayer = 3;  // from 0x2A4970 and 0x2A5C70, the music player room's demo (docs/behaviour/menus/music_player_room.md): the scenery's sound returns (0x2A1DA0)

}  // namespace kamata::sim

#include "ui/menu/screens/music_room/music_room_tracks.h"

namespace kamata::ui::menu::music_room {

MusicRoomTracks readTracks(const kit::ext::exe::ExeReader& image, std::int32_t countWord) {
  MusicRoomTracks tracks;
  tracks.countWord = countWord;
  for (std::uint32_t n = 0; n < kMaxTracks; ++n) {
    const std::uint32_t row = kTrackTable + n * kTrackStride;
    MusicTrack& t = tracks.rows[n];
    t.stream = static_cast<std::int32_t>(image.word(row));
    t.name = static_cast<std::int32_t>(image.word(row + 4));
    t.duration = static_cast<std::int32_t>(image.word(row + 8));
    t.chatter = static_cast<std::int32_t>(image.word(row + 12));
    t.kind = static_cast<std::int32_t>(image.word(row + 16));
  }
  return tracks;
}

}  // namespace kamata::ui::menu::music_room

#pragma once
// The music player's track table read from the user's executable (`0x312508`, 18 rows of five words: the stream, the name clip, the duration, the chatter count, the kind), with the career record's track count word:
// the machine's data (music_room_machine.h). Nothing of it is written in Kamata's source.
#include <cstdint>

#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/screens/music_room/music_room_machine.h"

namespace kamata::ui::menu::music_room {

// The table from `image`, with `countWord` the record's word `0x1E2F47C`.
MusicRoomTracks readTracks(const kit::ext::exe::ExeReader& image, std::int32_t countWord);

}  // namespace kamata::ui::menu::music_room

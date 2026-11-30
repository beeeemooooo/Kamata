#pragma once
// 0x2160A0: where a car reads its pad word from, by the game's input mode. The modes are assumed from what the function does
// with the pad words (a recording buffer indexed by a frame counter). A pure function of the mode; the guest addresses and the
// buffers are in tests/v1/thunks/thunk_2160a0.cpp and docs/behaviour/fields-car.md.
#include <cstdint>

namespace kamata::sim {

enum class PadSource {
  Live,          // the pad as it is now
  LiveRecorded,  // the live pad, and its word is stored into the recording buffer at the frame counter (mode 2)
  Cleared,       // the live pad is set to zero first (modes 5, 6 and 8)
  Playback,      // the word of the recording buffer at the playback frame counter (mode 7)
};

inline PadSource padSourceForMode(std::int32_t mode) {
  switch (mode) {
    case 2: return PadSource::LiveRecorded;
    case 5: case 6: case 8: return PadSource::Cleared;
    case 7: return PadSource::Playback;
    default: return PadSource::Live;
  }
}

}  // namespace kamata::sim

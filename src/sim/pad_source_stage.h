#pragma once
// 0x2160A0: the stage that points a player's pad slot at the word the car reads its pad from (pad_source.h has the decision by the game's input mode).
// The slot is the race's `padPointers[player]`; what it points at is a word of the live pad (`GlobalWords::livePad`), a word of the player's recording
// buffer at a frame, or (set by the autopilot, 0x211388) the car's own pad word. The state keeps the slot as a `PadSlot` (pad_slot.h, simstate.md 9.8). So the stage
// does not hold the pointer: it names the target through the members of `Pads`, and the object that owns the encoding (the thunk's adapter in V1, `PadSlots` in
// the bound tree) makes it, in the order of the original's stores. The live word is behind `Pads` too, not read as `GlobalWords::livePad`: the
// original indexes it by the player unchecked, up to four, and the record holds two.
//   pointAtLive(player)                   the slot names the player's live pad word
//   pointAtRecording(player, frame)       the slot names the word of the player's recording buffer at `frame`
//   liveWord(player)                      the live pad word, a halfword
//   setLiveWord(player, word)             stores the live pad word
//   setRecordedWord(player, frame, word)  stores a word of the player's recording buffer
// The original ends by jumping to the cache flush (0x2DC640), which Kamata does not have: the stage does not call it (port-ledger, 2dc640).
#include <cstdint>

#include "sim/pad_source.h"

namespace kamata::sim {

// The race's words the source reads: the input mode, the frame counter the recording is written at and the one the playback is read at.
struct PadSourceWorld {
  std::int32_t inputMode;
  std::int32_t recordingFrame;
  std::int32_t playbackFrame;
};

template <class Pads>
void stepPadSource(std::uint32_t player, const PadSourceWorld& world, Pads&& pads) {
  switch (padSourceForMode(world.inputMode)) {
    case PadSource::Live:
      pads.pointAtLive(player);
      break;
    case PadSource::LiveRecorded:
      pads.pointAtLive(player);
      pads.setRecordedWord(player, world.recordingFrame, pads.liveWord(player));
      break;
    case PadSource::Cleared:
      pads.pointAtLive(player);
      pads.setLiveWord(player, 0);
      break;
    case PadSource::Playback:
      pads.pointAtRecording(player, world.playbackFrame);
      break;
  }
}

}  // namespace kamata::sim

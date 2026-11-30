#pragma once
// What the demo camera (the game's 0x2413D8; docs/behaviour/demo-camera.md) keeps from one tick to the next, held BESIDE `SimState` like `CameraState` (rule D52): the words of the camera block at
// 0x1D69160 that the function reads back, in the game's own units. The pose it leaves is in `CameraState`.
#include <array>
#include <cstdint>

#include "sim/free_view_car_state.h"
#include "sim/free_view_track_state.h"

namespace kamata::sim {

// What a record is doing (the game's first word of the record, 0x1D691C8 and 0x1D691DC).
inline constexpr std::int32_t kDemoRecordEmpty = 0;    // no entry picked yet
inline constexpr std::int32_t kDemoRecordHolding = 1;  // an entry is picked and its shot is held at its first keyframe (a shot that does not move, or one the car has not reached)
inline constexpr std::int32_t kDemoRecordMoving = 2;   // the entry's moving shot is playing: `counter` ticks of it so far

// One of the two records the function steps every tick (`0x2418E0`): which entry of which section it stands at and how far its shot has played. The game keeps a pointer; the simulation keeps the
// section (1 to 3, as the file numbers them) and the place in it.
struct DemoRecord {
  std::int32_t state = kDemoRecordEmpty;   // +0x00
  bool picked = false;                     // +0x04: the entry was picked this tick (a cut)
  std::int32_t counter = 0;                // +0x08: the ticks the moving shot has played
  float eased = 0.0f;                      // +0x0C: the shot's parameter, eased once (the shot's own blend eases it again)
  std::uint8_t section = 0;                // +0x10, the pointer: the section the entry is in (1 to 3; 0 while the record is empty)
  std::uint32_t entry = 0;                 // and the entry's place in that section
};

struct DemoCameraState {
  std::int32_t mode = 0;                   // 0x1D691C0: the view, 0 to 3 (the pad's 0x10 button steps it round); 0 and 1 are the two records' shots, 2 the free view of the followed car, 3 the free view of the track (both ported)
  bool wrongWay = false;                   // 0x1D691C4: the followed car moves against the course while facing along it [assumed]; the camera is the race camera's then
  std::array<DemoRecord, 2> records;       // 0x1D691C8 and 0x1D691DC
  std::int32_t car = 0;                    // 0x1D691F0: the place in the race's list of the car the camera follows
  std::int32_t timer = 0;                  // 0x1D691F4: counts up one a tick (not while a free camera is on); a car switch sets it below zero, and the random switch waits for it to pass 0x4AF
  std::uint32_t disabled = 0;              // 0x1D691F8: bit n set means the record n's shot is not shown (the race camera is, instead) until its entry changes
  FreeViewCarState freeCar;                // 0x1DBFCA0 .. 0x1DBFCBC: the free view 2's filter: not part of the camera block the Replay's start clears, so `startReplayView` keeps it. It resets with a fresh `ViewRun` (a new race): harmless, the stage restarts the filter itself when the frame word is not the next one
  FreeViewTrackState freeTrack;            // 0x334A94 .. 0x334AA0 and 0x333B60: the free view 3's words: outside what 0x240F68 clears, so `startReplayView` keeps them
  std::int32_t node = 0;                   // 0x1D691BC: the course node the picture is made for (the node search from the eye while a shot shows, else the car's own)
  // The two bytes the sound driver reads (0x29F990, 0x29F558): set here, never cleared here.
  std::uint8_t cutNotice = 0;              // 0x1E373B9: 1 at a cut
  std::uint8_t shotNotice = 0;             // 0x1E373BA: the level an effects record asks for (0x2429D0), the demo's own switch
};

}  // namespace kamata::sim

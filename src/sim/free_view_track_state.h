#pragma once
// What the replay's free view 3 (free_view_track.h; the game's 0x21EFA8) keeps from one tick to the next, in its own include-light header so that the records that hold it (`DemoCameraState`) do not pull the
// stage's includes. The words are not in `SimState`. The eye's height smoothing (0x1DE0E24) and the pitch (0x1DE0E10) are `CameraState::eye.y` and `CameraState::angles.x`, not words of this record.
#include <cstdint>

namespace kamata::sim {

// 0x334A94 .. 0x334AA0 and 0x333B60 (gp - 0x5BDC .. gp - 0x5BD0 and gp - 0x6B10; gp is 0x33A670).
struct FreeViewTrackState {
  float drift = 0.0f;              // 0x334A94: the lateral drift angle the pad turns the camera about the course by (and that the idle step turns by itself)
  float heading = 0.0f;            // 0x334A98: the smoothed heading of the camera behind the car
  std::int32_t idle = 0;           // 0x334A9C: the ticks left before the idle step moves the drift again (set to 0x4B0 by a pad turn and by the cut)
  float distance = 0.0f;           // 0x334AA0: how far behind the car the camera stands, in world units (the cut sets it from the car's wheel base)
  float driftStep = 0.0f;          // 0x333B60: the idle step of the drift; its sign flips at each cut. The executable's word is 0x3B490FDB (`FreeTrackConstants::driftStepAtLoad`: only its sign is read, at the first cut),
                                   // so `makeViewRun` (view_run.h) seeds this member with it: a default state has 0. In the original the word lives for the whole session and carries from one race's replay to the next;
                                   // ours restarts with each race's `ViewRun` (register row D1118 records it). The other four words are 0 in the executable at load (0x334A94 .. 0x334AA0 read zero), as here.
};

}  // namespace kamata::sim

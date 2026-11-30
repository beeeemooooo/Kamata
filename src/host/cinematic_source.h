#pragma once
// The opening cinematic's scene, loaded and dropped at run time (docs/status/k8/memory.md P4): what the attract's policy (`AttractScenes`) and the cinematic's wait (`LoadingFlowScreen`) ask of it. The window's
// implementation is `live::CinematicStage`. Every call is on the thread that steps the flow (and draws).
#include "core/status.h"

namespace kamata::host {

class CinematicSource {
 public:
  virtual ~CinematicSource() = default;
  // The scene's load starts, unless it is in place or loading: at the cinematic's own wait (`LoadingFlowScreen`: the game loads its pack in that "Now Loading", owner 2026-11-24: load when the original game does it) and
  // at the boot for the first city (the window, which then has the logo poll it, `LogoFlowScreen`).
  virtual void load() = 0;
  // The cinematic is not shown for a while (the demo's turn, the menus, a race): its scene is dropped, and a load in progress with it (without waiting for it).
  virtual void release() = 0;
  // A tick of the logo or of the cinematic's wait: moves the load on and says whether the cinematic can be shown: `held` is false while the screen still animates (the scene's copies go a slice a tick, so that no
  // picture stalls) and true once its last picture is only held for the load (the copies go as fast as the copy ring takes them, a couple of its rounds a tick, so that the hold is the CPU load's alone):
  // its scene is in place, or the run does not hold (a reproducible run, which `finish` makes whole).
  virtual bool poll(bool held) = 0;
  // The wait before the cinematic ends: its scene is in place (a load that is not done is joined, and its copies submitted). Fails, saying why, when the scene could not be loaded or put on the GPU.
  virtual core::Status finish() = 0;
};

}  // namespace kamata::host

#pragma once
// Which demo the attract shows next and its race, as the screens of the flow and the race loop see them (docs/behaviour/demo-selector.md 6; D812, D813): the loading screen asks for the next one when its wait begins
// (`beginNext`, the plan that gives the wait its length, which starts the load: the game's demo load `0x217678` runs behind that animation, owner 2026-11-24, "load when the original game does it") and has it in place
// when the wait ends (`finish`); the demo screen and the race loop read
// the race in place through `session` and `frames` at every tick, so that a replaced demo is a pointer exchange behind this interface. The implementation loads the demo's race on another thread (`host::DemoStage`); the
// screens know none of that.
#include "core/live_sound_steps.h"
#include "core/status.h"
#include "host/demo_plan.h"

namespace kamata::host {

class RaceSession;
class FrameBuilder;
class RaceSound;

class DemoSource {
 public:
  virtual ~DemoSource() = default;
  // The attract has no use for the demo for a while (the cinematic's turn, the menus, a race: docs/status/k8/memory.md P3, P5b): the demo in place and the next one, loading or loaded, are dropped, scene
  // and race; the plan chosen stays the next one, which the next `beginNext` loads again. A source that holds nothing (the tests' fixed demos) does nothing.
  virtual void release() {}
  // The wait begins: chooses the next demo (once, until `finish`), starts its load when it is not the one in place or loading, and returns its plan. A second call changes nothing. The plan stays valid until the next call.
  virtual const DemoPlan& beginNext() = 0;
  // Called on every tick of the wait, on the thread that draws: moves the load on (the new scene's copies are submitted as soon as the load is done) and says whether the demo's race is loaded and ready for `finish` (the CPU side
  // only: the simulation never waits on the GPU). The wait holds its black tick until it is: a late CPU load delays the demo (it starts with the wait, as the game's does: ours takes longer than the wait's 144 ticks), it never stalls a picture.
  virtual bool poll() = 0;
  // The wait ends: the chosen demo's race is in place of the last one's (the call waits for its load if it is not done: the loader runs for about 3 s). Fails, saying why, when its load or its scene failed: the
  // demo before it is then still in place.
  virtual core::Status finish() = 0;
  // The wait has made the load's `srand` and knows the main loop's frame word at the demo's first tick (the flow's tick, not a table): the plan of the demo the wait is for takes it. The race the load made
  // already holds the plan's word at its start, which only a player's race reads (the demo's generator is the flow's, carried in at its first tick).
  virtual void setFrameWord(std::uint32_t frameWord) = 0;
  // The demo in place.
  virtual const DemoPlan& plan() const = 0;
  virtual RaceSession& session() = 0;
  virtual FrameBuilder& frames() = 0;
  // The sound of the demo in place (K8 A2), which the demo screen steps after each tick and which writes the run's ring when the source was lent one; nullptr for a source with no sound (the tests' fixed demos).
  virtual RaceSound* sound() { return nullptr; }
  // Whether the source's demos have their sound (each demo then renders its own block, `DemoFlowScreen::rendersSound`): asked when the flow is made, before any demo is in place.
  virtual bool demosHaveSound() { return sound() != nullptr; }
  // The options' volume settings (the game's global bytes at 0x334380), told by the menus whenever they step: the demos loaded from now on play at them, as the game's do. A source that ignores them plays the executable's own.
  virtual void useSoundSteps(const core::LiveSoundSteps& steps) { (void)steps; }
  // The music player's preview (docs/behaviour/menus/music_player_room.md; the game's race loader `0x217678` in mode 8 with hub +0xC = 1): starts the load of the preview of course group `group` at the time of day
  // `timeOfDay` and says whether there is one (false: this source has none, or the group has no preview table). Once started a second call changes nothing until `endPreview`. `poll` and `finish` then take it as
  // the demo they wait for; the attract's next demo stays chosen as it was (the preview is not a pick of the selector). `endPreview` drops the preview and gives the attract its next demo back.
  virtual bool beginPreview(std::int32_t group, std::int32_t timeOfDay) {
    (void)group;
    (void)timeOfDay;
    return false;
  }
  virtual void endPreview() {}
};

}  // namespace kamata::host

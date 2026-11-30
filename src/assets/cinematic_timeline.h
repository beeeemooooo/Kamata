#pragma once
// When each shot of the opening cinematic starts and how long it lasts (docs/behaviour/cinematic.md 1): the script's steps run over the shot rules and the camera tracks' lengths. A shot lasts its track's rows
// plus its pre-roll, or its card's ticks; the script goes on in the tick after a shot's last. The `End` step takes a tick of its own, and the tick after it is the first of the next mode.
#include <cstdint>
#include <vector>

#include "assets/cinematic_cameras.h"
#include "assets/cinematic_script.h"
#include "assets/cinematic_shots.h"
#include "core/outcome.h"

namespace kamata::assets {

struct CinematicTimelineShot {
  std::uint32_t shot = 0;        // the shot's number
  CinematicShotKind kind = CinematicShotKind::None;
  std::uint32_t firstTick = 0;
  std::uint32_t ticks = 0;       // pre-roll included
  std::uint32_t section = 0;     // the character pack's section: the track or the card
  std::uint32_t cameraRows = 0;  // the track's rows (zero for a card)
  std::uint32_t preroll = 0;
  std::uint8_t cars = 0;         // CinematicShotRule::cars
  std::uint8_t sceneChunk = 0;   // the chunk the script had selected (0 to 9)
  std::uint16_t flags = 0;       // the flags word the script had set

  std::uint32_t lastTick() const { return firstTick + ticks - 1; }
};

struct CinematicTimeline {
  std::vector<CinematicTimelineShot> shots;  // in the order the script plays them
  std::uint32_t endTick = 0;                 // the tick that runs the script's End step
  std::uint32_t nextModeTick = 0;            // endTick + 1: the first tick of the title
  std::uint32_t cameraRows = 0;              // the rows the played tracks hold
  std::uint32_t threeDTicks = 0;             // the ticks of 3D shots: rows plus pre-roll
};

// Plays the script. `firstTick` is the tick the script's first run happens in (366 after the set-up ticks 360 to 365; the caller's). Refuses a script that is not shots each followed by a Wait, a shot number the game
// has no case for, a 3D shot with no scene selected, a shot whose tick the flags do not run (the game would never end it) and an argument outside the pack.
core::Outcome<CinematicTimeline> buildCinematicTimeline(const CinematicScript& script, const CinematicCameras& cameras, std::uint32_t firstTick);

}  // namespace kamata::assets

#pragma once
// What the player may change about what a race's picture shows, with nothing of what the race does (ours; playtest 5, 2 and 3; kamata.ini `[display]` `draw_distance`; the
// switch `--draw-distance`). The view adapter applies them to the facts it makes (`host/view_adapter.h`); the simulation, the draw selection and every hash of them are the
// game's whatever these say. Depends on nothing.

namespace kamata::host {

inline constexpr bool kDefaultRearMirror = false;
inline constexpr unsigned kDefaultDrawDistance = 0;   // the game's: the blocks of the one list it baked for the viewer's section
inline constexpr unsigned kMaxDrawDistance = 16;      // sections on each side of the viewer's (`sim::kMaxReachSections`; the adapter asserts it)

struct ViewChoices {
  unsigned drawDistance = kDefaultDrawDistance;   // 0: the game's; N: the course blocks of the lists of the N sections on each side of the viewer's are drawn too
  // The one-player race's rear mirror (the game's option word 0x333B34, which nothing in the game sets). PARKED (owner, 2026-11-22: not for the launch; docs/status/k8/rear-mirror.md): only the developer's switch
  // --rear-mirror turns it on, no key of kamata.ini; it can hang the GPU at 1920 x 1080 and up. Its pass writes nothing of the state (sim::ViewRun::rearMirror).
  bool rearMirror = kDefaultRearMirror;

  bool operator==(const ViewChoices&) const = default;
};

}  // namespace kamata::host

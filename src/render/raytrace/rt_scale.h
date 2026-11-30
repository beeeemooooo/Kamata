#pragma once
// The look checkpoint's tuning numbers (K9, docs/status/k9/look-check.md), in the game's world units: where the test rays start and how far they go. A prototype's constants; RT2 and RT3 decide their own.
namespace kamata::render {

inline constexpr float kRtShadowKeep = 0.5f;          // what a shadowed pixel keeps: the game's shadow is black at alpha 0x40 (half)
inline constexpr float kRtRayLength = 60000.0f;       // the sun ray's and the mirror ray's length
inline constexpr float kRtBias = 1.5f;              // a test ray starts this far along the surface's normal
inline constexpr float kRtPlanarityTolerance = 0.3f;      // RT2: the planarity tolerance: a pixel whose steps to its two neighbours on an axis differ by more than this of the larger (a silhouette, a crease) casts no ray: its normal is not its own
inline constexpr float kRtBiasPerDistance = 0.0005f;  // ... and this much more per unit of distance from the camera (the depth's precision falls with it)

}  // namespace kamata::render

#pragma once
// The cinematic's camera: a row of a camera track (eye, lens, target, reference point) to the pose the picture takes (docs/behaviour/cinematic.md 3.2). `0x22CC50` stores the eye, the direction `target - eye` and the
// vector `eye - reference` and calls `0x2CA838`, a look-at: the view's z axis is the normalised direction, its x axis the normalised cross product of the second vector and the direction, its y axis z crossed with x; the pose is
// those rows and the eye (the world-to-view matrix `0x2CA838` makes is their inverse). Pure functions of the row and the constants.
#include "ui/cinematic/cinematic_plan.h"
#include "view/view_facts.h"

namespace kamata::ui {

// The pose, the fields of view of the lens (`2 atan(112 / (yScale * lens))` and `2 atan(320 / (xScale * lens))`, the cinematic's own scales) and the planes (the cinematic's near, the far).
view::CameraFacts cinematicCameraFacts(const CinematicCameraRow& row, const CinematicConstants& constants);

// The heading `0x22CC50` leaves in `0x1DE6D44` for the course draw: `atan2(dx, dz)` of the direction `target - eye`, as the flyover's yaw is. The game takes it through doubles; this is the float arctangent (the same to the
// last bit or two, unverified).
float cinematicHeading(const CinematicCameraRow& row);

}  // namespace kamata::ui

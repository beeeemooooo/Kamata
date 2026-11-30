#pragma once
// The race-start flyover's camera path as the simulation plays it (docs/formats/CAMERA_PATH.md; docs/behaviour/intro-camera.md): the race's camera-path file read through the selector the game's loader
// indexes (`readRaceCameraPath`) and its intro section converted to `sim::IntroPath` (`loadIntroPath`), and its sections 1 to 3 as `sim::DemoPath` (`loadDemoPath`). The one refusal of an intro with no shots (a race that would never leave its flyover) is here.
#include "assets/camera_path.h"
#include "assets/executable_image.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "load/race_data_load.h"
#include "load/race_selection.h"
#include "sim/demo_path.h"
#include "sim/intro_path.h"

namespace kamata::load {

// The camera-path file the race `selection` plays: the entry the executable's table names for its course group, sub and direction, read by `readEntry` and parsed.
core::Outcome<assets::CameraPath> readRaceCameraPath(const assets::ReleaseInfo& release, const assets::ExecutableImage& image, const RaceSelection& selection, const EntryReader& readEntry);

core::Outcome<sim::IntroPath> loadIntroPath(const assets::CameraPath& path);

// Sections 1 to 3 as `sim::DemoPath`, for the demo's camera (docs/behaviour/demo-camera.md). A section with no shots is refused (the camera would have nothing to pick; every file of the disc has some).
core::Outcome<sim::DemoPath> loadDemoPath(const assets::CameraPath& path);

}  // namespace kamata::load

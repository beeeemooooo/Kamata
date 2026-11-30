#pragma once
// `sim::CameraConstants` from the executable's data section: the words the race camera reads (docs/behaviour/view.md 9), each at the address the game's code reads it. Its own
// file beside `loadGameConstants` because the camera's record is held beside `SimData`, not in it.
#include "core/outcome.h"
#include "assets/executable_image.h"
#include "sim/camera_constants.h"

namespace kamata::load {

// Fails, naming the address, if a word the loader reads is not in the bytes the executable's file holds.
core::Outcome<sim::CameraConstants> loadCameraConstants(const assets::ExecutableImage& image);

}  // namespace kamata::load

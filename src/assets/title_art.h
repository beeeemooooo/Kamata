#pragma once
// The title screen's pictures (docs/behaviour/title-screen.md 3a): the run of packets the release row `TitleRelease::artChain` names, read with `readPictureRun`. The renderer finds what each picture means by
// the place the game's draws name: the block of the buffer and the rectangle's corner.
#include "assets/picture_run.h"
#include "assets/release.h"

namespace kamata::assets {

// The title's run (`release.title.artChain`).
core::Outcome<PictureRun> readTitleArt(const ExecutableImage& image, const ReleaseInfo& release);

}  // namespace kamata::assets

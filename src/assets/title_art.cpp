#include "assets/title_art.h"

namespace kamata::assets {

core::Outcome<PictureRun> readTitleArt(const ExecutableImage& image, const ReleaseInfo& release) { return readPictureRun(image, release.title.artChain, "the title's pictures"); }

}  // namespace kamata::assets

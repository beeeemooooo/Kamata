#include "host/attract_scenes.h"

namespace kamata::host {

void AttractScenes::titleBegins(bool demoNext) {
  if (cinematic_ == nullptr) return;   // (with no cinematic's scene here, either turn may show a demo: the demo is kept)
  if (demoNext) cinematic_->release();
  else demo_.release();
}

void AttractScenes::leave() {
  demo_.release();
  if (cinematic_ != nullptr) cinematic_->release();
}

}  // namespace kamata::host

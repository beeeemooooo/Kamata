#include "host/size_follow.h"

#include <string>

namespace kamata::host {

SizeFollow decideSizeFollow(std::uint32_t windowWidth, std::uint32_t windowHeight, std::uint32_t pictureWidth, std::uint32_t pictureHeight) {
  if (windowWidth == 0 || windowHeight == 0) return {SizeKind::Minimised, 0, 0};
  if (windowWidth == pictureWidth && windowHeight == pictureHeight) return {};
  return {SizeKind::Resized, windowWidth, windowHeight};
}

core::Status checkChainFollowed(std::uint32_t chainWidth, std::uint32_t chainHeight, std::uint32_t wantedWidth, std::uint32_t wantedHeight) {
  if (chainWidth == wantedWidth && chainHeight == wantedHeight) return core::done();
  return core::failed("the swap chain is " + std::to_string(chainWidth) + "x" + std::to_string(chainHeight) + " after a resize to " + std::to_string(wantedWidth) + "x" + std::to_string(wantedHeight));
}

std::optional<ResizeAt> ScheduledResize::due(std::uint64_t pictures) {
  if (!at_ || pictures < at_->afterPictures) return std::nullopt;
  const ResizeAt now = *at_;
  at_.reset();
  return now;
}

}  // namespace kamata::host

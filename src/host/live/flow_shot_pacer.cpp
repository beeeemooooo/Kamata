#include "host/live/flow_shot_pacer.h"

#include <cstdio>

#include "core/hash.h"
#include "host/live/picture_file.h"
#include "host/picture_series.h"

namespace kamata::host::live {

void FlowShotPacer::endFrame() {
  const std::uint64_t tick = ticks_();
  // A picture can step more than one tick (a late picture catches up): a listed tick it passed is written as this one, which the line says.
  const auto passed = left_.upper_bound(tick);
  if (passed != left_.begin()) {
    const std::uint64_t asked = *left_.begin();
    left_.erase(left_.begin(), passed);
    if (asked != tick) std::printf("flow shot: tick %llu was passed over; the picture after tick %llu is written for it\n", static_cast<unsigned long long>(asked), static_cast<unsigned long long>(tick));
    rhi::Texture& target = inner_.target();
    const std::string path = seriesPath(out_, std::to_string(tick));
    const auto hash = writePicture(device_, target, target.width(), target.height(), path);   // (waits for the picture; leaves the buffer a copy source)
    rhi::CommandList* list = device_.begin();
    list->use(&target, rhi::UsePresent);   // the buffer's last use before the present (rhi/present/swapchain.h)
    device_.submit(list);
    if (hash.ok()) std::printf("flow shot: tick %llu %s, pixel hash %s\n", static_cast<unsigned long long>(tick), path.c_str(), core::toHex16(hash.value).c_str());
    else if (error_.empty()) error_ = "--flow-shots: tick " + std::to_string(tick) + ": " + hash.error;
  }
  inner_.endFrame();
}

}  // namespace kamata::host::live

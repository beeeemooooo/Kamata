#include "host/live/mode_band_pictures.h"

#include <algorithm>
#include <chrono>
#include <cstdio>

namespace kamata::host::live {

void ModeBandPictures::sync(const view::MenuCallFrame& frame) {
  const std::optional<ModeBandRequest> request = MenuModeBand::requestOf(frame);
  if (!request || request == shown_) return;
  using Clock = std::chrono::steady_clock;
  const Clock::time_point begin = Clock::now();
  const auto picture = band_.picture(*request);
  ++stats_.requests;
  const bool failed = !picture.ok();
  if (failed) ++stats_.failures;
  const Clock::time_point decoded = Clock::now();
  recorder_.replaceSheet(band_.sheet(), failed ? MenuModeBand::blank() : picture.value);   // an item or frame the pack does not hold: the band is transparent, as the builder leaves it empty
  const Clock::time_point written = Clock::now();
  shown_ = request;   // a failed request too: it is not decoded again until the frame names another
  ++stats_.writes;
  stats_.decodeSeconds += std::chrono::duration<double>(decoded - begin).count();
  stats_.uploadSeconds += std::chrono::duration<double>(written - decoded).count();
  stats_.worstSeconds = std::max(stats_.worstSeconds, std::chrono::duration<double>(written - begin).count());
}

std::string ModeBandPictures::Stats::summary() const {
  char line[256];
  const double n = writes == 0 ? 1.0 : static_cast<double>(writes);
  std::snprintf(line, sizeof line, "the mode band was written %llu times (%llu requests the pack could not answer): decode %.3f ms and write %.3f ms on average, %.3f ms at worst", static_cast<unsigned long long>(writes),
                static_cast<unsigned long long>(failures), decodeSeconds * 1e3 / n, uploadSeconds * 1e3 / n, worstSeconds * 1e3);
  return line;
}

}  // namespace kamata::host::live

#include "host/live/shot_range_sink.h"

#include <cstdio>

#include "host/picture_series.h"

namespace kamata::host::live {

core::Outcome<std::uint64_t> ShotRangeSink::draw(const render::CommandStream* stream, SceneId scene) { return afterPicture(inner_.draw(stream, scene), stream == nullptr); }

core::Outcome<std::uint64_t> ShotRangeSink::drawViews(const render::FrameViews& views, SceneId scene) { return afterPicture(inner_.drawViews(views, scene), views.count == 0); }

core::Outcome<std::uint64_t> ShotRangeSink::afterPicture(core::Outcome<std::uint64_t> fence, bool blank) {
  if (!fence.ok()) return fence;
  const std::optional<std::uint64_t> tick = pictures_.onPicture(ticksRun_());
  if (!tick) return fence;
  const auto hash = writePicture(device_, target_, series_.width, series_.height, shotRangePath(series_.out, *tick));
  if (!hash.ok()) return core::Outcome<std::uint64_t>::failure("--shot-range: " + hash.error);
  if (summary_.written == 0) summary_.firstHash = hash.value;
  summary_.lastHash = hash.value;
  summary_.chain.add(hash.value);
  ++summary_.written;
  if (blank) {
    ++summary_.black;
    if (!saidBlank_) std::printf("shot range: tick %llu has no camera: its picture is black (said once; the black pictures are counted at the end)\n", static_cast<unsigned long long>(*tick));
    saidBlank_ = true;
  }
  return fence;
}

}  // namespace kamata::host::live

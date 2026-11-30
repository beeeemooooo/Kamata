#include "host/turntable_frames.h"

#include "assets/turntable_path.h"

namespace kamata::host {

core::Outcome<TurntableFrames> readTurntableFrames(assets::GameFiles& game) {
  using Result = core::Outcome<TurntableFrames>;
  const assets::EntryNumbers& entries = game.release().entries;
  const auto framesOf = [&](std::uint32_t entry, bool car) -> core::Outcome<std::int32_t> {
    const auto path = assets::readTurntablePath(game, entry, car);
    if (!path.ok()) return core::Outcome<std::int32_t>::failure(path.error);
    return core::Outcome<std::int32_t>::success(car ? assets::turntableCarFrames(path.value) : assets::turntableEngineFrames(path.value));
  };
  TurntableFrames out;
  for (std::uint32_t model = 0; model < entries.turntableCarPaths; ++model) {
    const auto frames = framesOf(entries.turntableCarPathFirst + model, true);
    if (!frames.ok()) return Result::failure(frames.error);
    out.car.push_back(frames.value);
  }
  for (std::uint32_t n = 0; n < entries.turntableEnginePaths; ++n) {
    const auto frames = framesOf(entries.turntableEnginePathFirst + n, false);
    if (!frames.ok()) return Result::failure(frames.error);
    out.engine.push_back(frames.value);
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::host

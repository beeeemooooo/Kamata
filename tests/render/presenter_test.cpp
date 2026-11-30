// The deterministic presenter (src/render/present/deterministic_presenter.h): the counter clock is the display, one picture to a tick or N, alpha from the
// table of the pacer. No device is made (the presenter never touches its target while timing). What each check protects is stated at it.
#include <cstdint>
#include <cstdio>
#include <memory>

#include "check.h"
#include "core/clock.h"
#include "render/present/deterministic_presenter.h"
#include "rhi/error.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;

namespace {

// A texture that is only an address: the presenter keeps it and hands it back, and never draws.
class StubTexture final : public rhi::Texture {
 public:
  uint64_t allocatedBytes() const override { return 0; }
};

Pacing fixedAt(std::uint32_t picturesPerTick) { return fixedPacing(picturesPerTick); }

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runPresenterUnit() {
  // Four pictures to a tick (240 Hz): the tick before every fourth picture, alpha 0, 1/4, 2/4, 3/4 (the table of deterministic mode), the counter clock one
  // period further each picture, and the display time the picture is given is the clock's at that moment. Run twice, it is the table both times.
  for (int run = 0; run < 2; ++run) {
    kamata::core::CounterClock clock(5'000);
    const auto target = std::make_shared<StubTexture>();
    DeterministicPresenter presenter(fixedAt(4), clock, target);
    CHECK(&presenter.target() == target.get());
    const float table[4] = {0.0f, 0.25f, 0.5f, 0.75f};
    for (std::uint32_t picture = 0; picture < 16; ++picture) {
      const FrameTiming timing = presenter.beginFrame();
      CHECK(timing.frame == picture);
      CHECK(timing.ticks == (picture % 4 == 0 ? 1u : 0u));
      CHECK(timing.alpha == table[picture % 4]);
      CHECK(timing.dropped == 0);
      CHECK(timing.display == 5'000 + static_cast<kamata::core::Nanoseconds>(picture) * fixedAt(4).framePeriod);
      presenter.endFrame();
    }
  }

  // One picture to a tick (60 Hz): a tick before every picture, drawn at the newest state.
  kamata::core::CounterClock clock;
  DeterministicPresenter sixty(fixedAt(1), clock, std::make_shared<StubTexture>());
  for (int picture = 0; picture < 8; ++picture) {
    const FrameTiming timing = sixty.beginFrame();
    CHECK(timing.ticks && timing.alpha == 1.0f);
  }
  CHECK(clock.now() == 8 * fixedAt(1).framePeriod);

  // No target is no presenter; the counter clock moves only when told.
  bool threw = false;
  try {
    DeterministicPresenter broken(fixedAt(1), clock, nullptr);
  } catch (const rhi::Error&) {
    threw = true;
  }
  CHECK(threw);
  kamata::core::CounterClock still(10);
  CHECK(still.now() == 10 && still.now() == 10);
  still.advance(5);
  CHECK(still.now() == 15);

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("presenter_unit: ok\n");
  return 0;
}

#include "ui/cinematic/cinematic_effects.h"

#include "core/trig.h"

namespace kamata::ui {
namespace {

constexpr std::int32_t kRingTicks = 0x80;          // `0x245F10`: the rings for `counter < 0x80`
constexpr std::int32_t kRingLead = 0x3C;           // `0x245AF8` is given the counter plus this
constexpr std::int32_t kFlashTicks = 0x1F;         // the flash for `counter < 0x1F`
constexpr std::uint32_t kRingStep = 0x30;          // the ring phase's step per count
constexpr std::uint32_t kRingSpacing = 0x140;      // and between one ring and the next
constexpr std::uint32_t kFadeSpan = 0x1000;        // a ring with a phase over this is not shown
constexpr std::uint32_t kRingSeed = 0x80;           // `0x245AF8` begins with `srand(0x80)` (`0x2D5F30`): every tick's draws start from the same state, so the rings do not move
constexpr float kTwoPow30 = 1073741824.0f;

// `0x245AF8`'s projection, built by `0x2CAA08` and three products of `0x2CA250` from immediates and the y scale: for a vector (x, y, z) the clip x is x * kScaleX * kFocal * 1 + z * kScaleZ * kCentre, the clip y is
// y * kScaleY * (kFocal * yScale) + z * kScaleZ * kCentre, and the clip w is z * kScaleZ (the clip matrix's translation row is not used: the vector's w is 0). The scales are the immediates 0x35340000, 0x34C80000, 0x33C80000.
constexpr float kScaleX = 6.7054749e-07f, kScaleY = 3.7252903e-07f, kScaleZ = 9.3132257e-08f;
constexpr float kFocal = 400.0f, kCentre = 2048.0f;
constexpr int kSteps = 4;
constexpr int kStepAngle = 16;                     // the angle seed's step from one step to the next
constexpr int kFirstDepth = 0x1900, kDepthStep = 0x40;   // the sprite's depth `0x245AF8` divides its size by
constexpr float kHalfWidth = 128.0f, kHalfHeight = 64.0f;   // the sprite's half size in the chip's 1/16 pixels at a depth of 16 w
constexpr std::int32_t kWindowLeft = 1728 * 16, kWindowTop = 1936 * 16;

// One step of one particle: `0x2CA410` (the pair turned by the sine of the angle), the projection (`0x2CACF8`: x and y over w to the chip's 1/16 pixels, w kept) and the sprite the packet holds, as pixels of the screen.
view::CinematicRingSprite ringStep(const std::array<float, 3>& a, const std::array<float, 3>& b, std::int32_t seed, int step, const CinematicConstants& constants) {
  const float t = core::gameSin(static_cast<float>(seed + kStepAngle * step) * constants.ringAngleScale);
  const float u = 1.0f - t;
  const float x = a[0] * t + b[0] * u, y = a[1] * t + b[1] * u, z = a[2] * t + b[2] * u;
  const float clipX = x * (kScaleX * kFocal) + z * (kScaleZ * kCentre);
  const float clipY = y * (kScaleY * (kFocal * constants.ringProjectionY)) + z * (kScaleZ * kCentre);
  const float clipW = z * kScaleZ;
  const float inverse = 1.0f / clipW;
  const float px = static_cast<float>(static_cast<std::int32_t>(clipX * inverse * 16.0f));
  const float py = static_cast<float>(static_cast<std::int32_t>(clipY * inverse * 16.0f));
  const float pw = static_cast<float>(static_cast<std::int32_t>(clipW * 16.0f));
  const float q = static_cast<float>(kFirstDepth - kDepthStep * step) / pw;
  const auto word = [](float v) { return static_cast<std::int32_t>(static_cast<std::uint16_t>(static_cast<std::int32_t>(v))); };   // the chip takes the low 16 bits of a vertex
  view::CinematicRingSprite s;
  s.x0 = static_cast<float>(word(px - kHalfWidth * q) - kWindowLeft) / 16.0f;
  s.y0 = static_cast<float>(word(py - kHalfHeight * q) - kWindowTop) / 8.0f;
  s.x1 = static_cast<float>(word(px + kHalfWidth * q) - kWindowLeft) / 16.0f;
  s.y1 = static_cast<float>(word(py + kHalfHeight * q) - kWindowTop) / 8.0f;
  return s;
}

// `0x242F50` for one channel: from `from` to `to` by `t`, held to 0..255 and cut to a whole number.
std::uint8_t blend(float t, std::uint8_t from, std::uint8_t to) {
  float v = (static_cast<float>(to) - static_cast<float>(from)) * t + static_cast<float>(from);
  if (v < 0.0f) v = 0.0f;
  if (v > 255.0f) v = 255.0f;
  return static_cast<std::uint8_t>(static_cast<int>(v));
}

}  // namespace

std::uint8_t cinematicBannerAlpha(std::int32_t counter) {
  float alpha = 0.0f;
  if (counter >= static_cast<std::int32_t>(kBannerFadeInFrom)) {
    if (counter < static_cast<std::int32_t>(kBannerHoldFrom)) {
      alpha = (static_cast<float>(counter - static_cast<std::int32_t>(kBannerFadeInFrom)) / static_cast<float>(kBannerHoldFrom - kBannerFadeInFrom)) * 128.0f;
    } else if (counter < static_cast<std::int32_t>(kBannerFadeOutFrom)) {
      alpha = 128.0f;
    } else if (counter < static_cast<std::int32_t>(kBannerEnd)) {
      alpha = (static_cast<float>(static_cast<std::int32_t>(kBannerEnd) - counter) / static_cast<float>(kBannerEnd - kBannerFadeOutFrom)) * 128.0f;
    }
  }
  return static_cast<std::uint8_t>(static_cast<int>(alpha));
}

CinematicRingsOut cinematicRings(std::int32_t counter, const CinematicConstants& constants, core::LibraryRandomStream& random, std::uint64_t& draws) {
  CinematicRingsOut out;
  if (counter < kRingTicks) {
    random.state = kRingSeed;
    const std::int32_t phase = counter + kRingLead;
    std::uint32_t base = static_cast<std::uint32_t>(phase) * kRingStep;
    const float greyT = static_cast<float>(phase) * 0.0078125f;
    const std::uint8_t grey = blend(greyT, 0x70, 0);
    const auto draw = [&]() {
      ++draws;
      return static_cast<float>(static_cast<std::int32_t>(random.value()));
    };
    for (int ring = 0; ring < 9; ++ring) {
      view::CinematicRing r;
      std::int32_t alpha = 0;
      if (base < kFadeSpan + 1) alpha = 0x80 - static_cast<std::int32_t>(base >> 5);
      r.alpha = static_cast<std::uint8_t>(alpha);
      const float alphaT = static_cast<float>(alpha) * 0.0078125f;
      r.colour = {grey, blend(alphaT, 0, grey), blend(alphaT, 0, grey)};
      for (int j = 0; j < 32; ++j) {
        view::CinematicRingParticle& p = r.particles[static_cast<std::size_t>(j)];
        const float ax = draw() - kTwoPow30, ay = draw() - kTwoPow30, az = draw() + 5.0f * kTwoPow30;
        const float bx = -draw(), by = draw() + constants.ringOffsetY, bz = draw() + 4.5f * kTwoPow30;
        const std::int32_t seed = static_cast<std::int32_t>(base + static_cast<std::uint32_t>(j) * 2u);
        for (int k = 0; k < kSteps; ++k) p.steps[static_cast<std::size_t>(k)] = ringStep({ax, ay, az}, {bx, by, bz}, seed, k, constants);
      }
      out.rings.push_back(r);
      base -= kRingSpacing;
    }
  }
  if (counter < kFlashTicks) {
    const float s = core::gameSin(static_cast<float>(counter) * constants.ringFlashStep);
    out.flashAlpha = static_cast<std::uint8_t>(static_cast<int>(128.0f - s * 128.0f));
  }
  return out;
}

}  // namespace kamata::ui

#include "ui/logo/dot_cloud.h"

#include "core/convert.h"

namespace kamata::ui {

namespace {

constexpr std::int32_t kStartTimer = 60;        // 0x2B7CC8: the timer a group starts at
constexpr std::int32_t kOutTicks = 5;           // 0x2B7DA8: the first scale is (60 - timer) / 5 ...
constexpr std::int32_t kBackFromTimer = 56;     // ... while the timer is 56 or more; below it the group is `Back`
constexpr float kBackDivisor = 55.0f;           // 0x425C0000: the scale of a group that is coming back is timer / 55
constexpr std::int32_t kAlphaCeiling = 2;       // a group's streak alpha is min(timer, 2)
constexpr float kFarScaleA = 1.0f;              // the word at +0xB0 of the game's object, set by 0x2B7CC8: the first point is never scaled

}  // namespace

ScaledPair scaledAbout(Point2 point, Point2 anchor, float firstScale, float secondScale) {
  // vsub, vmulx, vadd on the lanes the draw reads (x and y); the other two lanes are not kept.
  const float dx = point.x - anchor.x;
  const float dy = point.y - anchor.y;
  const float ax = dx * firstScale, ay = dy * firstScale;
  const float bx = dx * secondScale, by = dy * secondScale;
  return {{ax + anchor.x, ay + anchor.y}, {bx + anchor.x, by + anchor.y}};
}

DotCloud::DotCloud(const std::vector<LogoDot>& dots, const LogoConstants& constants) {
  anchorY_ = constants.anchorY;
  expansion_ = constants.expansion;
  records_.reserve(dots.size());
  for (const LogoDot& dot : dots) {
    Record r{};
    r.srcX = dot.x + kChipOffsetX;
    r.srcY = dot.y + kChipOffsetY + kDotDrop;
    r.red = dot.red;
    r.group = dot.group;
    records_.push_back(r);
  }
  state_.fill(GroupState::Idle);
  timer_.fill(kStartTimer);
  alpha_.fill(kAlphaCeiling);
}

void DotCloud::startGroup(std::size_t g) {
  state_[g] = GroupState::Out;
  if (g == 4) state_[5] = GroupState::Out;
}

void DotCloud::stepTimers() {
  for (std::size_t g = 0; g < view::kLogoGroups; ++g) {
    if (state_[g] == GroupState::Idle) continue;
    if (timer_[g] > 0) --timer_[g];
    alpha_[g] = timer_[g] < kAlphaCeiling + 1 ? timer_[g] : kAlphaCeiling;
  }
  for (Record& r : records_) {
    const std::size_t g = r.group;
    const Point2 point{static_cast<float>(r.srcX), static_cast<float>(r.srcY)};
    const Point2 anchor{kAnchorX, anchorY_};
    if (state_[g] == GroupState::Out) {
      // (60 - timer) / 5 scales the swing: the first scale (A) goes towards the word at +0xB0, the second (B) towards the word at +0xB4 (`expansion`).
      const float s = static_cast<float>(kStartTimer - timer_[g]) / static_cast<float>(kOutTicks);
      scaleA_ = (kFarScaleA - 1.0f) * s + 1.0f;
      scaleB_ = (expansion_ - 1.0f) * s + 1.0f;
      if (timer_[g] < kBackFromTimer) state_[g] = GroupState::Back;
    } else if (state_[g] == GroupState::Back) {
      const float s = static_cast<float>(timer_[g]) / kBackDivisor;
      scaleA_ = (kFarScaleA - 1.0f) * s + 1.0f;
      scaleB_ = (expansion_ - 1.0f) * s + 1.0f;
    }
    const ScaledPair pair = scaledAbout(point, anchor, scaleA_, scaleB_);
    r.p1x = pair.first.x;
    r.p1y = pair.first.y;
    r.p2x = pair.second.x;
    r.p2y = pair.second.y;
  }
}

std::uint8_t DotCloud::fogAt(std::int32_t counter, std::int32_t length) {
  const std::int32_t left = length - counter;
  return static_cast<std::uint8_t>((left * 256 - left) / length);
}

namespace {

float screenX(std::int32_t chip) { return static_cast<float>(chip - kChipOffsetX) / 16.0f; }
float screenY(std::int32_t chip) { return static_cast<float>(chip - kChipOffsetY) / 8.0f; }   // sixteenths of a field line; the screen has two lines to a field line

}  // namespace

void DotCloud::streaks(std::vector<view::LogoStreak>& out) const {
  out.clear();
  for (const Record& r : records_) {
    if (state_[r.group] == GroupState::Idle) continue;
    view::LogoStreak s;
    s.x1 = screenX(core::softFloatToInt32(r.p1x));
    s.y1 = screenY(core::softFloatToInt32(r.p1y));
    s.x2 = screenX(core::softFloatToInt32(r.p2x));
    s.y2 = screenY(core::softFloatToInt32(r.p2y));
    s.red = r.red;
    s.group = r.group;
    out.push_back(s);
  }
}

std::array<std::uint8_t, view::kLogoGroups> DotCloud::streakAlpha() const {
  std::array<std::uint8_t, view::kLogoGroups> out{};
  for (std::size_t g = 0; g < out.size(); ++g) out[g] = static_cast<std::uint8_t>(alpha_[g]);
  return out;
}

void DotCloud::points(std::vector<view::LogoDotPoint>& out) const {
  out.clear();
  out.reserve(records_.size());
  for (const Record& r : records_) out.push_back({screenX(r.srcX), screenY(r.srcY), r.red});
}

}  // namespace kamata::ui

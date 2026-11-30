#pragma once
// The logo's 2,729 red dots and the six group timers that scale them (docs/behaviour/logo-screen.md 3). The game's records of the dots (`0x2B78D0`), the lerp `0x2B7D70`, the timer step
// `0x2B7DA8`, the group start `0x2B7D48`, and the three resets of the settled picture and its fade (`0x2B8340`, `0x2B7AB0`, `0x2B7B40`), in the game's order and with its float operations, in the
// chip's own units (sixteenths of a pixel with the screen's offset) so that every value equals the game's. Pure: the state is a value the screen owns.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ui/logo/logo_constants.h"
#include "view/logo_frame.h"

namespace kamata::ui {

// The game's draw offset of the picture and the drop the loader adds to every dot's y (`0x2B78D0`: 0x68 sixteenths of a field line); a dot's place in the file has the offset taken off
// (`assets::LogoPoint`), the game's records have it on.
inline constexpr std::int32_t kChipOffsetX = 0x6C00;
inline constexpr std::int32_t kChipOffsetY = 0x7900;
inline constexpr std::int32_t kDotDrop = 0x68;
inline constexpr float kAnchorX = 32768.0f;

// A dot as the caller has it: the place in sixteenths of a pixel (x) and of a field line (y) with the chip's offset taken off and **without** the drop, the colour's red (1 to 216; green and blue
// are always 0 here) and the group (0 to 5).
struct LogoDot {
  std::int32_t x = 0, y = 0;
  std::uint8_t red = 0;
  std::uint8_t group = 0;
};

// What a group is doing: `Idle` until the part that owns it finishes, then `Out` (the timer's first four ticks, the streak's far end swings out) and `Back` (it swings back as the timer runs down).
enum class GroupState : std::uint8_t { Idle = 0, Out = 1, Back = 2 };

class DotCloud {
public:
  // The game's set-up of the cloud (`0x2B78D0` for the records, `0x2B7CC8` for the timers and the scale words): all groups idle, timers 60, the scales 1.
  DotCloud(const std::vector<LogoDot>& dots, const LogoConstants& constants);

  // `0x2B7D48`: group `g` starts (a part finished), and with the fourth part the sixth group too.
  void startGroup(std::size_t g);

  // `0x2B7DA8`: the six timers count down, then every dot is scaled about the anchor by its group's current scale.
  void stepTimers();

  // `0x2B7B40`: the fog coefficient of every dot for the fade's tick `counter` of `length` (255 at 0, 0 at `length`). The game's `0x2B8340` and `0x2B7AB0` put every dot back at its file place when
  // the picture settles; the places are never changed here, so `points` is that picture at any time.
  static std::uint8_t fogAt(std::int32_t counter, std::int32_t length);

  // The streaks of the dots whose group has started, in the game's order (`0x2B7F90`), and the groups' alpha.
  void streaks(std::vector<view::LogoStreak>& out) const;
  std::array<std::uint8_t, view::kLogoGroups> streakAlpha() const;
  // The dots as points at their file place (`0x2B83D0`).
  void points(std::vector<view::LogoDotPoint>& out) const;

  // Read-only views of the game's own words, for the V0 check against the generated functions (tests/v0/v0_logo.cpp).
  struct Record {
    std::int32_t srcX, srcY;      // the dot's place with the offset and the drop (the file's copy, which the game changes in place)
    float p1x, p1y, p2x, p2y;     // `0x2B7D70`'s two points (the record's +0x30 and +0x40)
    std::uint8_t red;
    std::uint8_t group;
  };
  const std::vector<Record>& records() const { return records_; }
  std::array<GroupState, view::kLogoGroups> states() const { return state_; }
  std::array<std::int32_t, view::kLogoGroups> timers() const { return timer_; }
  float scaleA() const { return scaleA_; }   // the game's word O+0xA8
  float scaleB() const { return scaleB_; }   // O+0xAC

private:
  std::vector<Record> records_;
  std::array<GroupState, view::kLogoGroups> state_{};
  std::array<std::int32_t, view::kLogoGroups> timer_{};
  std::array<std::int32_t, view::kLogoGroups> alpha_{};
  float anchorY_ = 0.0f, expansion_ = 0.0f;
  float scaleA_ = 1.0f, scaleB_ = 1.0f;   // the two scale words of the object: stale between dots, as the game's are
};

// `0x2B7D70` (pure): the point scaled about the anchor by two scales: p' = (p - a) * s + a, each operation one rounded float operation, for x and y.
struct Point2 {
  float x, y;
};
struct ScaledPair {
  Point2 first, second;
};
ScaledPair scaledAbout(Point2 point, Point2 anchor, float firstScale, float secondScale);

}  // namespace kamata::ui

#pragma once
// Kamata (not from Fukami). The full-screen display mode the player asks for (kamata.ini `fullscreen_resolution`): the desktop's own, where full screen is a borderless window at the
// display's mode and nothing is switched (the default), or a size, to which the display is switched while the game is full screen (`live/window.h`).
#include <cstdint>
#include <string_view>

namespace kamata::host {

struct FullScreenMode {
  std::uint32_t width = 0, height = 0;   // 0 x 0: the desktop's mode
  bool desktop() const { return width == 0 || height == 0; }
  bool operator==(const FullScreenMode&) const = default;
};

inline constexpr std::string_view kDesktopFullScreenMode = "desktop";   // the ini's word for the desktop's mode

}  // namespace kamata::host

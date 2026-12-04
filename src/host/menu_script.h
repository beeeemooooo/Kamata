#pragma once
// The developer's way to open the settings menu in a run no one is playing (ours, `--settings-menu-at T:N[:PAGE]`, plan S3): when the run has had T ticks the menu is opened, turned PAGE pages on, left up for N pictures
// and closed. It is how the data test shows the menu's picture and that opening and closing it changes neither the replay hash nor the audio hash. Pure: it only says which press to make; the run makes it.
//
// The tick is the one `--press` and `--settings-hold` count: the flow's tick in the flow, the race's own in `--race`. Loop thread only, from the host's event pump (host/settings_overlay.h).
#include <cstdint>
#include <optional>

#include "host/overlay_keys.h"

namespace kamata::host {

struct MenuPlan {
  std::uint64_t tick = 0;       // the menu opens at the first picture after this many ticks have run
  std::uint64_t pictures = 1;   // and is up for this many pictures after the page turns (at least 1)
  std::uint32_t page = 0;       // turned this many pages on after it opens
};

class MenuScript {
 public:
  explicit MenuScript(MenuPlan plan) : plan_(plan) {}

  // Called once for each picture, before the picture's ticks are decided, with the ticks the run has had: the press to make now, if any.
  std::optional<OverlayKey> advance(std::uint64_t ticks) {
    switch (state_) {
      case State::Waiting:
        if (ticks < plan_.tick) return std::nullopt;
        state_ = State::Open;
        return OverlayKey::Select;
      case State::Open:
        if (pagesTurned_ < plan_.page) {
          ++pagesTurned_;
          return OverlayKey::PageNext;
        }
        if (++shown_ < plan_.pictures) return std::nullopt;
        state_ = State::Done;
        return OverlayKey::Back;
      case State::Done: break;
    }
    return std::nullopt;
  }

 private:
  enum class State : std::uint8_t { Waiting, Open, Done };
  MenuPlan plan_;
  State state_ = State::Waiting;
  std::uint32_t pagesTurned_ = 0;
  std::uint64_t shown_ = 0;   // the pictures counted since the page turns were done (the opening picture and the turns' are not counted)
};

}  // namespace kamata::host

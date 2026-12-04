#pragma once
// What the windowing layer tells the run about the display the window is on (K10 B6, D2001). No SDL type: `Window::takeDisplayEvents` turns SDL's events into these.
#include <cstdint>
#include <optional>

namespace kamata::host {

enum class DisplayEvent : std::uint8_t {
  MovedToOtherDisplay,   // the window's display is another one (dragged across, the display it was on unplugged)
  ModeChanged,           // the window's display changed its mode or refresh rate (the desktop's resolution or refresh was set again)
  ScaleChanged,          // the window's display scale (DPI) changed: the pixel size follows through the size policy, the compositor's timing may follow too
  PacingChanged,         // ours, not the display's (settings plan S1b): the player changed the rate or variable refresh while the run goes; it settles and is applied as a display change is (`LiveSettings::setPacing`)
};

// What the window's display last said, kept to tell a real change from a repeat. SDL sends its scale and mode events at a window's creation and first sync too (and for a display's mode set again to
// what it was), with nothing changed: such an event is no display change, and a run that took it for one would re-arm its pacing for nothing. `changed` is true, and the value kept, only when `now`
// differs from the last known one. The values compared are SDL's stored ones (a scale, a mode's size and rate), read again for the event and never computed here, so they are compared exactly: a value
// that moved at all is a different display state, and a tolerance could hide a real step.
template <class T>
class LastKnown {
 public:
  explicit LastKnown(T value = T()) : last_(value) {}
  bool changed(const T& now) {
    if (now == last_) return false;
    last_ = now;
    return true;
  }
  void set(const T& now) { last_ = now; }   // the value the display has now, with no event for it (the run's start, the window on another display)
  const T& last() const { return last_; }

 private:
  T last_;
};

// A display mode as far as the run cares: the pixels, the refresh rate the mode reports (0: unspecified) and the pixel density.
struct DisplayModeValue {
  int width = 0;
  int height = 0;
  float refreshRate = 0.0f;
  float pixelDensity = 0.0f;
  bool operator==(const DisplayModeValue& other) const {
    return width == other.width && height == other.height && refreshRate == other.refreshRate && pixelDensity == other.pixelDensity;
  }
};

// What the window's display says now: the one seam over the windowing layer's reads (`Window` implements it over SDL; a test over made-up values), so the filter below needs no window.
class DisplayReads {
 public:
  virtual ~DisplayReads() = default;
  virtual float windowScale() const = 0;
  virtual float contentScale() const = 0;
  virtual DisplayModeValue currentMode() const = 0;
  virtual DisplayModeValue desktopMode() const = 0;
};

// Turns the windowing layer's display events into `DisplayEvent`s: only a value that differs from the last known one is a change (`LastKnown`). `seed` takes the display as it is (the window's creation, and
// its move to another display, which is itself the event: the values that came with the move are not changes of their own). Whether an event is of the window's display is the caller's to decide.
class DisplayEventFilter {
 public:
  explicit DisplayEventFilter(const DisplayReads& reads) : reads_(reads) { seed(); }
  void seed() {
    windowScale_.set(reads_.windowScale());
    contentScale_.set(reads_.contentScale());
    currentMode_.set(reads_.currentMode());
    desktopMode_.set(reads_.desktopMode());
  }
  DisplayEvent movedToOtherDisplay() {
    seed();
    return DisplayEvent::MovedToOtherDisplay;
  }
  std::optional<DisplayEvent> windowScaleEvent() { return when(windowScale_.changed(reads_.windowScale()), DisplayEvent::ScaleChanged); }
  std::optional<DisplayEvent> contentScaleEvent() { return when(contentScale_.changed(reads_.contentScale()), DisplayEvent::ScaleChanged); }
  std::optional<DisplayEvent> currentModeEvent() { return when(currentMode_.changed(reads_.currentMode()), DisplayEvent::ModeChanged); }
  std::optional<DisplayEvent> desktopModeEvent() { return when(desktopMode_.changed(reads_.desktopMode()), DisplayEvent::ModeChanged); }

 private:
  static std::optional<DisplayEvent> when(bool changed, DisplayEvent what) { return changed ? std::optional<DisplayEvent>(what) : std::nullopt; }

  const DisplayReads& reads_;
  LastKnown<float> windowScale_, contentScale_;
  LastKnown<DisplayModeValue> currentMode_, desktopMode_;
};

}  // namespace kamata::host

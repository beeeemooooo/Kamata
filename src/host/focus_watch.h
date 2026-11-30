#pragma once

// Whether a window's lack of input focus suspends the run (race-flow-host.md 5). Pure, so it is tested with no window.
//
// A run that is watched suspends only a window that has had the focus once and lost it (a player who clicked away). A window that never had it (a launch from a script, where Windows' foreground lock refuses the
// raise) is not suspended: it would wait for a click nobody gives. `everFocused` is the watch's memory: the caller keeps it between calls.
namespace kamata::host {

inline bool suspendedForFocus(bool watch, bool hasFocus, bool& everFocused) {
  if (hasFocus) everFocused = true;
  return watch && everFocused && !hasFocus;
}

}  // namespace kamata::host

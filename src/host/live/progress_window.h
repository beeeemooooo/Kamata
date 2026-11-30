#pragma once
// A small native window with a progress bar and a Cancel button, for a download that would otherwise look like a hang (the DLSS add-on, host/live/dlss_addon.h). Like the launch's yes/no dialog
// (launch_dialogs.h) it is the system's, in host/live. It is driven from the calling thread: `update` pumps the window's messages, so the download's progress callback keeps it alive.
#include <cstdint>
#include <memory>
#include <string>

namespace kamata::host::live {

class ProgressWindow {
 public:
  // Opens the window with `title` and `text` (the line over the bar). A system that cannot make it gives a window that does nothing and never cancels.
  ProgressWindow(const std::string& title, const std::string& text);
  ~ProgressWindow();
  ProgressWindow(const ProgressWindow&) = delete;
  ProgressWindow& operator=(const ProgressWindow&) = delete;

  // Shows `done` of `total` and handles the window's messages; false once the player pressed Cancel or closed the window.
  bool update(std::uint64_t done, std::uint64_t total);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::host::live

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>

#include "host/live/launch_dialogs.h"
#include "host/path_text.h"

// The Mac's dialogs of the launch (docs/status/k13/phase1.md, phase 3): SDL3's own message boxes and file dialog, and a small SDL window with a bar for the unpacking. The same words as the Windows ones
// (launch_dialogs.cpp). They run before the game's window, so each one starts SDL's video system for as long as it needs it and gives it back.

namespace kamata::host::live {

namespace fs = std::filesystem;

namespace {

// SDL's video system, held for one dialog: the file dialog and the progress window need it, the message boxes do not.
class VideoSystem {
 public:
  VideoSystem() : started_(SDL_InitSubSystem(SDL_INIT_VIDEO)) {}
  ~VideoSystem() {
    if (started_) SDL_QuitSubSystem(SDL_INIT_VIDEO);
  }
  VideoSystem(const VideoSystem&) = delete;
  VideoSystem& operator=(const VideoSystem&) = delete;
  bool started() const { return started_; }

 private:
  bool started_;
};

// A message box over no window; the same text goes to standard error for the log. Returns the id of the button pressed, or -1 when the box could not be shown (no window server, a remote shell).
int ask(const std::string& caption, const std::string& text, SDL_MessageBoxFlags icon, const SDL_MessageBoxButtonData* buttons, int count) {
  std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
  SDL_MessageBoxData box{};
  box.flags = icon;
  box.title = caption.c_str();
  box.message = text.c_str();
  box.numbuttons = count;
  box.buttons = buttons;
  int pressed = -1;
  if (!SDL_ShowMessageBox(&box, &pressed)) {
    std::fprintf(stderr, "kamata: no dialog could be shown (%s)\n", SDL_GetError());
    return -1;
  }
  return pressed;
}

// Two buttons: the first (Return) answers `true`, the second (Escape) `false`.
bool askTwo(const std::string& caption, const std::string& text, SDL_MessageBoxFlags icon, const char* yes, const char* no) {
  const SDL_MessageBoxButtonData buttons[] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, no}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, yes}};
  return ask(caption, text, icon, buttons, 2) == 1;
}

// The file dialog's answer, written by SDL's callback on the main thread while `pickChd` pumps the events.
struct PickAnswer {
  bool done = false;
  std::optional<fs::path> file;
};

void SDLCALL pickDone(void* user, const char* const* files, int) {
  PickAnswer& answer = *static_cast<PickAnswer*>(user);
  if (files != nullptr && files[0] != nullptr) answer.file = pathFromUtf8(files[0]);   // null: the dialog failed; an empty list: cancelled
  answer.done = true;
}

// The unpacking's window: a bar drawn on the window's own surface (no text: the title says what is done), closed or Escape to cancel. Without a window (SDL refused it), the unpacking runs unseen.
class ProgressWindow {
 public:
  ProgressWindow() {
    window_ = SDL_CreateWindow("Kamata: unpacking the game's files", kWidth, kHeight, 0);
    if (window_ != nullptr) draw(0);
  }
  ~ProgressWindow() {
    if (window_ != nullptr) SDL_DestroyWindow(window_);
  }
  ProgressWindow(const ProgressWindow&) = delete;
  ProgressWindow& operator=(const ProgressWindow&) = delete;

  // Moves the bar when the whole percent changes and handles the window's events; false once the player closed the window or pressed Escape.
  bool show(const ExtractProgress& p) {
    if (window_ == nullptr) return true;
    const std::uint64_t total = p.bytesTotal > 0 ? p.bytesTotal : 1;
    const int percent = static_cast<int>(std::min<std::uint64_t>(p.bytesDone * 100 / total, 100));
    if (percent != percent_) draw(percent);
    for (SDL_Event event; SDL_PollEvent(&event);) {
      if (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED || event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)) cancelled_ = true;
    }
    return !cancelled_;
  }

 private:
  static constexpr int kWidth = 460, kHeight = 70, kMargin = 20;

  void draw(int percent) {
    percent_ = percent;
    const std::string title = "Kamata: unpacking the game's files, " + std::to_string(percent) + "% (Escape cancels)";
    SDL_SetWindowTitle(window_, title.c_str());
    SDL_Surface* surface = SDL_GetWindowSurface(window_);
    if (surface == nullptr) return;
    const SDL_PixelFormatDetails* format = SDL_GetPixelFormatDetails(surface->format);
    const auto color = [&](Uint8 r, Uint8 g, Uint8 b) { return SDL_MapRGB(format, nullptr, r, g, b); };
    SDL_FillSurfaceRect(surface, nullptr, color(40, 40, 44));
    const SDL_Rect track{kMargin, kHeight / 2 - 9, surface->w - 2 * kMargin, 18};
    SDL_FillSurfaceRect(surface, &track, color(90, 90, 96));
    SDL_Rect done = track;
    done.w = track.w * percent / 100;
    SDL_FillSurfaceRect(surface, &done, color(70, 160, 255));
    SDL_UpdateWindowSurface(window_);
  }

  SDL_Window* window_ = nullptr;
  int percent_ = -1;
  bool cancelled_ = false;
};

}  // namespace

void showLaunchMessage(const std::string& title, const std::string& body, bool error) {
  std::fprintf(stderr, "%s: %s\n", title.c_str(), body.c_str());
  if (!SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, title.c_str(), body.c_str(), nullptr)) std::fprintf(stderr, "kamata: no dialog could be shown (%s)\n", SDL_GetError());
}

bool askLaunchQuestion(const std::string& title, const std::string& body) { return askTwo(title, body, SDL_MESSAGEBOX_WARNING, "Yes", "No"); }

bool askLaunchNotice(const std::string& title, const std::string& body) { return askTwo(title, body, SDL_MESSAGEBOX_INFORMATION, "Yes", "No"); }

bool SystemDiscSetupUi::welcome(const fs::path& target) {
  const std::string text = "To play, Kamata needs the game's files from your own disc: Ridge Racer V for the PlayStation 2, the USA release (SLUS-20002), as a CHD disc image.\n\n"
                           "Kamata checks the image, then unpacks the files once (about 650 MB) into\n    " + utf8Of(target) +
                           "\nAfter that the disc image is no longer needed.\n\nPress OK to choose the CHD file, or Cancel to quit.";
  return askTwo("Kamata: first start", text, SDL_MESSAGEBOX_INFORMATION, "OK", "Cancel");
}

std::optional<fs::path> SystemDiscSetupUi::pickChd() {
  const VideoSystem video;
  if (!video.started()) return std::nullopt;
  static const SDL_DialogFileFilter kChdOnly[] = {{"CHD disc image", "chd"}};
  const SDL_PropertiesID properties = SDL_CreateProperties();
  SDL_SetPointerProperty(properties, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, const_cast<SDL_DialogFileFilter*>(kChdOnly));
  SDL_SetNumberProperty(properties, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, 1);
  SDL_SetStringProperty(properties, SDL_PROP_FILE_DIALOG_TITLE_STRING, "Kamata: your Ridge Racer V (USA) CHD");
  SDL_SetStringProperty(properties, SDL_PROP_FILE_DIALOG_ACCEPT_STRING, "Use this disc");
  PickAnswer answer;
  SDL_ShowFileDialogWithProperties(SDL_FILEDIALOG_OPENFILE, pickDone, &answer, properties);
  SDL_DestroyProperties(properties);
  while (!answer.done) SDL_WaitEventTimeout(nullptr, 50);   // the dialog answers on this thread, from the event loop
  return answer.file;
}

DiscExtraction SystemDiscSetupUi::showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) {
  const VideoSystem video;
  ProgressWindow window;
  return extract([&window](const ExtractProgress& p) { return window.show(p); });
}

}  // namespace kamata::host::live

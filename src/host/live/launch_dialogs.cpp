#include "host/live/launch_dialogs.h"

#include <cstdio>

#include "host/path_text.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>
#endif

namespace kamata::host::live {

namespace fs = std::filesystem;

#ifdef _WIN32

namespace {

using Microsoft::WRL::ComPtr;

// UTF-8 text as the system's dialogs take it (UTF-16), through the path type that already converts between the two.
std::wstring wide(const std::string& utf8) { return pathFromUtf8(utf8).wstring(); }

// The shell's dialogs are COM objects that want a single-threaded apartment on the thread that shows them. Held for one dialog; released only if this object began it (SDL may already have).
class Apartment {
 public:
  Apartment() : mine_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) {}
  ~Apartment() {
    if (mine_) CoUninitialize();
  }
  Apartment(const Apartment&) = delete;
  Apartment& operator=(const Apartment&) = delete;

 private:
  bool mine_;
};

// A message box over no window, brought to the front; the same text goes to standard error for the log.
int ask(const std::string& caption, const std::string& text, UINT style) {
  std::fprintf(stderr, "%s: %s\n", caption.c_str(), text.c_str());
  const std::wstring c = wide(caption), t = wide(text);
  return MessageBoxW(nullptr, t.c_str(), c.c_str(), style | MB_TOPMOST | MB_SETFOREGROUND);
}

// The shell's progress window while the disc is unpacked: shown on its own thread by the shell, so the unpacking may block this one. Without it (the shell refused), the unpacking runs unseen.
class ProgressWindow {
 public:
  ProgressWindow() {
    if (FAILED(CoCreateInstance(CLSID_ProgressDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog_)))) return;
    dialog_->SetTitle(L"Kamata: first start");
    dialog_->SetLine(1, L"Unpacking the game's files from your disc image", FALSE, nullptr);
    dialog_->SetLine(2, L"This happens once; later starts read the unpacked files.", FALSE, nullptr);
    dialog_->SetCancelMsg(L"Cancelling: nothing is kept.", nullptr);
    if (FAILED(dialog_->StartProgressDialog(nullptr, nullptr, PROGDLG_NORMAL | PROGDLG_AUTOTIME | PROGDLG_NOMINIMIZE, nullptr))) dialog_.Reset();
  }
  ~ProgressWindow() {
    if (dialog_) dialog_->StopProgressDialog();
  }
  ProgressWindow(const ProgressWindow&) = delete;
  ProgressWindow& operator=(const ProgressWindow&) = delete;

  // Moves the bar when the whole percent changes; false once the player pressed Cancel.
  bool show(const ExtractProgress& p) {
    if (!dialog_) return true;
    const std::uint64_t total = p.bytesTotal > 0 ? p.bytesTotal : 1;
    const int percent = static_cast<int>(p.bytesDone * 100 / total);
    if (percent != percent_) {
      percent_ = percent;
      dialog_->SetProgress(static_cast<DWORD>(percent), 100);
    }
    return !dialog_->HasUserCancelled();
  }

 private:
  ComPtr<IProgressDialog> dialog_;
  int percent_ = -1;
};

}  // namespace

void showLaunchMessage(const std::string& title, const std::string& body, bool error) { ask(title, body, MB_OK | (error ? MB_ICONERROR : MB_ICONINFORMATION)); }

bool askLaunchQuestion(const std::string& title, const std::string& body) { return ask(title, body, MB_YESNO | MB_ICONWARNING) == IDYES; }

bool askLaunchNotice(const std::string& title, const std::string& body) { return ask(title, body, MB_YESNO | MB_ICONINFORMATION) == IDYES; }

bool SystemDiscSetupUi::welcome(const fs::path& target) {
  const std::string text = "To play, Kamata needs the game's files from your own disc: Ridge Racer V for the PlayStation 2, the USA release (SLUS-20002), as a CHD disc image.\n\n"
                           "Kamata checks the image, then unpacks the files once (about 650 MB) into\n    " + utf8Of(target) +
                           "\nAfter that the disc image is no longer needed.\n\nPress OK to choose the CHD file, or Cancel to quit.";
  return ask("Kamata: first start", text, MB_OKCANCEL | MB_ICONINFORMATION) == IDOK;
}

std::optional<fs::path> SystemDiscSetupUi::pickChd() {
  const Apartment apartment;
  ComPtr<IFileOpenDialog> picker;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&picker)))) return std::nullopt;
  static constexpr COMDLG_FILTERSPEC kChdOnly[] = {{L"CHD disc image", L"*.chd"}};
  picker->SetFileTypes(1, kChdOnly);
  picker->SetTitle(L"Kamata: your Ridge Racer V (USA) CHD");
  picker->SetOkButtonLabel(L"Use this disc");
  FILEOPENDIALOGOPTIONS flags = 0;
  if (SUCCEEDED(picker->GetOptions(&flags))) picker->SetOptions(flags | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST | FOS_FILEMUSTEXIST);
  if (FAILED(picker->Show(nullptr))) return std::nullopt;   // cancelled, or the dialog could not open
  ComPtr<IShellItem> chosen;
  if (FAILED(picker->GetResult(&chosen))) return std::nullopt;
  PWSTR text = nullptr;
  if (FAILED(chosen->GetDisplayName(SIGDN_FILESYSPATH, &text))) return std::nullopt;
  fs::path file(text);
  CoTaskMemFree(text);
  return file;
}

DiscExtraction SystemDiscSetupUi::showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) {
  const Apartment apartment;
  ProgressWindow window;
  return extract([&window](const ExtractProgress& p) { return window.show(p); });
}

#else

void showLaunchMessage(const std::string& title, const std::string& body, bool error) { std::fprintf(stderr, "%s%s: %s\n", error ? "error: " : "", title.c_str(), body.c_str()); }
bool askLaunchQuestion(const std::string& title, const std::string& body) {
  std::fprintf(stderr, "%s: %s\n", title.c_str(), body.c_str());
  return false;
}
bool askLaunchNotice(const std::string& title, const std::string& body) {
  std::fprintf(stderr, "%s: %s\n", title.c_str(), body.c_str());
  return false;
}
bool SystemDiscSetupUi::welcome(const fs::path&) { return false; }
std::optional<fs::path> SystemDiscSetupUi::pickChd() { return std::nullopt; }
DiscExtraction SystemDiscSetupUi::showProgress(const std::function<DiscExtraction(const ExtractProgressFn&)>& extract) { return QuietDiscSetupUi().showProgress(extract); }

#endif

}  // namespace kamata::host::live

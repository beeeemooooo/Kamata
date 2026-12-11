#include "host/live/user_data.h"

#include <SDL3/SDL.h>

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
#endif

namespace kamata::host::live {

namespace fs = std::filesystem;

namespace {

// The folder of the running program; empty when the system gives no path.
fs::path exeFolder() {
  const char* base = SDL_GetBasePath();   // the exe's folder (GetModuleFileNameW on Windows), ending with a separator; SDL keeps the string
  if (base == nullptr || base[0] == 0) return {};
  return pathFromUtf8(base).parent_path();
}

}  // namespace

fs::path oldUserFolder() {
#ifdef _WIN32
  PWSTR roaming = nullptr;   // SDL's preference path is this folder plus Kamata\Kamata; asked here so that the old folder is not made where there is none
  fs::path folder;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &roaming)) && roaming != nullptr) folder = fs::path(roaming) / L"Kamata" / L"Kamata";
  CoTaskMemFree(roaming);
  return folder;
#else
  // The Mac: ~/Library/Application Support/Kamata (SDL's preference path of no organisation); the Windows folder's two levels are the vendor's and the program's. SDL makes the folder when it
  // is missing (its Cocoa SDL_GetPrefPath calls mkdir), so on the Mac it exists after every start, bundled or not.
  char* pref = SDL_GetPrefPath(nullptr, "Kamata");
  if (pref == nullptr) return {};
  fs::path folder = pathFromUtf8(pref);
  if (!folder.has_filename()) folder = folder.parent_path();   // SDL ends the path with a separator
  SDL_free(pref);
  return folder;
#endif
}

DataRoot userDataRoot() {
  const fs::path exe = exeFolder();
#ifdef __APPLE__
  if (insideAppBundle(exe)) return bundledDataRoot(oldUserFolder());   // Kamata.app on the Mac: ~/Library/Application Support/Kamata, never inside the signed bundle (Windows never asks)
#endif
  return chooseDataRoot(exe, oldUserFolder());
}

std::string logFilePath(const DataRoot& root, bool logFile) {
  const char* named = SDL_getenv("KAMATA_LOG_FILE");
  if (named != nullptr && named[0] != 0) return named;
  if (!logFile || root.folder.empty()) return {};
  return narrowPathOf(root.folder / "kamata.log").value_or(std::string());   // a folder the code page cannot name: no log file, never a throw before the crash report is set up
}

std::string ffbLogFilePath(const DataRoot& root, bool wanted) {
  if (const char* flag = SDL_getenv("KAMATA_FFB_LOG"); flag != nullptr && flag[0] != 0) {
    const std::string v = flag;
    wanted = v == "1" || v == "on" || v == "true" || v == "yes";
  }
  if (!wanted || root.folder.empty()) return {};
  return narrowPathOf(root.folder / "kamata_ffb.log").value_or(std::string());
}

std::string activeCodePageName() {
#ifdef _WIN32
  const UINT page = GetACP();
  return page == CP_UTF8 ? std::string("UTF-8") : std::to_string(page);
#else
  return "UTF-8";
#endif
}

bool logFileNamedByLauncher() {
  const char* named = SDL_getenv("KAMATA_LOG_FILE");
  return named != nullptr && named[0] != 0;
}

}  // namespace kamata::host::live

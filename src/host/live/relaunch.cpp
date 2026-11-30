#include "host/live/relaunch.h"

#include <filesystem>
#include <iterator>

#include "host/path_text.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace kamata::host::live {

namespace {

std::string quoted(const std::string& argument) {
  if (!argument.empty() && argument.find_first_of(" \t\n\v\"") == std::string::npos) return argument;
  std::string out = "\"";
  for (std::size_t i = 0;; ++i) {
    std::size_t backslashes = 0;
    while (i < argument.size() && argument[i] == '\\') ++i, ++backslashes;
    if (i == argument.size()) {
      out.append(backslashes * 2, '\\');
      break;
    }
    if (argument[i] == '"') out.append(backslashes * 2 + 1, '\\');
    else out.append(backslashes, '\\');
    out += argument[i];
  }
  return out + "\"";
}

}  // namespace

std::string relaunchCommandLine(const std::string& exe, const std::vector<std::string>& args) {
  std::string line = quoted(exe);
  for (const std::string& argument : args) line += " " + quoted(argument);
  return line;
}

bool relaunch(const std::vector<std::string>& args) {
#ifdef _WIN32
  wchar_t exe[32768];
  const DWORD length = GetModuleFileNameW(nullptr, exe, static_cast<DWORD>(std::size(exe)));
  if (length == 0 || length >= std::size(exe)) return false;
  std::wstring line = pathFromUtf8(relaunchCommandLine(utf8Of(std::filesystem::path(exe)), args)).wstring();
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return true;
#else
  (void)args;
  return false;
#endif
}

}  // namespace kamata::host::live

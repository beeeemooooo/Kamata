// `kamata` started as a shortcut starts it (host/live/console.h): no standard handles and no terminal. What it says must reach the log file, both streams, with its exit code; and a run given
// only an error file and no terminal writes its error there. Windows only (the program is a windowed one only there).
//
// Usage: kamata_console_launch_check <kamata.exe> <work folder>. Exit 0 when every case holds, 1 otherwise.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

namespace fs = std::filesystem;

// The run that says something on each stream and fails: the camera cycle's notice on the output, the missing disc on the error.
constexpr const wchar_t* kArguments = L" --race --headless --disc nowhere";
constexpr int kExpectedExit = 2;   // host/race_command.h kRaceExitError

std::string readAll(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

// Starts `exe` detached from any terminal, with `out` and `err` as its standard handles (null: none), and returns its exit code, or -1 if it could not be started.
int launch(const fs::path& exe, HANDLE out, HANDLE err) {
  std::wstring command = L"\"" + exe.wstring() + L"\"" + kArguments;
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  startup.dwFlags = STARTF_USESTDHANDLES;
  startup.hStdInput = nullptr;
  startup.hStdOutput = out;
  startup.hStdError = err;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, DETACHED_PROCESS, nullptr, nullptr, &startup, &process)) return -1;
  WaitForSingleObject(process.hProcess, 120000);
  DWORD code = 0;
  GetExitCodeProcess(process.hProcess, &code);
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return static_cast<int>(code);
}

bool check(bool holds, const char* what) {
  std::printf("%s: %s\n", holds ? "yes" : "NO", what);
  return holds;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: kamata_console_launch_check <kamata.exe> <work folder>\n");
    return 2;
  }
  const fs::path exe = argv[1], work = argv[2];
  fs::create_directories(work);
  SetEnvironmentVariableW(L"KAMATA_DEBUG_CAMERA_CYCLE", L"1");
  // A shortcut's parent (Explorer) has no terminal; this launcher's, ctest's, would be the one `kamata` attaches to. Its own output still goes to ctest's pipes.
  FreeConsole();
  bool all = true;

  // No handles at all: the log file holds both streams.
  const fs::path log = work / "kamata.log";
  fs::remove(log);
  SetEnvironmentVariableW(L"KAMATA_LOG_FILE", log.wstring().c_str());
  const int code = launch(exe, nullptr, nullptr);
  const std::string text = readAll(log);
  all &= check(code == kExpectedExit, "no handles: the run's exit code");
  all &= check(text.find("debug: the camera button") != std::string::npos, "no handles: the output stream's line is in the log");
  all &= check(text.find("the disc: ") != std::string::npos, "no handles: the error stream's line is in the log");
  if (!all) std::printf("exit code %d; the log:\n%s\n", code, text.c_str());

  // A second start keeps the first run's log as `kamata.prev.log` (playtest 2 A: a crash's log survives one more launch) and writes its own.
  const fs::path previous = work / "kamata.prev.log";
  fs::remove(previous);
  std::ofstream(log, std::ios::app) << "the first run's mark\n";
  const int again = launch(exe, nullptr, nullptr);
  const std::string kept = readAll(previous), fresh = readAll(log);
  all &= check(again == kExpectedExit, "second start: the run's exit code");
  all &= check(kept.find("the first run's mark") != std::string::npos && kept.find("the disc: ") != std::string::npos, "second start: the first run's log is kamata.prev.log");
  all &= check(fresh.find("the first run's mark") == std::string::npos && fresh.find("the disc: ") != std::string::npos, "second start: kamata.log is the second run's alone");

  // Only an error file and no terminal: the error goes to the file (the output is lost, as a console program's would be), and no log file is made.
  const fs::path errors = work / "errors.txt", unused = work / "unused.log";
  fs::remove(unused);
  SetEnvironmentVariableW(L"KAMATA_LOG_FILE", unused.wstring().c_str());
  SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
  const HANDLE errFile = CreateFileW(errors.wstring().c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  const int errCode = launch(exe, nullptr, errFile);
  CloseHandle(errFile);
  const std::string errText = readAll(errors);
  all &= check(errCode == kExpectedExit, "error file only: the run's exit code");
  all &= check(errText.find("the disc: ") != std::string::npos, "error file only: the error is in the file");
  all &= check(!fs::exists(unused), "error file only: no log file");
  if (errText.find("the disc: ") == std::string::npos) std::printf("exit code %d; the file:\n%s\n", errCode, errText.c_str());
  return all ? 0 : 1;
}

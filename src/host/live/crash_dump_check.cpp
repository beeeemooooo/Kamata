// The crash dump (host/live/crash_dump.h, K10 H1) as a program that crashes on purpose: the test `host_crash_dump`'s own check. It lives here, not in tests/, because it needs the Windows headers (the layering rule),
// and the test-only switch that makes it fault is its own: nothing of it is in `kamata.exe`.
//
// Usage: kamata_crash_dump_check <work folder>                      the check: starts itself twice (a fault, an exception nothing caught), each in a folder of its own, and looks for the dump
//        kamata_crash_dump_check --crash <folder> fault|terminate   the child: installs the crash handlers as the program does (log: <folder>\kamata.log, no dialog) and crashes
// Exit 0 when every case holds, 1 otherwise.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>

#include "host/live/console.h"

namespace {

namespace fs = std::filesystem;

// Recurses until the stack is gone (through a pointer and with a frame that is used, so that no optimiser makes it a loop).
int recurse(int depth) {
  volatile char frame[2048];
  frame[0] = static_cast<char>(depth);
  volatile auto deeper = &recurse;
  return deeper(depth + 1) + frame[0];
}

int crash(const fs::path& folder, const std::string& how) {
  using namespace kamata::host::live;
  reportCrashes(ConsoleKind::LogFile, (folder / "kamata.log").string(), /*showDialog=*/false);
  if (how == "twice") {   // two threads fault together: the handler reports the first and only the first (one dump, no second report)
    std::atomic<int> ready{0};
    std::thread other([&] {
      ++ready;
      while (ready.load() < 2) std::this_thread::yield();
      RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
    });
    ++ready;
    while (ready.load() < 2) std::this_thread::yield();
    RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);
    other.join();
  }
  if (how == "overflow") {   // the stack runs out: the filter is reached on a thread with nearly no stack, and the dump is written by another
    volatile auto deeper = &recurse;
    deeper(1);
  }
  if (how == "fault") RaiseException(EXCEPTION_ACCESS_VIOLATION, 0, 0, nullptr);   // an access violation reaching the unhandled-exception filter
  std::terminate();                                                             // an exception nothing caught: the terminate handler
}

bool check(bool holds, const char* what) {
  std::printf("%s: %s\n", holds ? "yes" : "NO", what);
  return holds;
}

// Starts this program as the child `how` in `folder` and returns its exit code, or -1 when it could not be started or did not end in a minute (it is then killed).
int runChild(const std::wstring& self, const fs::path& folder, const char* how) {
  std::wstring command = L"\"" + self + L"\" --crash \"" + folder.wstring() + L"\" " + std::wstring(how, how + std::char_traits<char>::length(how));
  STARTUPINFOW startup{};
  startup.cb = sizeof startup;
  PROCESS_INFORMATION process{};
  if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return -1;
  int code = -1;
  if (WaitForSingleObject(process.hProcess, 60000) == WAIT_OBJECT_0) {
    DWORD exit = 0;
    GetExitCodeProcess(process.hProcess, &exit);
    code = static_cast<int>(exit);
  } else {
    TerminateProcess(process.hProcess, 1);
  }
  CloseHandle(process.hThread);
  CloseHandle(process.hProcess);
  return code;
}

// The one dump of `folder`: its path, or empty when there is none or more than one.
fs::path theDump(const fs::path& folder) {
  fs::path found;
  int count = 0;
  for (const fs::directory_entry& entry : fs::directory_iterator(folder)) {
    const std::string name = entry.path().filename().string();
    if (name.rfind("kamata-crash-", 0) == 0 && entry.path().extension() == ".dmp") found = entry.path(), ++count;
  }
  return count == 1 ? found : fs::path();
}

bool oneCase(const std::wstring& self, const fs::path& root, const char* how) {
  const fs::path folder = root / how;
  fs::remove_all(folder);
  fs::create_directories(folder);
  const int code = runChild(self, folder, how);
  std::printf("%s: the child ended with 0x%08X\n", how, static_cast<unsigned>(code));
  bool ok = check(code != 0 && code != -1, "the crash ended the program (no hang, a failing exit code)");
  const fs::path dump = theDump(folder);
  ok = check(!dump.empty(), "one kamata-crash-<time>-<process>.dmp was written beside the log") && ok;
  if (dump.empty()) return false;
  std::ifstream in(dump, std::ios::binary);
  char magic[4] = {};
  in.read(magic, 4);
  ok = check(std::string(magic, 4) == "MDMP", "it is a minidump") && ok;
  const auto size = fs::file_size(dump);
  std::printf("%s: %s is %llu bytes\n", how, dump.filename().string().c_str(), static_cast<unsigned long long>(size));
  ok = check(size > 4096 && size < (256u << 20), "it is small (a few MB, not the whole process)") && ok;
  return ok;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc == 4 && std::string(argv[1]) == "--crash") return crash(argv[2], argv[3]);
  if (argc != 2) {
    std::printf("usage: kamata_crash_dump_check <work folder>\n");
    return 2;
  }
  wchar_t self[32768];
  if (GetModuleFileNameW(nullptr, self, static_cast<DWORD>(sizeof self / sizeof self[0])) == 0) return 1;
  const fs::path root = fs::absolute(argv[1]);
  bool ok = oneCase(self, root, "fault");
  ok = oneCase(self, root, "terminate") && ok;
  ok = oneCase(self, root, "twice") && ok;
  ok = oneCase(self, root, "overflow") && ok;   // (K10 review N4: a stack overflow still dumps)
  return ok ? 0 : 1;
}

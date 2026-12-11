// The files of the crash dump (src/host/live/crash_dump.h, K10 review N4), on a folder and no crash: the name is unique to the millisecond and the process and sorts by time, a name of another file is
// never taken for a dump, and the pruning keeps the newest ones and deletes only crash dumps. (The dump itself, a stack overflow's too, is `host_crash_dump`.)
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>

#include "check_why.h"
#include "host/live/crash_dump.h"
#include "host/live/dll_search.h"

using namespace kamata::host::live;
namespace fs = std::filesystem;

int g_failures = 0;

namespace {

void aNameHoldsTheMomentAndTheProcess() {
  CrashDumpStamp stamp;
  stamp.year = 2026, stamp.month = 11, stamp.day = 28, stamp.hour = 9, stamp.minute = 5, stamp.second = 7, stamp.millisecond = 42, stamp.processId = 4711;
  CHECK(crashDumpName(stamp, ".dmp") == "kamata-crash-20261128-090507-042-p4711.dmp");
  CrashDumpStamp sameSecond = stamp;
  sameSecond.millisecond = 43;
  CrashDumpStamp otherProcess = stamp;
  otherProcess.processId = 4712;
  CHECK(crashDumpName(sameSecond, ".dmp") != crashDumpName(stamp, ".dmp") && crashDumpName(otherProcess, ".dmp") != crashDumpName(stamp, ".dmp"));   // two crashes in one second do not share a name
  CHECK(crashDumpName(stamp, ".dmp") < crashDumpName(sameSecond, ".dmp"));   // by name is by time
  CrashDumpStamp later = stamp;
  later.hour = 10;
  CHECK(crashDumpName(stamp, ".dmp") < crashDumpName(later, ".dmp"));
}

void onlyADumpsNameIsADumpsName() {
  CrashDumpStamp stamp;
  stamp.year = 2026, stamp.month = 1, stamp.day = 2, stamp.hour = 3, stamp.minute = 4, stamp.second = 5, stamp.millisecond = 6, stamp.processId = 7;
  CHECK(isCrashDumpName(crashDumpName(stamp, ".dmp"), ".dmp"));
  CHECK(isCrashDumpName("kamata-crash-20261128-090507.dmp", ".dmp"));   // the first versions' name
  for (const char* other : {"kamata.log", "kamata.prev.log", "kamata-crash-20261128-090507.txt", "kamata-crash-.dmp", "kamata-crash-2026112-090507.dmp", "kamata-crash-20261128-090507-04-p1.dmp",
                            "kamata-crash-20261128-090507-042-q1.dmp", "kamata-crash-20261128-090507-042-p.dmp", "kamata-crash-20261128-090507-042-p4x.dmp", "my-kamata-crash-20261128-090507.dmp", "kamata-crash-20261128-090507.dmp.bak",
                            "other.dmp", ""}) {
    CHECK_WHY(!isCrashDumpName(other, ".dmp"), other);
  }
}

void touch(const fs::path& file) { std::ofstream(file, std::ios::binary) << "x"; }

// The Mac's report is the same name with `.txt`; the two extensions never take each other's files, and the signal-safe formatter writes the same name.
void theTextReportsNameIsTheSameWithItsOwnExtension() {
  CrashDumpStamp stamp;
  stamp.year = 2026, stamp.month = 11, stamp.day = 28, stamp.hour = 9, stamp.minute = 5, stamp.second = 7, stamp.millisecond = 42, stamp.processId = 4711;
  CHECK(crashDumpName(stamp, ".txt") == "kamata-crash-20261128-090507-042-p4711.txt");
  CHECK(isCrashDumpName(crashDumpName(stamp, ".txt"), ".txt") && isCrashDumpName("kamata-crash-20261128-090507.txt", ".txt"));
  CHECK(!isCrashDumpName(crashDumpName(stamp, ".txt"), ".dmp") && !isCrashDumpName(crashDumpName(stamp, ".dmp"), ".txt"));
  CHECK(!isCrashDumpName("kamata-crash-20261128-090507-042-p4711.txt.bak", ".txt") && !isCrashDumpName("kamata.log", ".txt"));
  char buffer[128];
  const std::size_t length = formatCrashDumpName(stamp, ".txt", buffer, sizeof buffer);
  CHECK(std::string(buffer, length) == crashDumpName(stamp, ".txt") && buffer[length] == 0);
  char tiny[12];   // a buffer too small: cut, still ended
  CHECK(formatCrashDumpName(stamp, ".txt", tiny, sizeof tiny) == 11 && tiny[11] == 0);

  const fs::path folder = fs::temp_directory_path() / "kamata_crash_report_files";
  std::error_code ignored;
  fs::remove_all(folder, ignored);
  fs::create_directories(folder);
  for (unsigned i = 0; i < 13; ++i) {
    CrashDumpStamp each = stamp;
    each.minute = i;
    touch(folder / crashDumpName(each, ".txt"));
    touch(folder / crashDumpName(each, ".dmp"));
  }
  CHECK(pruneCrashDumps(folder.string(), kCrashDumpsKept, ".txt") == 3);   // only the reports
  std::size_t reports = 0, dumps = 0;
  for (const auto& entry : fs::directory_iterator(folder)) {
    const std::string name = entry.path().filename().string();
    reports += isCrashDumpName(name, ".txt"), dumps += isCrashDumpName(name, ".dmp");
  }
  CHECK(reports == kCrashDumpsKept && dumps == 13);
  fs::remove_all(folder, ignored);
}


void theOldestAreDeletedAndOnlyDumps() {
  const fs::path folder = fs::temp_directory_path() / "kamata_crash_dump_files";
  std::error_code ignored;
  fs::remove_all(folder, ignored);
  fs::create_directories(folder);
  std::set<std::string> dumps;
  for (unsigned i = 0; i < 14; ++i) {   // 14 dumps, a minute apart
    CrashDumpStamp stamp;
    stamp.year = 2026, stamp.month = 11, stamp.day = 28, stamp.hour = 12, stamp.minute = i, stamp.second = 0, stamp.millisecond = 5, stamp.processId = 100 + i;
    dumps.insert(crashDumpName(stamp, ".dmp"));
  }
  for (const std::string& name : dumps) touch(folder / name);
  touch(folder / "kamata.log");
  touch(folder / "kamata.prev.log");
  touch(folder / "notes.dmp");
  touch(folder / "kamata-crash-20261128-120000-005-p100.dmp.bak");   // (not a dump's name)
  fs::create_directories(folder / "kamata-crash-20250101-000000.dmp");   // (a folder with a dump's name is not ours to delete)
  CHECK(pruneCrashDumps(folder.string(), kCrashDumpsKept, ".dmp") == 4);
  std::set<std::string> left;
  for (const auto& entry : fs::directory_iterator(folder)) left.insert(entry.path().filename().string());
  std::size_t dumpsLeft = 0;
  for (const std::string& name : dumps) dumpsLeft += left.count(name);
  CHECK(dumpsLeft == kCrashDumpsKept);
  CHECK(left.count(*dumps.begin()) == 0 && left.count(*dumps.rbegin()) == 1);   // the oldest went, the newest stayed
  CHECK(left.count("kamata.log") == 1 && left.count("kamata.prev.log") == 1 && left.count("notes.dmp") == 1 && left.count("kamata-crash-20261128-120000-005-p100.dmp.bak") == 1);
  CHECK(left.count("kamata-crash-20250101-000000.dmp") == 1);
  CHECK(pruneCrashDumps(folder.string(), kCrashDumpsKept, ".dmp") == 0);   // nothing more to do
  CHECK(pruneCrashDumps((folder / "none").string(), kCrashDumpsKept, ".dmp") == 0);   // no folder: nothing, no throw
  fs::remove_all(folder, ignored);
}

// A missing graphics library of the delay-loaded imports is the "no graphics device" path (the hook, host/live/delay_load_hook.cpp, throws the error these words are in); no other library is taken for one.
void theDelayLoadFailureHookNamesOnlyTheGraphicsLibraries() {
  CHECK(isGraphicsLibrary("d3d12.dll") && isGraphicsLibrary("DXGI.dll") && isGraphicsLibrary("D3D12.DLL"));
  CHECK(!isGraphicsLibrary("dbghelp.dll") && !isGraphicsLibrary("winhttp.dll") && !isGraphicsLibrary("d3d12.dll.evil") && !isGraphicsLibrary(""));
  CHECK(delayLoadFailureText("d3d12.dll", "").find("d3d12.dll could not be loaded") == 0);
  CHECK(delayLoadFailureText("dxgi.dll", "CreateDXGIFactory2").find("dxgi.dll has no CreateDXGIFactory2") == 0);
}

}  // namespace

int main() {
  theDelayLoadFailureHookNamesOnlyTheGraphicsLibraries();
  aNameHoldsTheMomentAndTheProcess();
  onlyADumpsNameIsADumpsName();
  theOldestAreDeletedAndOnlyDumps();
  theTextReportsNameIsTheSameWithItsOwnExtension();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

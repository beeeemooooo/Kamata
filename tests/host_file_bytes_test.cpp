// The one atomic write of the files the game writes (src/host/file_bytes.h, K10 S1, register D1244): bytes to a temporary file, flushed to the disk, then renamed over the target. A write killed between any
// two steps leaves the old file or the new one, whole, never a part of either: the kill is simulated by stopping the write at each step (`WriteStepHook`) and reading what is on the disk.
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <share.h>   // _wfsopen: the CRT opens without delete sharing, the lock a scanner's open makes (tests go through no platform header, cmake/CheckLayering.cmake)
#endif

#include "check_why.h"
#include "host/file_bytes.h"

using namespace kamata;
using namespace kamata::host;
namespace fs = std::filesystem;

int g_failures = 0;

namespace {

std::string slurp(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

fs::path freshFolder(const char* name) {
  const fs::path folder = fs::temp_directory_path() / (std::string("kamata_file_bytes_") + name);
  std::error_code ignored;
  fs::remove_all(folder, ignored);
  fs::create_directories(folder);
  return folder;
}

// Big enough that the two halves differ and a part of it is not the whole.
std::string payload(char fill, std::size_t size) {
  std::string text(size, fill);
  for (std::size_t i = 0; i < size; i += 97) text[i] = static_cast<char>('a' + (i / 97) % 26);
  return text;
}

void aWriteReplacesTheFileAndLeavesNoTemporary() {
  const fs::path folder = freshFolder("plain");
  const fs::path file = folder / "deep" / "career.kcar";   // the folder is made
  const std::string first = payload('x', 5000), second = payload('y', 7000);
  CHECK(writeFileBytes(file.string(), std::vector<std::uint8_t>(first.begin(), first.end())).ok() && slurp(file) == first);
  CHECK(writeFileBytes(file.string(), std::vector<std::uint8_t>(second.begin(), second.end())).ok() && slurp(file) == second);
  CHECK(!fs::exists(file.string() + ".tmp"));
  CHECK(replaceFileText(folder / "kamata.ini", "[display]\nrate = 0\n").ok() && slurp(folder / "kamata.ini") == "[display]\nrate = 0\n");
  CHECK(replaceFileText(folder / "kamata.ini", "").ok() && slurp(folder / "kamata.ini").empty());   // an empty file is a file
  std::size_t leftovers = 0;
  for (const auto& entry : fs::directory_iterator(folder)) leftovers += entry.path().filename().string().find(kTemporaryMarker) != std::string::npos ? 1 : 0;
  CHECK(leftovers == 0);
  const auto made = createFileOnly(folder / "first.ini", "one");
  CHECK(made.ok() && made.value && slurp(folder / "first.ini") == "one");
  const auto again = createFileOnly(folder / "first.ini", "two");
  CHECK(again.ok() && !again.value && slurp(folder / "first.ini") == "one");   // never over a file that is there
  fs::remove_all(folder);
}

// The kill, at every step: the target is the old file whole until the rename and the new file whole after it. The temporary file may be left (a sweep removes it) and may be partial, which the target never is.
void aKilledWriteLeavesTheOldFileOrTheNewOneWhole() {
  const std::string older = payload('o', 65'536), newer = payload('n', 100'000);
  for (const bool existed : {true, false}) {
    for (const WriteStep killedAfter : {WriteStep::PartlyWritten, WriteStep::Flushed, WriteStep::Renamed}) {
      const fs::path folder = freshFolder("killed");
      const fs::path file = folder / "last_race.krpl", temporary = folder / "last_race.krpl.tmp";
      if (existed) CHECK(writeFileAtomically(file, older, temporary).ok());
      bool reached = false;
      const core::Status status = writeFileAtomically(file, newer, temporary, [&](WriteStep step) {
        if (step != killedAfter) return true;
        reached = true;
        return false;   // killed here
      });
      CHECK(reached && !status.ok());
      const bool renamed = killedAfter == WriteStep::Renamed;
      if (renamed) {
        CHECK(fs::exists(file) && slurp(file) == newer && !fs::exists(temporary));   // the new file, whole (the process died after the rename: nothing left over either)
      } else if (existed) {
        CHECK(slurp(file) == older);   // the old file, whole
      } else {
        CHECK(!fs::exists(file));      // no file, never a partial one
      }
      if (killedAfter == WriteStep::PartlyWritten) CHECK(fs::exists(temporary) && slurp(temporary).size() == newer.size() / 2);   // the half that was written, in the temporary file only
      if (killedAfter == WriteStep::Flushed) CHECK(slurp(temporary) == newer);   // complete and on the disk, not yet the file's
      // A later write goes through whatever the kill left (the next start of the game).
      CHECK(writeFileAtomically(file, newer, temporary).ok() && slurp(file) == newer);
      fs::remove_all(folder);
    }
  }
}

void anIoFailureIsReportedAndTheFileStays() {
  const fs::path folder = freshFolder("fails");
  const fs::path file = folder / "career.kcar";
  const std::string good = payload('g', 3000);
  CHECK(writeFileAtomically(file, good, file.string() + ".tmp").ok());
  fs::create_directories(file.string() + ".tmp");   // the temporary name taken by a folder: the write cannot open it
  const core::Status refused = writeFileBytes(file.string(), std::vector<std::uint8_t>(10, 1));
  CHECK(!refused.ok() && slurp(file) == good);   // the file is as it was
  fs::remove_all(folder);
}

void aFileCanBeFlushedAfterItIsWritten() {
  const fs::path folder = freshFolder("flush");
  const fs::path file = folder / "copy.bin";
  {
    std::ofstream out(file, std::ios::binary);
    out << payload('c', 1 << 20);
  }
  CHECK(flushFileToDisk(file).ok());
  CHECK(!flushFileToDisk(folder / "missing.bin").ok());
  fs::remove_all(folder);
}

#ifdef _WIN32
// Another process holding the target open without FILE_SHARE_DELETE (a scanner, an indexer, a cloud-sync client) makes the move fail for a moment with access denied or a sharing violation. The write
// retries a short bounded time: a hold that ends within it is no failure; a hold that does not end fails, in less than a second, with the file as it was; the next write after it works.
struct Hold {   // the target held open for reading (read and write shared, delete not: the CRT never asks for delete sharing) until `release`
  std::FILE* handle = nullptr;
  explicit Hold(const fs::path& file) : handle(_wfsopen(file.c_str(), L"rb", _SH_DENYNO)) {}
  void release() {
    if (handle != nullptr) std::fclose(handle);
    handle = nullptr;
  }
  ~Hold() { release(); }
};

void aBriefLockOnTheTargetIsRetriedAndAPermanentOneFailsInTime() {
  const fs::path folder = freshFolder("locked");
  const fs::path file = folder / "kamata.ini";
  const std::string older = payload('o', 4000), newer = payload('n', 6000);
  CHECK(replaceFileText(file, older).ok());

  {   // a lock that ends after about 50 ms: the write succeeds
    Hold hold(file);
    CHECK(hold.handle != nullptr);
    std::thread releaser([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      hold.release();
    });
    const core::Status status = replaceFileText(file, newer);
    releaser.join();
    CHECK_WHY(status.ok(), status.error);
    CHECK(slurp(file) == newer);
  }

  {   // a lock that does not end: the write fails inside the bound, the file is as it was, and the failed temporary file is gone
    const fs::path temporary = folder / "kamata.ini.tmp";
    Hold hold(file);
    CHECK(hold.handle != nullptr);
    const auto start = std::chrono::steady_clock::now();
    const core::Status status = writeFileBytes(file.string(), std::vector<std::uint8_t>(older.begin(), older.end()));
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(!status.ok() && took < 6000);   // the bound of `retryWhileBusy`: about 1.9 s; the margin is for an ASan build under a full parallel ctest (3 s was exceeded there, 2026-12-04)
    CHECK(slurp(file) == newer);
    CHECK(!fs::exists(temporary));   // `writeFileBytes` keeps its one temporary name, and removes it when the write fails
    hold.release();
    CHECK_WHY(writeFileBytes(file.string(), std::vector<std::uint8_t>(older.begin(), older.end())).ok(), "after the lock ended");
    CHECK(slurp(file) == older && !fs::exists(temporary));
  }

  {   // a first save (no target yet) whose fresh temporary file is held for a moment by a scanner is retried too
    const fs::path fresh = folder / "first.kcar", temporary = folder / "first.kcar.tmp";
    CHECK(replaceFileText(temporary, "x").ok());   // (the file the scanner opens: the write truncates it and moves it)
    Hold hold(temporary);
    CHECK(hold.handle != nullptr);
    std::thread releaser([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      hold.release();
    });
    const std::vector<std::uint8_t> bytes(older.begin(), older.end());
    const core::Status status = writeFileBytes(fresh.string(), bytes);
    releaser.join();
    CHECK_WHY(status.ok(), status.error);
    CHECK(slurp(fresh) == older && !fs::exists(temporary));
  }

  {   // the same for a unique temporary name: the leftover of a failed write does not stop the next one
    Hold hold(file);
    CHECK(!replaceFileText(file, newer).ok());
    hold.release();
    CHECK(replaceFileText(file, newer).ok() && slurp(file) == newer);
    std::size_t leftovers = 0;
    for (const auto& entry : fs::directory_iterator(folder)) leftovers += entry.path().filename().string().find(kTemporaryMarker) != std::string::npos ? 1 : 0;
    CHECK(leftovers == 0);   // `replaceFileText` removes its temporary file when the write fails
  }
  {   // a permanent access denied (a read-only target) is not a lock: it fails at once, not after the retries
    const fs::path locked = folder / "readonly.ini";
    CHECK(replaceFileText(locked, "a").ok());
    fs::permissions(locked, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove);   // the read-only attribute on Windows
    const auto start = std::chrono::steady_clock::now();
    CHECK(!replaceFileText(locked, "b").ok());
    const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(took < 200);
    fs::permissions(locked, fs::perms::owner_write, fs::perm_options::add);
    CHECK(slurp(locked) == "a");
  }
  fs::remove_all(folder);
}
#endif

}  // namespace

int main() {
  aWriteReplacesTheFileAndLeavesNoTemporary();
  aKilledWriteLeavesTheOldFileOrTheNewOneWhole();
  anIoFailureIsReportedAndTheFileStays();
  aFileCanBeFlushedAfterItIsWritten();
#ifdef _WIN32
  aBriefLockOnTheTargetIsRetriedAndAPermanentOneFailsInTime();
#endif
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

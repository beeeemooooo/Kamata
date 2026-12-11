// The lock file between starts (src/host/lock_file.h, K13 phase 1): a held lock is seen as held by a second holder and by the removal, in this process as in another (on POSIX a second
// open is another holder of flock), a released or missing one is not, and a file removed from under its holder is not mistaken for the file now at the path.
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>

#include "check_why.h"
#include "host/lock_file.h"

using namespace kamata::host;
namespace fs = std::filesystem;

int g_failures = 0;

namespace {

fs::path freshFolder(const char* name) {
  const fs::path folder = fs::temp_directory_path() / name;
  std::error_code ec;
  fs::remove_all(folder, ec);
  fs::create_directories(folder);
  return folder;
}

void aHeldLockIsHeldForASecondHolderAndForTheRemoval() {
  const fs::path file = freshFolder("kamata_lock_held") / "a.lock";
  std::optional<HeldLockFile> first(std::in_place, file);
  CHECK_WHY(first->state() == LockState::Acquired, first->error());
  const HeldLockFile second(file);
  CHECK(second.state() == LockState::Held);
  CHECK(removeLockFileUnlessHeld(file).state == LockState::Held && fs::exists(file));
  first.reset();   // released
  const LockRemoval removed = removeLockFileUnlessHeld(file);
  CHECK_WHY(removed.state == LockState::Acquired && !fs::exists(file), removed.error);
}

void aMissingLockFileCountsAsRemoved() {
  const fs::path file = freshFolder("kamata_lock_missing") / "none.lock";
  CHECK(removeLockFileUnlessHeld(file).state == LockState::Acquired);
}

void aLeftOverFileIsTakenOverAndItsContentKept() {
  const fs::path file = freshFolder("kamata_lock_left") / "left.lock";
  std::ofstream(file) << "left";   // what a killed start left: a file nobody holds
  const HeldLockFile taken(file);
  CHECK_WHY(taken.state() == LockState::Acquired, taken.error());
  std::ifstream in(file);
  std::string text;
  in >> text;
  CHECK(text == "left");   // opened, not truncated: a second holder would not have spoiled the first's file either
}

#ifndef _WIN32
// POSIX deletes an open file: a holder whose file was removed holds nothing at the path, and a new holder of the new file there is the one the removal sees.
void aFileRemovedFromUnderItsHolderIsNotTheFileAtThePath() {
  const fs::path file = freshFolder("kamata_lock_removed") / "b.lock";
  const HeldLockFile orphan(file);
  CHECK(orphan.state() == LockState::Acquired);
  fs::remove(file);
  const HeldLockFile current(file);
  CHECK_WHY(current.state() == LockState::Acquired, current.error());   // the orphan's lock is on another inode
  CHECK(removeLockFileUnlessHeld(file).state == LockState::Held);
}
#endif

}  // namespace

int main() {
  aHeldLockIsHeldForASecondHolderAndForTheRemoval();
  aMissingLockFileCountsAsRemoved();
  aLeftOverFileIsTakenOverAndItsContentKept();
#ifndef _WIN32
  aFileRemovedFromUnderItsHolderIsNotTheFileAtThePath();
#endif
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

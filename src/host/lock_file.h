#pragma once
// A lock file that tells a live holder from a dead one, between processes: the disc's unpack holds one for its whole run, and a later start removes the lock only when no
// live start holds it (host/disc_extract.h). The one home of the platform's file locking (docs/ARCHITECTURE.md, the host row).
//
// Windows: the file is open for writing with no delete sharing, so it cannot be deleted or opened again for writing while it is held.
// POSIX: an exclusive advisory lock (flock) on the file. A POSIX file system deletes an open file all the same, so a holder is only the holder of the file now at the path:
// both sides check that the locked file and the file at the path are the same inode (device and inode numbers) before they trust the lock.
#include <cstdint>
#include <filesystem>
#include <string>

namespace kamata::host {

enum class LockState : std::uint8_t {
  Acquired,   // this object holds it (HeldLockFile), or the stale file was removed (removeLockFileUnlessHeld)
  Held,       // another holder, in this process or another, has it
  Failed,     // the file could not be made, opened or locked for another reason: `error` says which
};

class HeldLockFile {
 public:
  // Makes the file at `file` (or opens the one there, never following a link) and takes its lock.
  explicit HeldLockFile(const std::filesystem::path& file);
  ~HeldLockFile();
  HeldLockFile(const HeldLockFile&) = delete;
  HeldLockFile& operator=(const HeldLockFile&) = delete;

  LockState state() const { return state_; }
  const std::string& error() const { return error_; }   // empty unless Failed

 private:
  static constexpr std::intptr_t kNone = -1;
  std::intptr_t handle_ = kNone;   // Windows: a HANDLE; POSIX: a file descriptor (kept as an integer so this header names no platform type)
  LockState state_ = LockState::Failed;
  std::string error_;
};

struct LockRemoval {
  LockState state;    // Acquired: no lock file is there now (it was removed, or there was none)
  std::string error;  // when Failed
};
// Removes the lock file `file` unless a HeldLockFile holds it now. A file replaced at the path between the open and the lock counts as held (someone is at work there).
LockRemoval removeLockFileUnlessHeld(const std::filesystem::path& file);

}  // namespace kamata::host

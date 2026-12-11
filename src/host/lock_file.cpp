#include "host/lock_file.h"

#include <cerrno>
#include <cstring>
#include <system_error>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "host/path_text.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

std::string describe(const fs::path& file, const char* what, int code) {
  return std::string(what) + " " + utf8Of(file) + ": " + std::system_category().message(code);   // UTF-8: the player reads it (disc_extract.cpp)
}

#ifndef _WIN32
// Whether the open file `fd` is the file at `file` now (it was not removed or replaced since it was opened). False when nothing is at the path.
bool sameFileAtPath(int fd, const fs::path& file) {
  struct stat opened {}, named {};
  if (::fstat(fd, &opened) != 0 || ::lstat(file.c_str(), &named) != 0) return false;
  return opened.st_dev == named.st_dev && opened.st_ino == named.st_ino;
}

// Opens or makes `file` and takes its exclusive lock without waiting. -1 with `state` Held or Failed (and `error`).
int openLocked(const fs::path& file, LockState& state, std::string& error) {
#ifdef O_EXLOCK   // the BSDs and macOS: made (or opened) and locked in one step, so no other start can lock it between the two
  const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW | O_EXLOCK | O_NONBLOCK, 0644);
  if (fd < 0) {
    state = errno == EWOULDBLOCK ? LockState::Held : LockState::Failed;
    if (state == LockState::Failed) error = describe(file, "cannot make", errno);
  }
  return fd;
#else
  const int fd = ::open(file.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0644);
  if (fd < 0) {
    state = LockState::Failed;
    error = describe(file, "cannot make", errno);
    return -1;
  }
  if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    const int why = errno;
    ::close(fd);
    state = why == EWOULDBLOCK ? LockState::Held : LockState::Failed;
    if (state == LockState::Failed) error = describe(file, "cannot lock", why);
    return -1;
  }
  return fd;
#endif
}
#endif

}  // namespace

HeldLockFile::HeldLockFile(const fs::path& file) {
#ifdef _WIN32
  // No FILE_SHARE_DELETE and no FILE_SHARE_WRITE: while it is open nobody deletes it or opens it to write. Made and locked in one step.
  const HANDLE h = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
  if (h == INVALID_HANDLE_VALUE) {
    const DWORD why = GetLastError();
    state_ = why == ERROR_SHARING_VIOLATION ? LockState::Held : LockState::Failed;
    if (state_ == LockState::Failed) error_ = describe(file, "cannot make", static_cast<int>(why));
    return;
  }
  handle_ = reinterpret_cast<std::intptr_t>(h);
  state_ = LockState::Acquired;
#else
  // A start that removed the file between this open and this lock leaves us holding a file no longer at the path: try again, a few times at most.
  for (int attempt = 0; attempt < 3; ++attempt) {
    const int fd = openLocked(file, state_, error_);
    if (fd < 0) return;
    if (sameFileAtPath(fd, file)) {
      handle_ = fd;
      state_ = LockState::Acquired;
      return;
    }
    ::close(fd);
  }
  state_ = LockState::Failed;
  error_ = "cannot keep " + utf8Of(file) + ": another start keeps removing it";
#endif
}

HeldLockFile::~HeldLockFile() {
  if (handle_ == kNone) return;
#ifdef _WIN32
  CloseHandle(reinterpret_cast<HANDLE>(handle_));
#else
  ::close(static_cast<int>(handle_));   // releases the lock
#endif
}

LockRemoval removeLockFileUnlessHeld(const fs::path& file) {
#ifdef _WIN32
  if (DeleteFileW(file.c_str())) return {LockState::Acquired, {}};
  const DWORD why = GetLastError();
  if (why == ERROR_FILE_NOT_FOUND || why == ERROR_PATH_NOT_FOUND) return {LockState::Acquired, {}};
  if (why == ERROR_SHARING_VIOLATION) return {LockState::Held, {}};   // a HeldLockFile has it open
  return {LockState::Failed, describe(file, "cannot remove", static_cast<int>(why))};
#else
  const int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) {
    if (errno == ENOENT) return {LockState::Acquired, {}};
    return {LockState::Failed, describe(file, "cannot open", errno)};
  }
  LockRemoval result{LockState::Acquired, {}};
  if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
    result = errno == EWOULDBLOCK ? LockRemoval{LockState::Held, {}} : LockRemoval{LockState::Failed, describe(file, "cannot lock", errno)};
  } else if (!sameFileAtPath(fd, file)) {
    result = {LockState::Held, {}};   // removed or replaced since our open: another start is at work there
  } else if (::unlink(file.c_str()) != 0) {   // while this start holds the lock, so no holder comes in between
    result = {LockState::Failed, describe(file, "cannot remove", errno)};
  }
  ::close(fd);
  return result;
#endif
}

}  // namespace kamata::host

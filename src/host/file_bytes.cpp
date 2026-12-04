#include "host/file_bytes.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <sstream>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

#include "host/path_text.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

// A name beside `file` that no other writer, in this process or another, picks at the same time.
fs::path uniqueBeside(const fs::path& file, const char* kind) {
  std::random_device entropy;
  const std::uint64_t nonce = (static_cast<std::uint64_t>(entropy()) << 32) ^ entropy();
  fs::path name = file;
  name += std::string(kind) + std::to_string(nonce);
  return name;
}

// A failed write leaves no half-written temporary file behind (a folder or another thing at that name is not ours to remove). Returns `written`.
core::Status removeTemporaryOnFailure(core::Status written, const fs::path& temporary) {
  if (!written.ok()) {
    std::error_code ignored;
    if (fs::is_regular_file(temporary, ignored)) fs::remove(temporary, ignored);
  }
  return written;
}

core::Status makeFolderOf(const fs::path& file) {
  std::error_code problem;
  if (file.has_parent_path()) fs::create_directories(file.parent_path(), problem);
  if (problem) return core::failed("cannot make the folder of " + utf8Of(file) + ": " + problem.message());
  return core::done();
}

#ifdef _WIN32
// Another process (a virus scanner, the search indexer, a cloud-sync client) may hold a file of ours for a few milliseconds without FILE_SHARE_DELETE or write sharing; the open or the move then fails with one
// of these errors although nothing is wrong. They are retried a short, bounded time (40 retries, 10 to 50 ms apart: about 1.9 s at the most per call; a scanner held a test's file past 400 ms); any other error, and a lock that outlasts that, fails as before.
// Access denied is also what a read-only file or a folder in the way gives for good, so it is retried only when `held` (the file the call needs) exists as a plain writable file.
bool transientFileError(DWORD error, const fs::path& held) {
  if (error == ERROR_SHARING_VIOLATION || error == ERROR_LOCK_VIOLATION) return true;
  if (error != ERROR_ACCESS_DENIED) return false;
  const DWORD attributes = GetFileAttributesW(held.c_str());
  return attributes != INVALID_FILE_ATTRIBUTES && (attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) == 0;
}

// Runs `attempt` (it returns 0 on success, else the Windows error) again while it fails with a transient error on `held`; returns the last error.
template <class Attempt>
DWORD retryWhileBusy(const fs::path& held, Attempt attempt) {
  constexpr int kRetries = 40;
  DWORD error = attempt();
  for (int retry = 0; retry < kRetries && error != 0 && transientFileError(error, held); ++retry) {
    Sleep(static_cast<DWORD>(std::min(10 * (retry + 1), 50)));
    error = attempt();
  }
  return error;
}
#endif

// Opens `file` for writing, truncated, as a C stream (the flush below needs its descriptor). On failure `osError` is the Windows error (0 elsewhere).
std::FILE* openForWrite(const fs::path& file, unsigned long& osError) {
  osError = 0;
#ifdef _WIN32
  std::FILE* stream = nullptr;
  osError = retryWhileBusy(file, [&]() -> DWORD {
    if (_wfopen_s(&stream, file.c_str(), L"wb") == 0) return 0;
    unsigned long why = 0;
    _get_doserrno(&why);   // the Windows error the C library failed on
    return why != 0 ? static_cast<DWORD>(why) : ERROR_FILE_INVALID;   // (not transient if unknown)
  });
  return osError == 0 ? stream : nullptr;
#else
  return std::fopen(file.c_str(), "wb");
#endif
}

// The stream's data to the disk: the C library's buffer, then the operating system's cache.
bool flushStream(std::FILE* stream) {
  if (std::fflush(stream) != 0) return false;
#ifdef _WIN32
  return _commit(_fileno(stream)) == 0;
#else
  return fsync(fileno(stream)) == 0;
#endif
}

// Writes `bytes` to `file`, truncated. `flush`: the data is on the disk when it returns (a file that is renamed into place is: the rename must not outrun the data). `hook` is called after the first half
// (`PartlyWritten`); false from it stops there, as a killed process would, with the half written.
core::Status writeWhole(const fs::path& file, std::string_view bytes, bool flush = true, const WriteStepHook& hook = {}) {
  unsigned long osError = 0;
  std::FILE* out = openForWrite(file, osError);
  if (out == nullptr) return core::failed("cannot open " + utf8Of(file) + " to write" + (osError != 0 ? ": error " + std::to_string(osError) : std::string()));
  const std::size_t half = bytes.size() / 2;
  bool good = std::fwrite(bytes.data(), 1, half, out) == half;
  if (good && hook && !hook(WriteStep::PartlyWritten)) {
    std::fflush(out);
    std::fclose(out);
    return core::failed("interrupted after PartlyWritten");
  }
  good = good && std::fwrite(bytes.data() + half, 1, bytes.size() - half, out) == bytes.size() - half;
  good = good && (flush ? flushStream(out) : std::fflush(out) == 0);
  const bool closed = std::fclose(out) == 0;
  if (!good || !closed) return core::failed("cannot write " + utf8Of(file));
  return core::done();
}

// The temporary file takes the name, replacing what is there; on Windows write-through (the call returns when the move is on the disk).
core::Status replaceWithTemporary(const fs::path& temporary, const fs::path& target) {
#ifdef _WIN32
  std::error_code ignored;
  const fs::path& held = fs::exists(target, ignored) ? target : temporary;   // a first save has no target yet: the file a scanner can hold is the fresh temporary one (a read-only target or a folder in the way still fails at once)
  const DWORD error = retryWhileBusy(held, [&]() -> DWORD {
    return MoveFileExW(temporary.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0 ? 0 : GetLastError();
  });
  if (error != 0) return core::failed("cannot replace " + utf8Of(target) + ": error " + std::to_string(error));
  return core::done();
#else
  std::error_code problem;
  fs::rename(temporary, target, problem);
  if (problem) return core::failed("cannot replace " + utf8Of(target) + ": " + problem.message());
  return core::done();
#endif
}

}  // namespace

core::Outcome<std::vector<std::uint8_t>> readFileBytes(const std::string& path) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  std::ifstream in(path, std::ios::binary);
  if (!in) return Result::failure("cannot open " + path);
  std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (in.bad()) return Result::failure("cannot read " + path);
  return Result::success(std::move(bytes));
}

core::Status writeFileAtomically(const fs::path& target, std::string_view bytes, const fs::path& temporary, const WriteStepHook& hook) {
  if (const core::Status folder = makeFolderOf(target); !folder.ok()) return folder;
  const auto stopped = [&](WriteStep step, const char* name) { return hook && !hook(step) ? core::failed(std::string("interrupted after ") + name) : core::done(); };
  if (const core::Status written = writeWhole(temporary, bytes, true, hook); !written.ok()) return written;   // (flushed inside)
  if (const core::Status step = stopped(WriteStep::Flushed, "Flushed"); !step.ok()) return step;
  if (const core::Status replaced = replaceWithTemporary(temporary, target); !replaced.ok()) return replaced;
  return stopped(WriteStep::Renamed, "Renamed");
}

core::Status flushFileToDisk(const fs::path& file) {
#ifdef _WIN32
  const HANDLE handle = CreateFileW(file.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (handle == INVALID_HANDLE_VALUE) return core::failed("cannot open " + utf8Of(file) + " to flush it");
  const bool flushed = FlushFileBuffers(handle) != 0;
  CloseHandle(handle);
#else
  const int descriptor = open(file.c_str(), O_WRONLY);
  if (descriptor < 0) return core::failed("cannot open " + utf8Of(file) + " to flush it");
  const bool flushed = fsync(descriptor) == 0;
  close(descriptor);
#endif
  return flushed ? core::done() : core::failed("cannot flush " + utf8Of(file) + " to the disk");
}

// The career's store and the replays keep their one temporary name, `<path>.tmp` (a test takes that name to make a write fail); one writer at a time writes those files.
core::Status writeFileBytes(const std::string& path, const std::vector<std::uint8_t>& bytes) {
  const fs::path temporary(path + ".tmp");
  return removeTemporaryOnFailure(writeFileAtomically(fs::path(path), std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), temporary), temporary);
}

core::Status checkWritable(const std::string& path) {
  const fs::path target(path), probe(path + ".tmp");
  if (const core::Status folder = makeFolderOf(target); !folder.ok()) return folder;
  if (const core::Status made = writeWhole(probe, {}, false); !made.ok()) return made;
  std::error_code ignored;
  fs::remove(probe, ignored);
  return core::done();
}

core::Outcome<std::string> readFileText(const fs::path& file) {
  using Result = core::Outcome<std::string>;
  std::ifstream in(file, std::ios::binary);
  if (!in) return Result::failure("cannot open " + utf8Of(file));
  std::ostringstream text;
  text << in.rdbuf();
  if (in.bad()) return Result::failure("cannot read " + utf8Of(file));
  return Result::success(text.str());
}

core::Status replaceFileText(const fs::path& file, std::string_view text) {
  const fs::path temporary = uniqueBeside(file, kTemporaryMarker);
  return removeTemporaryOnFailure(writeFileAtomically(file, text, temporary), temporary);
}

core::Outcome<bool> createFileOnly(const fs::path& file, std::string_view text) {
  using Result = core::Outcome<bool>;
  if (const core::Status folder = makeFolderOf(file); !folder.ok()) return Result::failure(folder.error);
  const fs::path temporary = uniqueBeside(file, kTemporaryMarker);
  std::error_code ignored;
  if (const core::Status written = writeWhole(temporary, text); !written.ok()) {   // flushed: the name it is linked to must not outrun its data
    fs::remove(temporary, ignored);
    return Result::failure(written.error);
  }
  std::error_code problem;
  fs::create_hard_link(temporary, file, problem);   // fails when the name exists: two processes never overwrite each other
  bool made = !problem;
  if (!made && !fs::exists(file, ignored)) {   // a file system with no hard links (FAT on a USB stick): a rename, checked first (a narrow race that file system cannot close)
    fs::rename(temporary, file, problem);
    made = !problem;
    if (!made) {
      fs::remove(temporary, ignored);
      return Result::failure("cannot make " + utf8Of(file) + ": " + problem.message());
    }
  }
  fs::remove(temporary, ignored);
  return Result::success(made);
}

bool folderWritable(const fs::path& folder) {
  std::error_code ec;
  if (folder.empty() || !fs::is_directory(folder, ec)) return false;
  const fs::path probe = uniqueBeside(folder / kWriteProbePrefix, "");
  const bool made = writeWhole(probe, {}, false).ok();
  fs::remove(probe, ec);
  return made;
}

}  // namespace kamata::host

#pragma once
// A file read or written whole: the replay, a trace, the files the host's tools take, the player's settings. The one place the host's code opens a small file for its bytes.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"

namespace kamata::host {

// Fails, naming the path, when the file is missing or cannot be read.
core::Outcome<std::vector<std::uint8_t>> readFileBytes(const std::string& path);

// Writes `bytes` to `path` whole, creating the folder: through a temporary file beside it that is written, flushed to the disk and then renamed over it (write-through), so that a crash or a power cut
// leaves the old file or the new one, whole (K10 S1, D1244). Fails, naming the path.
core::Status writeFileBytes(const std::string& path, const std::vector<std::uint8_t>& bytes);

// Whether `writeFileBytes` could write `path`: makes the folder and the temporary file beside it and removes the file again. For a path that must be good before a run starts. Fails, naming the path.
core::Status checkWritable(const std::string& path);

// The steps of an atomic write, so that a test can stop the write between them (the process killed there) and look at what is on the disk.
enum class WriteStep : std::uint8_t {
  PartlyWritten,   // the first half of the bytes is in the temporary file
  Flushed,         // all the bytes are in the temporary file and on the disk
  Renamed,         // the file has its name (the replace was made write-through)
};
// Called after each step; false stops the write there as a killed process would (nothing is cleaned up, the status is a failure).
using WriteStepHook = std::function<bool(WriteStep)>;
// The one atomic write: `bytes` to `temporary`, flushed, then `temporary` replaces `target` (the folder is made). `writeFileBytes` and `replaceFileText` are this with the names they use.
core::Status writeFileAtomically(const std::filesystem::path& target, std::string_view bytes, const std::filesystem::path& temporary, const WriteStepHook& hook = {});

// Flushes the data of a file to the disk (FlushFileBuffers, fsync). For the files this module did not write itself: the unpack's copies and the add-on's downloads, which are moved or renamed into place afterwards.
core::Status flushFileToDisk(const std::filesystem::path& file);

// What the writes below name their temporary files: `<file>.tmp-<number>`, and `.kamata-write-<number>` for `folderWritable`'s probe (a sweep of what a killed process left matches these).
inline constexpr const char* kTemporaryMarker = ".tmp-";
inline constexpr const char* kWriteProbePrefix = ".kamata-write-";

// The same over a path (the portable launch's files, whose names may hold any character: docs/status/k8/portable-launch.md):
core::Outcome<std::string> readFileText(const std::filesystem::path& file);
// Writes `text` over `file` as `writeFileBytes` does: a temporary file of a name no other writer uses, renamed over it.
core::Status replaceFileText(const std::filesystem::path& file, std::string_view text);
// Writes `text` as `file` only when no file is there, never over one another process made meanwhile (a temporary file linked to the name; on a file system with no links, a rename checked first).
// True when it made the file, false when one was there; fails, naming the path, when it could not write.
core::Outcome<bool> createFileOnly(const std::filesystem::path& file, std::string_view text);
// Whether a file can be made in `folder`: a probe of a name no other process uses is made and removed.
bool folderWritable(const std::filesystem::path& folder);

}  // namespace kamata::host

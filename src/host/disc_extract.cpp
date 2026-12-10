#include "host/disc_extract.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <optional>
#include <sstream>
#include <system_error>
#include <vector>

#include "core/sha256.h"
#include "host/file_bytes.h"
#include "host/lock_file.h"
#include "host/path_text.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

constexpr std::size_t kChunkBytes = 1u << 20;
constexpr std::string_view kManifestHeader = "kamata-disc 1";

struct SourceFile {
  std::string path;   // '/' between folders, as the file system names it
  std::uint64_t size = 0;
};

// A name a disc may give that stays inside the folder: no "..", no drive or separator of its own.
bool safeName(const std::string& name) { return !name.empty() && name != "." && name != ".." && name.find_first_of("\\:/") == std::string::npos; }

core::Outcome<std::vector<SourceFile>> filesBelow(assets::FileSystem& files, const std::string& directory) {
  using Result = core::Outcome<std::vector<SourceFile>>;
  const auto entries = files.list(directory);
  if (!entries.ok()) return Result::failure(entries.error);
  std::vector<SourceFile> out;
  for (const assets::DirectoryEntry& entry : entries.value) {
    if (!safeName(entry.name)) return Result::failure("the disc names a file Kamata will not write: '" + entry.name + "'");
    const std::string path = directory.empty() ? entry.name : directory + "/" + entry.name;
    if (!entry.info.isDirectory) {
      out.push_back({path, entry.info.size});
      continue;
    }
    auto inside = filesBelow(files, path);
    if (!inside.ok()) return inside;
    out.insert(out.end(), inside.value.begin(), inside.value.end());
  }
  return Result::success(std::move(out));
}

struct Copied {
  std::string hash;
  std::string error;
  bool cancelled = false;
};

// Copies one file, hashing what it writes, then reads the written file back and hashes it again.
Copied copyFile(assets::FileSystem& source, const SourceFile& file, const fs::path& to, ExtractProgress& done, const ExtractProgressFn& progress) {
  Copied out;
  std::vector<std::uint8_t> buffer(kChunkBytes);
  core::Sha256 written;
  {
    std::ofstream sink(to, std::ios::binary | std::ios::trunc);
    if (!sink) return {{}, "cannot make " + utf8Of(to), false};
    for (std::uint64_t at = 0; at < file.size; at += kChunkBytes) {
      const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(kChunkBytes, file.size - at));
      const std::span<std::uint8_t> piece = std::span(buffer).first(count);
      if (const core::Status read = assets::readExactly(source, file.path, at, piece); !read.ok()) return {{}, read.error, false};
      written.update(piece);
      sink.write(reinterpret_cast<const char*>(piece.data()), static_cast<std::streamsize>(count));
      if (!sink) return {{}, "cannot write " + utf8Of(to) + " (is the disk full?)", false};
      done.bytesDone += count;
      if (progress && !progress(done)) return {{}, {}, true};
    }
    sink.close();
    if (!sink) return {{}, "cannot write " + utf8Of(to) + " (is the disk full?)", false};
  }
  if (const core::Status flushed = flushFileToDisk(to); !flushed.ok()) return {{}, flushed.error, false};   // on the disk before the manifest that vouches for it and the rename that makes the folder the game's (D1244)
  out.hash = core::toHex(written.finish());
  core::Sha256 reread;
  std::ifstream back(to, std::ios::binary);
  std::uint64_t total = 0;
  while (back) {
    back.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
    const auto got = static_cast<std::size_t>(back.gcount());
    reread.update(std::span(buffer).first(got));
    total += got;
  }
  if (total != file.size || core::toHex(reread.finish()) != out.hash) return {{}, utf8Of(to) + " does not read back as it was written", false};
  return out;
}

fs::path withSuffix(const fs::path& folder, const std::string& suffix) {
  fs::path p = folder;
  p += suffix;
  return p;
}

// Puts the finished `part` in place of `folder`. A folder already there is moved aside first: an earlier unpack (it has a manifest) to a temporary name and removed once `part` is in place; a folder of
// the user's to `<folder>.old-<time>`, kept. When `part` cannot take the name, the old folder is moved back.
std::string putInPlace(const fs::path& part, const fs::path& folder, std::string& note) {
  std::error_code ec;
  fs::path old;
  bool ours = false;
  if (fs::exists(folder, ec)) {
    ours = hasDiscManifest(folder);
    old = withSuffix(folder, (ours ? ".replaced-" : ".old-") + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
    fs::rename(folder, old, ec);
    if (ec) return "cannot move the old " + utf8Of(folder) + " aside: " + ec.message();
  }
  fs::rename(part, folder, ec);
  if (ec) {
    const std::string why = "cannot rename " + utf8Of(part) + " to " + utf8Of(folder) + ": " + ec.message();
    std::error_code back;
    if (!old.empty()) fs::rename(old, folder, back);
    return why;
  }
  if (ours) fs::remove_all(old, ec);
  if (ec) note = " (the earlier unpack could not be removed: " + utf8Of(old) + ")";
  if (!old.empty() && !ours) note = " (the folder that was there is kept as " + utf8Of(old) + ")";
  return {};
}

}  // namespace

DiscExtraction extractDisc(assets::FileSystem& source, const fs::path& folder, const ExtractProgressFn& progress) {
  auto files = filesBelow(source, "");
  if (!files.ok()) return {ExtractStatus::Failed, "the disc cannot be listed: " + files.error};
  ExtractProgress done;
  for (const SourceFile& file : files.value) done.bytesTotal += file.size;

  const fs::path part = unfinishedUnpackOf(folder);
  switch (clearUnfinishedUnpack(folder)) {   // a cancelled or killed unpack of before
    case UnfinishedUnpack::InProgress: return {ExtractStatus::Failed, "another start of Kamata is unpacking the disc into " + utf8Of(part) + " now"};
    case UnfinishedUnpack::NotOurs: return {ExtractStatus::Failed, utf8Of(part) + " is in the way and is not an unpack of Kamata's: move or delete it, then start again"};
    case UnfinishedUnpack::CouldNotRemove: return {ExtractStatus::Failed, "an earlier unfinished unpack, " + utf8Of(part) + ", cannot be removed"};
    case UnfinishedUnpack::None:
    case UnfinishedUnpack::Removed: break;
  }
  std::error_code ec;
  fs::create_directories(part, ec);
  if (ec) return {ExtractStatus::Failed, "cannot make " + utf8Of(part) + ": " + ec.message()};
  // Held for the whole unpack, so another start sees the unpack as in progress (`clearUnfinishedUnpack`); its presence marks the folder ours.
  std::optional<HeldLockFile> lock(std::in_place, part / kUnpackLockName);
  if (lock->state() == LockState::Held) return {ExtractStatus::Failed, "another start of Kamata is unpacking the disc into " + utf8Of(part) + " now"};
  if (lock->state() != LockState::Acquired) return {ExtractStatus::Failed, lock->error()};
  const auto fail = [&](ExtractStatus status, std::string message) {
    lock.reset();
    std::error_code left;
    fs::remove_all(part, left);
    if (left) message += " (" + utf8Of(part) + " could not be removed: " + left.message() + "; it has no manifest and is removed by the next unpack)";
    return DiscExtraction{status, std::move(message)};
  };

  std::ostringstream manifest;
  manifest << kManifestHeader << '\n';
  for (const SourceFile& file : files.value) {
    const fs::path to = part / fs::path(file.path);
    fs::create_directories(to.parent_path(), ec);
    const Copied copied = copyFile(source, file, to, done, progress);
    if (copied.cancelled) return fail(ExtractStatus::Cancelled, "cancelled: nothing was kept");
    if (!copied.error.empty()) return fail(ExtractStatus::Failed, copied.error);
    manifest << copied.hash << ' ' << file.size << ' ' << file.path << '\n';
  }
  if (const core::Status written = replaceFileText(part / kDiscManifestName, manifest.str()); !written.ok()) return fail(ExtractStatus::Failed, written.error);
  std::string note;
  lock.reset();   // closed (a folder with an open file in it cannot be renamed), removed once the folder has its name
  if (const std::string placed = putInPlace(part, folder, note); !placed.empty()) return fail(ExtractStatus::Failed, placed);
  fs::remove(folder / kUnpackLockName, ec);
  return {ExtractStatus::Done, std::to_string(files.value.size()) + " files, " + std::to_string(done.bytesTotal) + " bytes, into " + utf8Of(folder) + note};
}

fs::path unfinishedUnpackOf(const fs::path& folder) { return withSuffix(folder, ".part"); }

UnfinishedUnpack clearUnfinishedUnpack(const fs::path& folder) {
  const fs::path part = unfinishedUnpackOf(folder);
  std::error_code ec;
  if (!fs::exists(fs::symlink_status(part, ec))) return UnfinishedUnpack::None;
  if (fs::is_symlink(fs::symlink_status(part, ec)) || !fs::is_directory(part, ec) || !fs::is_regular_file(part / kUnpackLockName, ec)) return UnfinishedUnpack::NotOurs;
  switch (removeLockFileUnlessHeld(part / kUnpackLockName).state) {
    case LockState::Held: return UnfinishedUnpack::InProgress;   // the unpacking start holds it
    case LockState::Failed: return UnfinishedUnpack::CouldNotRemove;
    case LockState::Acquired: break;
  }
  fs::remove_all(part, ec);
  return ec ? UnfinishedUnpack::CouldNotRemove : UnfinishedUnpack::Removed;
}

bool hasDiscManifest(const fs::path& folder) {
  std::error_code ec;
  return fs::is_regular_file(folder / kDiscManifestName, ec);
}

core::Status checkUnpackedDisc(const fs::path& folder) {
  std::ifstream in(folder / kDiscManifestName, std::ios::binary);
  if (!in) return core::failed(utf8Of(folder) + " has no " + kDiscManifestName);
  std::string line;
  if (!std::getline(in, line) || line != kManifestHeader) return core::failed(utf8Of(folder / kDiscManifestName) + " is not a manifest of this version");
  std::size_t count = 0;
  while (std::getline(in, line)) {
    std::istringstream fields(line);
    std::string hash, path;
    std::uint64_t size = 0;
    if (!(fields >> hash >> size) || !std::getline(fields >> std::ws, path) || hash.size() != 64 || path.empty()) return core::failed("the manifest in " + utf8Of(folder) + " has a bad line: " + line);
    std::error_code ec;
    const fs::path file = folder / fs::path(path);
    const std::uintmax_t actual = fs::file_size(file, ec);
    if (ec) return core::failed(utf8Of(file) + " is missing");
    if (actual != size) return core::failed(utf8Of(file) + " has " + std::to_string(actual) + " bytes, the manifest says " + std::to_string(size));
    ++count;
  }
  if (count == 0) return core::failed("the manifest in " + utf8Of(folder) + " lists no file");
  return core::done();
}

}  // namespace kamata::host

#pragma once
// The user's disc unpacked once into a folder of its files (ours, the portable launch: docs/status/k8/portable-launch.md 3), so that every later start reads files instead of decompressing the CHD
// (D1952). Every file is written, hashed as it is written, read back and hashed again; a manifest of each file's path, size and SHA-256 is written last, and the folder only takes its name after it.
// A cancelled or failed extraction leaves nothing behind that carries a manifest.
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

#include "assets/file_system.h"
#include "core/status.h"

namespace kamata::host {

// The manifest's name inside an unpacked disc.
inline constexpr const char* kDiscManifestName = "kamata-disc.manifest";

struct ExtractProgress {
  std::uint64_t bytesDone = 0, bytesTotal = 0;
};

// Told after each piece; returns false to cancel.
using ExtractProgressFn = std::function<bool(const ExtractProgress&)>;

enum class ExtractStatus : std::uint8_t { Done, Cancelled, Failed };

struct DiscExtraction {
  ExtractStatus status = ExtractStatus::Failed;
  std::string message;   // what failed, or where the files went
};

// Unpacks every file of `source` into `folder`: through `<folder>.part`, renamed to `folder` once complete. A `folder` already there with a manifest (an earlier unpack that no longer checks) is
// replaced; one without a manifest (the user's own) is renamed aside, never deleted.
DiscExtraction extractDisc(assets::FileSystem& source, const std::filesystem::path& folder, const ExtractProgressFn& progress);

// The file an unpack holds open in `<folder>.part` while it runs: it marks the folder as Kamata's, and while it is open it cannot be deleted (Windows), so another start can tell a live unpack from a
// killed one.
inline constexpr const char* kUnpackLockName = "kamata-unpack.lock";

// Where `extractDisc` unpacks before the folder takes its name.
std::filesystem::path unfinishedUnpackOf(const std::filesystem::path& folder);

// What a start found where `extractDisc` would unpack, and did with it:
// - None: nothing there.
// - Removed: a killed unpack (its lock not held), removed.
// - InProgress: another start's live unpack (its lock held), left alone.
// - NotOurs: no lock, a link or not a folder; left alone, never deleted.
// - CouldNotRemove: a killed unpack that could not be removed (its lock file or its folder).
enum class UnfinishedUnpack : std::uint8_t { None, Removed, InProgress, NotOurs, CouldNotRemove };
UnfinishedUnpack clearUnfinishedUnpack(const std::filesystem::path& folder);

// Whether `folder` holds a manifest (an unpack of Kamata's, whole or not).
bool hasDiscManifest(const std::filesystem::path& folder);

// Whether `folder` is a whole unpack: its manifest reads and every file it lists is there with its size (the hashes are checked when unpacking, not at each start). Fails saying which file and why.
core::Status checkUnpackedDisc(const std::filesystem::path& folder);

}  // namespace kamata::host

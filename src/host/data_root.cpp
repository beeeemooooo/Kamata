#include "host/data_root.h"

#include <system_error>

#include "host/file_bytes.h"
#include "host/path_text.h"

namespace kamata::host {

namespace fs = std::filesystem;

namespace {

#ifdef _WIN32
constexpr const char* kExeName = "kamata.exe";
#else
constexpr const char* kExeName = "kamata";
#endif

// Makes the fallback; the reason it cannot be made, else empty.
std::string makeFallback(const fs::path& fallback) {
  if (fallback.empty()) return "the system gives no such folder";
  std::error_code ec;
  fs::create_directories(fallback, ec);
  return ec ? ec.message() : std::string();
}

}  // namespace

DataRoot chooseDataRoot(const fs::path& exeFolder, const fs::path& fallback, const std::function<bool(const fs::path&)>& writable) {
  const bool canWrite = !exeFolder.empty() && (writable ? writable(exeFolder) : folderWritable(exeFolder));
  if (canWrite) return {exeFolder, true, {}};
  DataRoot root{fallback, false, "the folder of " + std::string(kExeName) + " (" + utf8Of(exeFolder) + ") cannot be written: the player's files are in " + utf8Of(fallback)};
  if (const std::string why = makeFallback(fallback); !why.empty()) root.note += ", which cannot be made either (" + why + "): nothing will be kept";
  return root;
}

DataRoot bundledDataRoot(const fs::path& fallback) {
  DataRoot root{fallback, false, {}};
  if (const std::string why = makeFallback(fallback); !why.empty()) root.note = "the player's files go in " + utf8Of(fallback) + ", which cannot be made (" + why + "): nothing will be kept";
  return root;
}

bool insideAppBundle(const fs::path& folder) {
  // The names are matched as written, case and all: `Kamata.APP/Contents` or `Kamata.app/contents` is not a bundle (the packager writes `Kamata.app/Contents`; a hand-renamed bundle on a
  // case-insensitive volume takes the portable root). Any folder below `Contents` counts, so a build tree made inside a bundle (`foo.app/Contents/build/src/host`) is treated as bundled too.
  for (fs::path at = folder; at.has_relative_path(); at = at.parent_path()) {   // each step is shorter, down to the root
    if (at.filename() == "Contents" && at.parent_path().extension() == ".app") return true;
  }
  return false;
}

std::string adoptOldFile(const DataRoot& root, const fs::path& oldFolder, const fs::path& fileName) {
  std::error_code ec;
  if (!root.portable || oldFolder.empty() || fs::equivalent(root.folder, oldFolder, ec)) return {};
  const fs::path from = oldFolder / fileName, to = root.folder / fileName;
  if (fs::exists(to, ec) || !fs::is_regular_file(from, ec)) return {};
  const bool copied = fs::copy_file(from, to, fs::copy_options::skip_existing, ec);
  if (!ec && !copied) return {};   // another start made it meanwhile
  if (ec) return "could not copy " + utf8Of(from) + " into " + utf8Of(root.folder) + ": " + ec.message();
  return "copied " + utf8Of(from) + " into " + utf8Of(root.folder) + " (the old folder is left as it was)";
}

namespace {

// A name only host/file_bytes.h's writes give: `<file>.tmp-<digits>` or `.kamata-write-<digits>`.
bool isOurTemporary(const std::string& name) {
  const auto digitsFrom = [&](std::size_t at) { return at < name.size() && name.find_first_not_of("0123456789", at) == std::string::npos; };
  const std::string marker = kTemporaryMarker, probe = kWriteProbePrefix;
  if (name.starts_with(probe)) return digitsFrom(probe.size());
  const std::size_t at = name.rfind(marker);
  return at != std::string::npos && at > 0 && digitsFrom(at + marker.size());
}

}  // namespace

std::vector<std::string> sweepLeftovers(const fs::path& root, std::chrono::seconds minAge) {
  std::vector<std::string> log;
  std::error_code ec;
  const auto now = fs::file_time_type::clock::now();
  for (const fs::directory_entry& entry : fs::directory_iterator(root, ec)) {
    if (entry.is_symlink(ec) || !entry.is_regular_file(ec) || !isOurTemporary(utf8Of(entry.path().filename()))) continue;
    std::error_code age;
    const auto written = entry.last_write_time(age);   // a file's time moves with every write into it
    if (age || now - written < minAge) continue;
    std::error_code removed;
    fs::remove(entry.path(), removed);
    log.push_back(removed ? "could not remove what an earlier start left, " + utf8Of(entry.path()) + ": " + removed.message() : "removed what an earlier start left: " + utf8Of(entry.path()));
  }
  return log;
}

}  // namespace kamata::host

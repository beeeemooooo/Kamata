// Decode then encode of real saves: byte-equal (K8 gate, "A save round trip", item 1). The saves are the owner's personal data: read only, never copied,
// and this test prints counts, never a name, a time or a path's content. Folders come from KAMATA_SAVE_SAMPLES (semicolon-separated); a file counts as a
// save when its size is the game's 27,104 bytes. Skipped (exit 77), never passed, when the variable is unset.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "career/codec.h"

namespace fs = std::filesystem;
using namespace kamata::career;

namespace {

std::vector<std::string> split_folders(const std::string& s) {
  std::vector<std::string> out;
  std::size_t start = 0;
  while (start <= s.size()) {
    const std::size_t end = s.find(';', start);
    const std::string part = s.substr(start, end == std::string::npos ? std::string::npos : end - start);
    if (!part.empty()) out.push_back(part);
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return out;
}

bool terminated(const std::uint8_t* p, std::size_t n) {
  for (std::size_t i = 0; i < n; ++i)
    if (p[i] == 0) return true;
  return false;
}

}  // namespace

int main() {
  const char* env = std::getenv("KAMATA_SAVE_SAMPLES");
  if (env == nullptr || *env == '\0') {
    std::printf("career_real_saves: SKIPPED, KAMATA_SAVE_SAMPLES is not set\n");
    return 77;
  }
  int files = 0, used = 0, empty = 0, failures = 0, plausible = 0, implausible = 0;
  for (const std::string& folder : split_folders(env)) {
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) {
      std::printf("FAIL a folder of KAMATA_SAVE_SAMPLES is not a directory\n");
      ++failures;
      continue;
    }
    for (const auto& entry : fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec)) {
      if (!entry.is_regular_file(ec) || entry.file_size(ec) != kFileSize) continue;
      std::ifstream in(entry.path(), std::ios::binary);
      const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      ++files;
      auto d = decode(bytes);
      if (!d.ok()) {
        std::printf("FAIL file %d: decode refused: %s\n", files, d.error.c_str());
        ++failures;
        continue;
      }
      auto e = encode(d.value);
      if (!e.ok() || e.value != bytes) {
        std::printf("FAIL file %d: encode(decode(x)) differs from x\n", files);
        ++failures;
        continue;
      }
      for (const Slot& s : d.value.slots) {
        if (!s.record) {
          ++empty;
          continue;
        }
        ++used;
        const Record& r = *s.record;
        // Plausibility, as counts only: the names end, the stored counts equal the flags they count (SAVE.md 4.3), the event log count is in range.
        std::size_t flags = 0;
        for (auto m : r.mode_unlocked) flags += m != 0;
        std::size_t courses = 0;
        for (auto c : r.course_unlocked) courses += c != 0;
        const bool ok = terminated(r.name_long.data(), r.name_long.size()) && terminated(r.name_short.data(), r.name_short.size()) &&
                        r.mode_unlocked_count == 1 + flags && r.course_unlocked_count == courses && r.event_log_count <= 28;
        (ok ? plausible : implausible) += 1;
      }
    }
  }
  if (files == 0) {
    std::printf("FAIL no 27,104-byte file under KAMATA_SAVE_SAMPLES\n");
    return 1;
  }
  std::printf("career_real_saves: %d file(s) round-tripped byte-equal, %d used slot(s) (%d plausible, %d not), %d empty slot(s), %d failure(s)\n", files - failures, used,
              plausible, implausible, empty, failures);
  return failures == 0 ? 0 : 1;
}

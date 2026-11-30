#include "commands/disc_compare_command.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/disc_volume.h"
#include "assets/file_system.h"
#include "command.h"

namespace kamata::tool {
namespace {

constexpr std::size_t kChunkBytes = 1u << 20;

struct Tally {
  std::uint64_t files = 0;
  std::uint64_t bytes = 0;
};

// Compares one file byte for byte; returns an empty string when the same, else what differs.
std::string compareFile(assets::FileSystem& a, assets::FileSystem& b, const std::string& path, Tally& tally) {
  const auto sizeA = assets::fileSizeOf(a, path);
  const auto sizeB = assets::fileSizeOf(b, path);
  if (!sizeA.ok()) return "first disc: " + sizeA.error;
  if (!sizeB.ok()) return "second disc: " + sizeB.error;
  if (sizeA.value != sizeB.value) {
    return "'" + path + "' has " + std::to_string(sizeA.value) + " and " + std::to_string(sizeB.value) + " bytes";
  }
  std::vector<std::uint8_t> left(kChunkBytes), right(kChunkBytes);
  for (std::uint64_t at = 0; at < sizeA.value; at += kChunkBytes) {
    const std::size_t count = static_cast<std::size_t>(std::min<std::uint64_t>(kChunkBytes, sizeA.value - at));
    if (const auto s = assets::readExactly(a, path, at, std::span(left).first(count)); !s.ok()) return s.error;
    if (const auto s = assets::readExactly(b, path, at, std::span(right).first(count)); !s.ok()) return s.error;
    for (std::size_t i = 0; i < count; ++i) {
      if (left[i] != right[i]) return "'" + path + "' differs at byte " + std::to_string(at + i);
    }
    tally.bytes += count;
  }
  ++tally.files;
  return {};
}

// The paths of every file below `directory` in `files`, in the order of the listing.
core::Outcome<std::vector<std::string>> filesBelow(assets::FileSystem& files, const std::string& directory) {
  using Result = core::Outcome<std::vector<std::string>>;
  const auto entries = files.list(directory);
  if (!entries.ok()) return Result::failure(entries.error);
  std::vector<std::string> paths;
  for (const assets::DirectoryEntry& entry : entries.value) {
    const std::string path = directory.empty() ? entry.name : directory + "/" + entry.name;
    if (!entry.info.isDirectory) {
      paths.push_back(path);
      continue;
    }
    const auto inside = filesBelow(files, path);
    if (!inside.ok()) return inside;
    paths.insert(paths.end(), inside.value.begin(), inside.value.end());
  }
  return Result::success(std::move(paths));
}

}  // namespace

int runDiscCompare(std::span<const std::string_view> args) {
  if (args.size() < 2) {
    std::fprintf(stderr, "usage: kamatatool disc-compare <disc a> <disc b> [file]...   (each disc a CHD or a folder)\n");
    return kExitError;
  }
  const std::string pathA(args[0]), pathB(args[1]);
  const auto started = std::chrono::steady_clock::now();
  auto a = assets::openDiscVolume(pathA);
  auto b = assets::openDiscVolume(pathB);
  if (!a.ok() || !b.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", (a.ok() ? b.error : a.error).c_str());
    return kExitError;
  }

  std::vector<std::string> paths;
  for (std::size_t i = 2; i < args.size(); ++i) paths.emplace_back(args[i]);
  if (paths.empty()) {
    const auto all = filesBelow(*a.value, "");
    if (!all.ok()) {
      std::fprintf(stderr, "kamatatool: %s\n", all.error.c_str());
      return kExitError;
    }
    paths = all.value;
  }
  Tally tally;
  for (const std::string& path : paths) {
    if (const std::string difference = compareFile(*a.value, *b.value, path, tally); !difference.empty()) {
      std::printf("DIFFERENT: %s\n", difference.c_str());
      return kExitDiffers;
    }
  }
  const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
  std::printf("same          %llu files, %llu bytes\n", static_cast<unsigned long long>(tally.files), static_cast<unsigned long long>(tally.bytes));
  std::printf("timing        %.3f s to read both\n", seconds);
  return kExitOk;
}

}  // namespace kamata::tool

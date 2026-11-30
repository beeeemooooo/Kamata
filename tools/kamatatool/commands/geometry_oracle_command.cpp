#include "commands/geometry_oracle_command.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "assets/game_files.h"
#include "assets/geometry/car_lod_tables.h"
#include "assets/geometry/geometry_file.h"
#include "assets/geometry/release_geometry.h"
#include "command.h"
#include "core/hash.h"
#include "file_io.h"

namespace kamata::tool {
namespace {

namespace geo = assets::geometry;
namespace fs = std::filesystem;

struct Read {
  std::uint16_t entry = 0;
  std::uint32_t destination = 0;
  std::uint32_t bytes = 0;
};

// A whole number in decimal, or in hex with 0x. False for anything else.
template <class T>
bool parseNumber(const std::string& text, T& value) {
  if (text.empty()) return false;
  const bool hex = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X');
  const char* first = text.data() + (hex ? 2 : 0);
  const char* last = text.data() + text.size();
  const auto parsed = std::from_chars(first, last, value, hex ? 16 : 10);
  return parsed.ec == std::errc{} && parsed.ptr == last;
}

// reads.tsv: seq tick state layer entry dest padded size, tab separated, a header line. Only the reads that decompress ('A') give
// an entry as the game sees it. Fails with the file and the line of a row that is not of that form.
bool parseReads(const fs::path& file, std::vector<Read>& reads, std::string& error) {
  std::ifstream in(file);
  if (!in) {
    error = "cannot open " + file.string();
    return false;
  }
  std::string line;
  std::getline(in, line);
  for (std::size_t number = 2; std::getline(in, line); ++number) {
    std::istringstream row(line);
    std::string seq, tick, state, layer, entry, dest, padded, size;
    Read read;
    if (!(row >> seq >> tick >> state >> layer >> entry >> dest >> padded >> size) || !parseNumber(entry, read.entry) ||
        !parseNumber(dest, read.destination) || !parseNumber(size, read.bytes)) {
      error = file.string() + ":" + std::to_string(number) + ": not a read row (seq tick state layer entry dest padded size)";
      return false;
    }
    if (layer == "A") reads.push_back(read);
  }
  return true;
}

bool parseHeapStart(const fs::path& file, std::uint32_t& start, std::string& error) {
  std::ifstream in(file);
  if (!in) {
    error = "cannot open " + file.string();
    return false;
  }
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("heap_start=", 0) == 0) {
      if (parseNumber(line.substr(11), start)) return true;
      error = file.string() + ": the heap_start line has no number";
      return false;
    }
  }
  error = file.string() + ": no heap_start line";
  return false;
}

std::string problemsOf(const geo::LiftedFile& f) {
  std::string out;
  for (const std::string& p : f.problems) out += (out.empty() ? "" : "; ") + p;
  return out;
}

}  // namespace

int runGeometryOracle(std::span<const std::string_view> args) {
  if (args.size() != 2) {
    std::fprintf(stderr, "usage: kamatatool geometry-oracle <loads folder> <disc: CHD or folder>\n");
    return kExitError;
  }
  const fs::path loads{std::string(args[0])};
  auto game = assets::GameFiles::open(fs::path(std::string(args[1])));
  if (!game.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", game.error.c_str());
    return kExitError;
  }
  auto lod = geo::readCarLodTables(game.value->files(), game.value->release());
  if (!lod.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", lod.error.c_str());
    return kExitError;
  }
  const assets::GeometryRelease& row = game.value->release().geometry;

  std::vector<fs::path> runs;
  std::error_code ec;
  for (const auto& d : fs::directory_iterator(loads, ec))
    if (d.is_directory() && fs::exists(d.path() / "heapA.bin") && fs::exists(d.path() / "reads.tsv")) runs.push_back(d.path());
  if (ec || runs.empty()) {
    std::fprintf(stderr, "kamatatool: no oracle load folders under %s\n", loads.string().c_str());
    return kExitError;
  }
  std::sort(runs.begin(), runs.end());

  std::map<std::uint16_t, geo::LiftedFile> fromDisc;  // by entry, lifted once
  std::map<std::uint16_t, unsigned> coverage;
  unsigned compared = 0, differences = 0;
  for (const fs::path& run : runs) {
    std::uint32_t heapStart = 0;
    std::vector<Read> reads;
    std::string error;
    auto heap = readFile((run / "heapA.bin").string());
    if (!heap.ok() || !parseHeapStart(run / "load.txt", heapStart, error) || !parseReads(run / "reads.tsv", reads, error)) {
      std::fprintf(stderr, "kamatatool: %s\n", error.empty() ? heap.error.c_str() : error.c_str());
      return kExitError;
    }
    for (const Read& r : reads) {
      const auto kind = geo::kindOf(row, r.entry);
      if (!kind) continue;
      if (r.destination < heapStart || std::uint64_t{r.destination} - heapStart + r.bytes > heap.value.size()) {
        std::printf("%s entry %u: its bytes are not in the heap image\n", run.filename().string().c_str(), r.entry);
        ++differences;
        continue;
      }
      const unsigned model = *kind == geo::FileKind::CarModel ? (r.entry - row.firstCarEntry) / row.entriesPerCar : 0;
      if (!fromDisc.count(r.entry)) {
        auto bytes = game.value->archive().readUnpacked(r.entry);
        if (!bytes.ok()) {
          std::fprintf(stderr, "kamatatool: %s\n", bytes.error.c_str());
          return kExitError;
        }
        fromDisc[r.entry] = geo::liftFile(geo::FileView::stored(bytes.value), *kind, model, lod.value);
      }
      const std::span<const std::uint8_t> image(heap.value.data() + (r.destination - heapStart), r.bytes);
      const geo::LiftedFile fromImage = geo::liftFile(geo::FileView::relocated(image, r.destination), *kind, model, lod.value);
      const geo::LiftedFile& expected = fromDisc[r.entry];
      ++compared;
      ++coverage[r.entry];
      if (!fromImage.lifted || !expected.lifted || fromImage.hash != expected.hash || fromImage.visibilityHash != expected.visibilityHash || !(fromImage.counts == expected.counts)) {
        ++differences;
        std::printf("%s entry %u DIFFERS: image %s %s, disc %s %s\n", run.filename().string().c_str(), r.entry,
                    fromImage.lifted ? core::toHex16(fromImage.hash).c_str() : "-", problemsOf(fromImage).c_str(),
                    expected.lifted ? core::toHex16(expected.hash).c_str() : "-", problemsOf(expected).c_str());
      }
    }
  }
  std::size_t courses = 0, cars = 0;
  for (const auto& [entry, n] : coverage) (*geo::kindOf(row, entry) == geo::FileKind::Course ? courses : cars)++;
  std::printf("loads         %zu\n", runs.size());
  std::printf("compared      %u files (%zu distinct courses of %zu, %zu distinct car models of %u)\n", compared, courses, row.courseEntries.size(), cars, row.carModels);
  std::printf("differences   %u\n", differences);
  return differences == 0 ? kExitOk : kExitDiffers;
}

}  // namespace kamata::tool

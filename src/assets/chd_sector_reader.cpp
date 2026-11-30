#include "assets/chd_sector_reader.h"

#include <libchdr/chd.h>

#include <algorithm>
#include <charconv>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "assets/path.h"

namespace kamata::assets {
namespace {

// The CHD file as libchdr reads it: through our own stream, so that a path with any character opens (libchdr's own open takes a
// narrow string) and no host call is needed.
struct StreamFile {
  std::ifstream stream;
  std::uint64_t size = 0;
};

std::uint64_t streamSize(void* file) { return static_cast<StreamFile*>(file)->size; }

std::size_t streamRead(void* buffer, std::size_t size, std::size_t count, void* file) {
  if (size == 0 || count == 0) return 0;
  std::ifstream& in = static_cast<StreamFile*>(file)->stream;
  in.read(static_cast<char*>(buffer), static_cast<std::streamsize>(size * count));
  const std::size_t got = static_cast<std::size_t>(in.gcount()) / size;
  if (!in) in.clear();
  return got;
}

int streamClose(void* file) {
  delete static_cast<StreamFile*>(file);
  return 0;
}

int streamSeek(void* file, std::int64_t offset, int whence) {
  std::ifstream& in = static_cast<StreamFile*>(file)->stream;
  in.clear();
  const std::ios_base::seekdir from = whence == 0 ? std::ios::beg : whence == 1 ? std::ios::cur : std::ios::end;
  in.seekg(static_cast<std::streamoff>(offset), from);
  return in ? 0 : -1;
}

// The frame of a CD image in a CHD: 2,352 bytes of sector and 96 of sub-channel.
constexpr std::uint32_t kFrameBytes = 2352 + 96;

const core_file_callbacks kStreamCallbacks = {streamSize, streamRead, streamClose, streamSeek};

// Where a track's sectors sit in the frames of the image: the frame of its first sector, how many there are, and the offset of
// the 2,048 data bytes within the frame.
struct TrackLayout {
  std::uint32_t firstFrame = 0;
  std::uint32_t sectors = 0;
  std::uint32_t dataOffset = 0;
};

// The "KEY:value" words of a track's metadata text.
std::map<std::string, std::string> metadataWords(const std::string& text) {
  std::map<std::string, std::string> words;
  std::size_t at = 0;
  while (at < text.size()) {
    const std::size_t end = std::min(text.find(' ', at), text.size());
    const std::string word = text.substr(at, end - at);
    const std::size_t colon = word.find(':');
    if (colon != std::string::npos) words[word.substr(0, colon)] = word.substr(colon + 1);
    at = end + 1;
  }
  return words;
}

// A decimal number of the metadata text; fails for anything else.
bool parseNumber(const std::string& text, std::uint32_t& value) {
  const char* end = text.data() + text.size();
  const auto [stop, error] = std::from_chars(text.data(), end, value);
  return error == std::errc() && stop == end && !text.empty();
}

core::Outcome<TrackLayout> layoutOfFirstTrack(chd_file* chd) {
  using Result = core::Outcome<TrackLayout>;
  char text[256] = {};
  std::uint32_t length = 0;
  if (chd_get_metadata(chd, CDROM_TRACK_METADATA2_TAG, 0, text, sizeof text - 1, &length, nullptr, nullptr) != CHDERR_NONE) {
    return Result::failure("the CHD has no CHT2 track metadata (a DVD or hard-disk image, or an old CD image with CHTR metadata: not read)");
  }
  const auto words = metadataWords(text);
  const auto word = [&](const char* key) -> std::string {
    const auto it = words.find(key);
    return it == words.end() ? std::string() : it->second;
  };
  const std::string type = word("TYPE");
  std::uint32_t dataOffset = 0;
  if (type == "MODE1" || type == "MODE2_FORM1") {
    dataOffset = 0;  // cooked: the 2,048 bytes start the frame
  } else if (type == "MODE1_RAW") {
    dataOffset = 16;  // sync 12, header 4
  } else if (type == "MODE2_RAW") {
    dataOffset = 24;  // sync 12, header 4, sub-header 8
  } else if (type == "MODE2" || type == "MODE2_FORM_MIX") {
    dataOffset = 8;  // sub-header 8
  } else {
    return Result::failure("the first track of the CHD is '" + type + "', not a data track this reads");
  }
  TrackLayout layout;
  layout.dataOffset = dataOffset;
  if (!parseNumber(word("FRAMES"), layout.sectors)) return Result::failure("the first track's metadata has no frame count");
  // A pregap that the image stores ("PGTYPE:V...") comes before logical sector 0.
  const std::string pregapType = word("PGTYPE");
  if (!pregapType.empty() && pregapType[0] == 'V') {
    if (!parseNumber(word("PREGAP"), layout.firstFrame)) return Result::failure("the first track's metadata has a stored pregap with no length");
    // The frames of a track with a stored pregap include the pregap, which is not part of the volume (assumed from chdman: no such
    // image is at hand to test).
    if (layout.firstFrame > layout.sectors) return Result::failure("the first track's stored pregap is longer than the track");
    layout.sectors -= layout.firstFrame;
  }
  return Result::success(layout);
}

class ChdSectorReader final : public SectorReader {
 public:
  ChdSectorReader(chd_file* chd, TrackLayout layout, std::uint32_t unitBytes, std::uint32_t unitsPerHunk)
      : chd_(chd), layout_(layout), unitBytes_(unitBytes), unitsPerHunk_(unitsPerHunk), hunk_(std::size_t{unitBytes} * unitsPerHunk) {}
  ~ChdSectorReader() override { chd_close(chd_); }
  ChdSectorReader(const ChdSectorReader&) = delete;
  ChdSectorReader& operator=(const ChdSectorReader&) = delete;

  std::uint32_t sectorCount() const override { return layout_.sectors; }

  core::Status readSector(std::uint32_t sector, std::span<std::uint8_t> out) override {
    if (out.size() != kSectorBytes) return core::failed("a sector is read into exactly 2048 bytes");
    if (sector >= layout_.sectors) {
      return core::failed("sector " + std::to_string(sector) + " is outside the image (" + std::to_string(layout_.sectors) + " sectors)");
    }
    const std::uint32_t frame = layout_.firstFrame + sector;  // below the image's frame count: checked when the image is opened
    const std::uint32_t hunk = frame / unitsPerHunk_;
    if (hunk != cachedHunk_) {
      cachedHunk_ = kNoHunk;
      const chd_error error = chd_read(chd_, hunk, hunk_.data());
      if (error != CHDERR_NONE) {
        return core::failed("hunk " + std::to_string(hunk) + " of the CHD (sector " + std::to_string(sector) + "): " + chd_error_string(error));
      }
      cachedHunk_ = hunk;
    }
    const std::size_t at = std::size_t{frame % unitsPerHunk_} * unitBytes_ + layout_.dataOffset;
    std::memcpy(out.data(), hunk_.data() + at, kSectorBytes);
    return core::done();
  }

 private:
  static constexpr std::uint32_t kNoHunk = 0xFFFFFFFFu;

  chd_file* chd_;
  TrackLayout layout_;
  std::uint32_t unitBytes_;
  std::uint32_t unitsPerHunk_;
  std::vector<std::uint8_t> hunk_;
  std::uint32_t cachedHunk_ = kNoHunk;
};

}  // namespace

core::Outcome<std::unique_ptr<SectorReader>> openChdSectorReader(const std::filesystem::path& path) {
  using Result = core::Outcome<std::unique_ptr<SectorReader>>;
  auto file = std::make_unique<StreamFile>();
  file->stream.open(path, std::ios::binary);
  if (!file->stream) return Result::failure(pathText(path) + ": cannot open");
  file->stream.seekg(0, std::ios::end);
  const std::streamoff end = file->stream.tellg();
  if (end < 0) return Result::failure(pathText(path) + ": cannot find the size of the file");
  file->size = static_cast<std::uint64_t>(end);
  file->stream.seekg(0, std::ios::beg);

  // libchdr owns the stream from here and closes it, through streamClose, on failure as well.
  chd_file* chd = nullptr;
  const chd_error error = chd_open_core_file_callbacks(&kStreamCallbacks, file.release(), CHD_OPEN_READ, nullptr, &chd);
  if (error != CHDERR_NONE) return Result::failure(pathText(path) + ": not a CHD this can read (" + chd_error_string(error) + ")");

  const chd_header* header = chd_get_header(chd);
  if (header->unitbytes != kFrameBytes || header->hunkbytes % header->unitbytes != 0) {
    chd_close(chd);
    return Result::failure(pathText(path) + ": the CHD is not a CD image (units of " + std::to_string(header->unitbytes) + " bytes)");
  }
  const auto layout = layoutOfFirstTrack(chd);
  if (!layout.ok()) {
    chd_close(chd);
    return Result::failure(pathText(path) + ": " + layout.error);
  }
  const std::uint64_t frames = std::uint64_t{header->totalhunks} * (header->hunkbytes / header->unitbytes);
  if (std::uint64_t{layout.value.firstFrame} + layout.value.sectors > frames) {
    chd_close(chd);
    return Result::failure(pathText(path) + ": the first track has " + std::to_string(layout.value.firstFrame + std::uint64_t{layout.value.sectors}) +
                           " frames but the image holds " + std::to_string(frames));
  }
  return Result::success(std::make_unique<ChdSectorReader>(chd, layout.value, header->unitbytes, header->hunkbytes / header->unitbytes));
}

}  // namespace kamata::assets

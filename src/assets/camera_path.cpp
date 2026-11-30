#include "assets/camera_path.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <string>

#include "core/byte_io.h"
#include "core/status.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kSections = 4;
constexpr std::uint32_t kSectionHeader = 0x10, kRecordBytes = 0x10;
constexpr std::uint32_t kStaticBytes = 0x30, kMovingBytes = 0x60, kEffectsBytes = 0x20;
constexpr std::uint32_t kLargestShotKind = 3, kLargestPointKind = 4;
constexpr std::uint32_t kMagic = 0x006D4143;   // "CAm\0"

// The shot's bytes by its kind: bit 0 says it moves, bit 1 that the effects record follows.
constexpr std::uint32_t shotBytes(std::uint32_t kind) { return ((kind & 1) != 0 ? kMovingBytes : kStaticBytes) + ((kind & 2) != 0 ? kEffectsBytes : 0); }

using Result = core::Outcome<CameraPath>;

// A shot's words in the file's order. The first thing that is wrong is kept in `error`.
class ShotReader {
 public:
  explicit ShotReader(std::span<const std::uint8_t> bytes) : reader_(bytes) {}

  bool read(std::uint32_t kind, CameraShot& shot) {
    shot.moving = (kind & 1) != 0;
    std::array<CameraPointKind, 4> kinds{};
    for (std::size_t i = 0; i < (shot.moving ? 4u : 2u); ++i) kinds[i] = pointKind();
    if (shot.moving) {
      const core::Vec4 eyeA = vec(), targetA = vec(), eyeB = vec(), targetB = vec();
      shot.from = {kinds[0], kinds[1], eyeA, targetA};
      shot.to = {kinds[2], kinds[3], eyeB, targetB};
      shot.nodeHint = real();
      shot.tailWord = reader_.u32();   // +0x54
      shot.easeA = real();
      shot.easeB = real();
    } else {
      shot.nodeHint = real();
      shot.tailWord = reader_.u32();   // +0xC
      const core::Vec4 eye = vec(), target = vec();
      shot.from = shot.to = {kinds[0], kinds[1], eye, target};
    }
    if ((kind & 2) != 0) shot.effects = effects();
    return error_.empty();
  }

  const std::string& error() const { return error_; }

 private:
  CameraPointKind pointKind() {
    const std::uint32_t kind = reader_.u32();
    if (kind > kLargestPointKind) fail("the point kind " + std::to_string(kind));
    return static_cast<CameraPointKind>(kind);
  }

  float real() {
    const float value = std::bit_cast<float>(reader_.u32());
    if (!std::isfinite(value)) fail("a float that is not finite");
    return value;
  }

  core::Vec4 vec() {
    core::Vec4 v;
    v.x = real();
    v.y = real();
    v.z = real();
    v.w = real();
    return v;
  }

  CameraEffects effects() {
    CameraEffects record;
    record.flags = reader_.u16();
    record.options = reader_.u16();
    record.k = real();
    record.min = real();
    record.max = real();
    for (float& r : record.rect) r = real();
    return record;
  }

  bool fail(const std::string& what) {
    if (error_.empty()) error_ = what;
    return false;
  }

  core::ByteReader reader_;
  std::string error_;
};

Result failure(const std::string& what) { return Result::failure("camera path: " + what); }

// Reads the records of one section, appending each shot to `path`: the intro for section 0, else the demo's section.
core::Status readSection(std::uint32_t index, std::span<const std::uint8_t> bytes, CameraPath& path) {
  const auto bad = [&](const std::string& what) { return core::failed("camera path: section " + std::to_string(index) + ": " + what); };
  core::ByteReader header(bytes);
  const std::uint32_t magic = header.u32(), size = header.u32(), count = header.u32(), records = header.u32();
  if (!header.ok()) return bad("shorter than its header");
  if (magic != kMagic) return bad("the magic is not \"CAm\"");
  if (size != bytes.size()) return bad("its size says " + std::to_string(size) + " bytes and the file gives it " + std::to_string(bytes.size()));
  if (records != kSectionHeader) return bad("the records start at " + std::to_string(records) + ", not 16");
  if (count > (bytes.size() - kSectionHeader) / kRecordBytes) return bad("its " + std::to_string(count) + " records run past the section");
  for (std::uint32_t i = 0; i < count; ++i) {
    core::ByteReader record(bytes.subspan(records + kRecordBytes * i, kRecordBytes));
    const std::uint16_t first = record.u16(), second = record.u16();
    const std::uint32_t number = record.u32(), kind = record.u32(), offset = record.u32();
    const std::string which = "record " + std::to_string(i);
    if (number != i) return bad(which + " is numbered " + std::to_string(number));
    if (kind > kLargestShotKind) return bad(which + " has the shot kind " + std::to_string(kind));
    if (offset > bytes.size() || bytes.size() - offset < shotBytes(kind)) return bad("the shot of " + which + " runs past the section");
    CameraShot shot;
    ShotReader shots(bytes.subspan(offset, shotBytes(kind)));
    if (!shots.read(kind, shot)) return bad("the shot of " + which + ": " + shots.error());
    if (index == 0) path.intro.push_back({first, second, shot});
    else path.demo[index - 1].push_back({first, second, shot});
  }
  return core::done();
}

}  // namespace

core::Outcome<CameraPath> parseCameraPath(std::span<const std::uint8_t> file) {
  core::ByteReader header(file);
  if (file.size() > UINT32_MAX) return failure("the file is over 4 GB");
  const std::uint32_t count = header.u32();
  if (count != kSections) return failure("the file starts with a section count of " + std::to_string(count) + ", not 4");
  std::array<std::uint32_t, kSections> offsets{};
  for (std::uint32_t& offset : offsets) offset = header.u32();
  if (!header.ok()) return failure("the file is shorter than its section table");
  CameraPath path;
  for (std::uint32_t s = 0; s < kSections; ++s) {
    const std::uint32_t end = s + 1 < kSections ? offsets[s + 1] : static_cast<std::uint32_t>(file.size());
    const std::string where = "section " + std::to_string(s) + " at offset " + std::to_string(offsets[s]) + " of a file of " + std::to_string(file.size()) + " bytes";
    if (offsets[s] < 4 + 4 * kSections) return failure(where + " starts inside the section table");
    if (offsets[s] > file.size()) return failure(where + " starts past the end");
    if (end < offsets[s]) return failure(where + ": the section offsets do not rise");
    if (end > file.size()) return failure(where + " ends past the end of the file");
    const core::Status status = readSection(s, file.subspan(offsets[s], end - offsets[s]), path);
    if (!status.ok()) return Result::failure(status.error);
  }
  return Result::success(std::move(path));
}

}  // namespace kamata::assets

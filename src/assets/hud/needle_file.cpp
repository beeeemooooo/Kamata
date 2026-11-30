#include "assets/hud/needle_file.h"

#include <string>

#include "assets/r5_pack.h"
#include "core/byte_io.h"
#include "core/float_bits.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kThresholdsAt = 0x10;  // the two thresholds, a word no draw reads, then the three slopes
constexpr std::size_t kPackAt = 0x30;        // the pack of meshes
constexpr std::uint32_t kHubRowBytes = 16;

}  // namespace

core::Outcome<HudNeedleFile> readHudNeedleFile(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<HudNeedleFile>;
  if (bytes.size() < kPackAt) return Result::failure("the needle file is " + std::to_string(bytes.size()) + " bytes, too short for its header");
  HudNeedleFile file;
  {
    core::ByteReader header(bytes.subspan(kThresholdsAt));
    file.rule.low = header.u16();
    file.rule.high = header.u16();
    header.u32();
    file.rule.slopeAbove = core::bitsToFloat(header.u32());
    file.rule.slopeMiddle = core::bitsToFloat(header.u32());
    file.rule.slopeBelow = core::bitsToFloat(header.u32());
  }
  const auto meshBytes = r5PackSection(bytes.subspan(kPackAt), 0);
  if (!meshBytes.ok()) return Result::failure("the needle file's mesh: " + meshBytes.error);

  auto mesh = readHudMesh(meshBytes.value);
  if (!mesh.ok()) return Result::failure("the needle file's mesh: " + mesh.error);
  file.strips = std::move(mesh.value);
  return Result::success(std::move(file));
}

core::Outcome<HudNeedleHub> readHudNeedleHub(const ExecutableImage& image, const HudRelease& release, const HudFiles& files) {
  using Result = core::Outcome<HudNeedleHub>;
  if (!files.firstIsNeedleFile()) return Result::failure("the HUD kind " + std::to_string(files.kind) + " has a tachometer file, not a needle file, and no pointer hub");
  ImageReader reader(image);
  const std::uint32_t at = release.needleHubTable + kHubRowBytes * static_cast<std::uint32_t>(files.kind);
  HudNeedleHub hub;
  hub.x = reader.f32(at);
  hub.y = reader.f32(at + 4);
  hub.scale = reader.f32(at + 8);
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  return Result::success(hub);
}

}  // namespace kamata::assets

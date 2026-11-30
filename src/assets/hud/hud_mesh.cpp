#include "assets/hud/hud_mesh.h"

#include <string>
#include <utility>

#include "core/byte_io.h"

namespace kamata::assets {
namespace {

constexpr std::size_t kVertexBytes = 8;

}  // namespace

core::Outcome<HudMesh> readHudMesh(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<HudMesh>;
  core::ByteReader mesh(bytes);
  const std::uint16_t strips = mesh.u16();
  mesh.u16();  // not read by the drawing
  if (!mesh.ok() || strips == 0) return Result::failure("the mesh holds no strip");
  HudMesh out;
  out.reserve(strips);
  for (std::uint16_t s = 0; s < strips; ++s) {
    const std::uint32_t count = mesh.u32();
    if (!mesh.ok() || count > mesh.remaining() / kVertexBytes) return Result::failure("strip " + std::to_string(s) + " runs past its mesh");
    HudMeshStrip strip;
    strip.vertices.reserve(count);
    for (std::uint32_t v = 0; v < count; ++v) {
      HudMeshVertex vertex;
      vertex.x = static_cast<std::int16_t>(mesh.u16());
      vertex.y = static_cast<std::int16_t>(mesh.u16());
      vertex.z = static_cast<std::int16_t>(mesh.u16());
      vertex.colourIndex = mesh.u16();
      strip.vertices.push_back(vertex);
    }
    out.push_back(std::move(strip));
  }
  return Result::success(std::move(out));
}

}  // namespace kamata::assets

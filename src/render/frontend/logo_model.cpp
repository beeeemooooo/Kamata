#include "render/frontend/logo_model.h"

#include <algorithm>
#include <string>

namespace kamata::render {
namespace {

// The immediates of the set-up `0x2B8820`: the camera's depth (-108.0) and the ambient grey (0.25, +0x1A0 of the object). The three lights the set-up also writes (`obj + 0x140`) do not reach the picture: the car
// builder's light matrix is zero in the oracle's captures (render-logo.md 4).
constexpr float kCameraZ = -108.0f;
constexpr float kAmbient = 0.25f;

LogoModelVertex vertexOf(const assets::geometry::CarVertex& v) {
  LogoModelVertex out;
  for (int i = 0; i < 3; ++i) out.position[i] = v.position[i], out.normal[i] = v.normal[i];
  return out;
}

}  // namespace

core::Outcome<LogoModel> buildLogoModel(const assets::LogoFile& file, const assets::LogoSceneWords& words) {
  using Result = core::Outcome<LogoModel>;
  if (file.parts.size() != kLogoParts) return Result::failure("the logo's model has " + std::to_string(file.parts.size()) + " parts, and the pass draws " + std::to_string(kLogoParts));
  LogoModel model;
  const auto sphere = std::find_if(file.images.begin(), file.images.end(), [](const assets::LogoImage& image) { return image.chain == assets::kLogoSphereChain; });
  if (sphere == file.images.end()) return Result::failure("the logo file has no sphere picture (chain " + std::to_string(assets::kLogoSphereChain) + ")");
  model.environmentImage = static_cast<std::uint32_t>(sphere - file.images.begin());
  for (std::size_t p = 0; p < kLogoParts; ++p) {
    const assets::geometry::CarMesh& mesh = file.parts[p].mesh;
    LogoModelPart& part = model.parts[p];
    part.first = static_cast<std::uint32_t>(model.vertices.size());
    for (const bool environment : {true, false}) {   // the environment blocks first, so that they are the head of the part's range
      for (const assets::geometry::CarRange& range : mesh.ranges) {
        if (assets::geometry::hasEnvironmentPass(range.blockType) != environment) continue;
        if (range.draw.firstIndex + range.draw.indexCount > mesh.indices.size()) return Result::failure("part " + std::to_string(p) + " has a block whose triangles run past its index list");
        for (std::uint32_t k = 0; k < range.draw.indexCount; ++k) {
          const std::uint32_t index = mesh.indices[range.draw.firstIndex + k];
          if (index >= mesh.vertices.size()) return Result::failure("part " + std::to_string(p) + " has a triangle with a vertex outside its mesh");
          model.vertices.push_back(vertexOf(mesh.vertices[index]));
        }
      }
      if (environment) part.environmentCount = static_cast<std::uint32_t>(model.vertices.size()) - part.first;
    }
    part.count = static_cast<std::uint32_t>(model.vertices.size()) - part.first;
    if (part.count == 0) return Result::failure("part " + std::to_string(p) + " of the logo's model has no triangle");
  }
  model.scene.focal = words.focal;
  model.scene.yScale = words.yScale;
  model.scene.cameraZ = kCameraZ;
  model.scene.ambient = kAmbient;
  return Result::success(std::move(model));
}

}  // namespace kamata::render

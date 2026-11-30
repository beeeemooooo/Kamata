#pragma once
// The other logical ids of the renderer's resources (texture_id.h has the textures'): a mesh and a material are indices into the scene's tables,
// assigned when the scene is prepared, in a fixed order, and never a descriptor slot or a pointer. The executor alone maps them to resources.
#include <cstdint>

namespace kamata::render {

enum class MeshId : std::uint32_t {};
enum class MaterialId : std::uint32_t {};

}  // namespace kamata::render

#pragma once
#include <cstdint>

namespace kamata::host {

// The graphics choices that are made when a race is loaded (the settings rows of `SettingWhen::NextRace`): the world's texture filtering and compression, the ray-traced shadows and reflections,
// the lighting look (`on` is the ray-traced one).
enum class GraphicsChoice : std::uint8_t { TextureFiltering, TextureCompression, RayShadows, RayReflections, Lighting };

}  // namespace kamata::host

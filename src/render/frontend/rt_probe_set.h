#pragma once
// RT lighting L3 (docs/status/rt/l3.md): the CPU half of the objects' irradiance probe. A probe traces a fixed set of directions from an object's centre; this file makes that set and says how the radiance seen along it
// is reduced to an ambient cube (six colours, the light that reaches the object from +x, -x, +y, -y, +z, -z). The GPU pass (render/raytrace/shaders/rt_probe.hlsl) reads the table made here, so what the tests check is
// what the GPU uses. The world's y is down, so the sky is the cube's -y face.
#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace kamata::render {

// One direction of the set and its weight in each of the cube's six faces. The weights of a face sum to one over the set (so a constant radiance gives that colour on every face): the face's cosine lobe, max(0, d . axis),
// normalised.
struct RtProbeRay {
  float direction[3] = {};
  float weight[6] = {};   // faces +x, -x, +y, -y, +z, -z
};

// `count` unit directions covering the sphere evenly (a Fibonacci spiral, each point moved by a hash of its index inside its own cell: deterministic, no two objects differ), with their face weights.
std::vector<RtProbeRay> makeProbeRays(unsigned count);

// The cube of the radiance `radiance[i]` (rgb) seen along ray i: face k = sum over i of weight[k] x radiance.
struct RtAmbientCube {
  float face[6][3] = {};
};
RtAmbientCube reduceProbe(std::span<const RtProbeRay> rays, std::span<const std::array<float, 3>> radiance);

// The cube's light for a unit surface normal: sum over the axes of n_a^2 times the face on the normal's side of that axis.
std::array<float, 3> probeLightFor(const RtAmbientCube& cube, const float normal[3]);

// The GPU's table, three float4 a ray: the direction (w unused), then the weights of faces 0 to 3, then of faces 4 and 5 (zw unused).
std::vector<float> probeTable(std::span<const RtProbeRay> rays);

}  // namespace kamata::render

#include "render/frontend/rt_lighting.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>

#include "core/contract.h"
#include "render/frontend/material_signals.h"
#include "render/frontend/rt_lighting_values.h"
#include "render/frontend/rt_record.h"
#include "render/frontend/rt_shadows.h"

namespace kamata::render {

namespace {

constexpr float kByteToUnit = 1.0f / 255.0f;
constexpr std::uint32_t kMaxGridDim = 512;   // a bound on a cell count per axis (a course is a few tens of cells across)

struct LampKey {
  std::uint32_t bits[6];
  bool operator==(const LampKey& o) const { return std::memcmp(bits, o.bits, sizeof bits) == 0; }
};
struct LampKeyHash {
  std::size_t operator()(const LampKey& k) const {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (std::uint32_t b : k.bits) {
      h ^= b;
      h *= 0x100000001b3ull;
      h ^= h >> 31;
    }
    return static_cast<std::size_t>(h);
  }
};

std::int64_t cellOf(float value, float origin, float cell) { return static_cast<std::int64_t>(std::floor((value - origin) / cell)); }

// The sun lowered to the bake's greatest elevation when it is steeper (the world's up is -y), the azimuth kept; a sun straight overhead takes a fixed azimuth.
core::Vec4 tiltedSun(core::Vec4 sun) {
  const float up = -sun.y;
  if (up <= kRtSunMaxElevationSin) return sun;
  float x = sun.x, z = sun.z;
  const float horizontal = std::sqrt(x * x + z * z);
  if (horizontal < 1e-4f) {
    x = 0.6f;
    z = 0.8f;
  } else {
    x /= horizontal;
    z /= horizontal;
  }
  return {x * kRtSunMaxElevationCos, -kRtSunMaxElevationSin, z * kRtSunMaxElevationCos, 0.0f};
}

}  // namespace

RtLampGrid buildLampGrid(std::span<const RtBakeLamp> lamps, float cell) {
  RtLampGrid grid;
  grid.cell = cell;
  grid.lamps.assign(lamps.begin(), lamps.end());
  if (lamps.empty()) {
    grid.cellStart = {0, 0};
    return grid;
  }
  float lo[3], hi[3];
  for (int k = 0; k < 3; ++k) lo[k] = hi[k] = lamps[0].position[k];
  for (const RtBakeLamp& l : lamps) {
    for (int k = 0; k < 3; ++k) {
      lo[k] = std::min(lo[k], l.position[k]);
      hi[k] = std::max(hi[k], l.position[k]);
    }
  }
  std::uint32_t cellsTotal = 1;
  for (int k = 0; k < 3; ++k) {
    grid.origin[k] = lo[k];
    grid.dim[k] = std::clamp<std::uint32_t>(static_cast<std::uint32_t>(std::floor((hi[k] - lo[k]) / cell)) + 1u, 1u, kMaxGridDim);
    cellsTotal *= grid.dim[k];
  }
  const auto indexOf = [&](const RtBakeLamp& l) {
    std::uint32_t c[3];
    for (int k = 0; k < 3; ++k) c[k] = static_cast<std::uint32_t>(std::clamp<std::int64_t>(cellOf(l.position[k], grid.origin[k], cell), 0, static_cast<std::int64_t>(grid.dim[k]) - 1));
    return c[0] + grid.dim[0] * (c[1] + grid.dim[1] * c[2]);
  };
  // (a course wider than kMaxGridDim cells would put far lamps in the edge cell, which the 27-cell search would miss: a contract of the data)
  for (int k = 0; k < 3; ++k) {
    if (static_cast<std::uint32_t>(std::floor((hi[k] - lo[k]) / cell)) + 1u > kMaxGridDim) core::contractViolation("the street lamps span more cells than the lamp grid holds");
  }
  grid.cellStart.assign(cellsTotal + 1, 0);
  for (const RtBakeLamp& l : lamps) ++grid.cellStart[indexOf(l) + 1];
  for (std::uint32_t c = 0; c < cellsTotal; ++c) grid.cellStart[c + 1] += grid.cellStart[c];
  grid.lampOfCell.resize(lamps.size());
  std::vector<std::uint32_t> fill(grid.cellStart.begin(), grid.cellStart.end() - 1);
  for (std::uint32_t i = 0; i < lamps.size(); ++i) grid.lampOfCell[fill[indexOf(lamps[i])]++] = i;
  return grid;
}

void lampsAround(const RtLampGrid& grid, const float point[3], std::vector<std::uint32_t>& out) {
  if (grid.lamps.empty()) return;
  std::int64_t centre[3];
  for (int k = 0; k < 3; ++k) centre[k] = cellOf(point[k], grid.origin[k], grid.cell);
  for (std::int64_t z = centre[2] - 1; z <= centre[2] + 1; ++z) {
    if (z < 0 || z >= grid.dim[2]) continue;
    for (std::int64_t y = centre[1] - 1; y <= centre[1] + 1; ++y) {
      if (y < 0 || y >= grid.dim[1]) continue;
      for (std::int64_t x = centre[0] - 1; x <= centre[0] + 1; ++x) {
        if (x < 0 || x >= grid.dim[0]) continue;
        const auto c = static_cast<std::size_t>(x + grid.dim[0] * (y + grid.dim[1] * z));
        for (std::uint32_t e = grid.cellStart[c]; e < grid.cellStart[c + 1]; ++e) out.push_back(grid.lampOfCell[e]);
      }
    }
  }
}

std::vector<RtBakeLamp> collectStreetLamps(const Scene& scene, std::size_t* raw) {
  std::vector<RtBakeLamp> out;
  std::unordered_set<LampKey, LampKeyHash> seen;
  std::size_t count = 0;
  for (const SceneBlockLamps& block : scene.courseLamps) {
    for (const SceneLamp& lamp : block.lamps) {
      ++count;
      LampKey key{};
      std::memcpy(key.bits, lamp.position, sizeof lamp.position);
      key.bits[3] = lamp.colour[0] | (std::uint32_t{lamp.colour[1]} << 8) | (std::uint32_t{lamp.colour[2]} << 16) | (std::uint32_t{lamp.colour[3]} << 24);
      if (!seen.insert(key).second) continue;
      RtBakeLamp l;
      const float rgb[3] = {static_cast<float>(lamp.colour[0]) * kByteToUnit, static_cast<float>(lamp.colour[1]) * kByteToUnit, static_cast<float>(lamp.colour[2]) * kByteToUnit};
      const float luminance = 0.2126f * rgb[0] + 0.7152f * rgb[1] + 0.0722f * rgb[2];   // (the colour moves towards the grey of the same luminance: the lamp keeps its warmth and its brightness)
      for (int k = 0; k < 3; ++k) {
        l.position[k] = lamp.position[k];
        l.colour[k] = (rgb[k] + (luminance - rgb[k]) * kRtLampDesaturation) * kRtLampStrength;
      }
      out.push_back(l);
    }
  }
  if (raw != nullptr) *raw = count;
  return out;
}

RtEmitterSet collectStripEmitters(const Scene& scene) {
  std::vector<RtBakeLamp> centroids;
  RtEmitterSet set;
  for (const SceneBlockLamps& block : scene.courseLamps) {
    for (const SceneBlinkStrips& strips : block.strips) {
      const auto material = static_cast<std::size_t>(strips.material);
      std::array<float, 3> colour = {1.0f, 1.0f, 1.0f};
      if (material < scene.materials.size() && scene.materials[material].texture != kNoTexture && static_cast<std::size_t>(scene.materials[material].texture) < scene.textures.size()) {
        colour = meanColourOf(scene.textures[static_cast<std::size_t>(scene.materials[material].texture)]);
      }
      for (std::size_t i = 0; i + 2 < strips.indices.size(); i += 3) {
        const std::uint32_t i0 = strips.indices[i], i1 = strips.indices[i + 1], i2 = strips.indices[i + 2];
        if (i0 >= strips.vertices.size() || i1 >= strips.vertices.size() || i2 >= strips.vertices.size()) continue;
        const SceneVertex* corner[3] = {&strips.vertices[i0], &strips.vertices[i1], &strips.vertices[i2]};
        RtBakeLamp centre;
        for (int k = 0; k < 3; ++k) {
          centre.position[k] = (corner[0]->position[k] + corner[1]->position[k] + corner[2]->position[k]) / 3.0f;
          centre.colour[k] = colour[static_cast<std::size_t>(k)] * kRtEmitterStrength;
        }
        centroids.push_back(centre);
        for (const SceneVertex* c : corner) {
          set.triangles.push_back(c->position[0]);
          set.triangles.push_back(c->position[1]);
          set.triangles.push_back(c->position[2]);
          set.triangles.push_back(0.0f);
        }
        // (the fourth float4 of the emitter is its colour: the three corners above are three float4)
        set.triangles.push_back(centre.colour[0]);
        set.triangles.push_back(centre.colour[1]);
        set.triangles.push_back(centre.colour[2]);
        set.triangles.push_back(0.0f);
      }
    }
  }
  // The grid orders the emitters by cell: the triangles follow the same order, so that `lampOfCell` indexes them directly.
  set.grid = buildLampGrid(centroids, kRtEmitterRange);
  std::vector<float> ordered(set.triangles.size());
  for (std::size_t slot = 0; slot < set.grid.lampOfCell.size(); ++slot) {
    const std::size_t from = std::size_t{set.grid.lampOfCell[slot]} * 16;
    std::copy(set.triangles.begin() + static_cast<std::ptrdiff_t>(from), set.triangles.begin() + static_cast<std::ptrdiff_t>(from + 16), ordered.begin() + static_cast<std::ptrdiff_t>(slot * 16));
  }
  // (`lampOfCell[slot]` now names `slot` itself: the emitters are stored in cell order)
  std::vector<RtBakeLamp> inOrder(centroids.size());
  for (std::size_t slot = 0; slot < set.grid.lampOfCell.size(); ++slot) inOrder[slot] = centroids[set.grid.lampOfCell[slot]];
  set.grid = buildLampGrid(inOrder, kRtEmitterRange);
  set.triangles = std::move(ordered);
  return set;
}

bool rtLitMaterial(const Material& material) {
  return material.texture != kNoTexture && !material.billboard && material.state.shade.function != TextureFunction::Decal;
}

std::array<float, 3> meanColourOf(const SceneTexture& texture) {
  if (texture.storage != TextureStorage::Rgba8) throw std::logic_error("meanColourOf: a compressed texture (the scene is compressed after its lighting is planned)");
  if (texture.levels.empty()) return {0.5f, 0.5f, 0.5f};
  const SceneTextureLevel& level = texture.levels[0];
  if (level.width == 0 || level.height == 0 || level.texels.size() < std::size_t{level.width} * level.height) return {0.5f, 0.5f, 0.5f};
  const std::uint32_t stepX = std::max(level.width / 64u, 1u), stepY = std::max(level.height / 64u, 1u);
  double sum[3] = {}, weight = 0.0;
  for (std::uint32_t y = 0; y < level.height; y += stepY) {
    for (std::uint32_t x = 0; x < level.width; x += stepX) {
      const std::uint32_t t = level.texels[std::size_t{y} * level.width + x];
      const double a = static_cast<double>(t >> 24) / 255.0;
      sum[0] += a * static_cast<double>(t & 0xFFu);
      sum[1] += a * static_cast<double>((t >> 8) & 0xFFu);
      sum[2] += a * static_cast<double>((t >> 16) & 0xFFu);
      weight += a;
    }
  }
  if (!(weight > 0.0)) return {0.5f, 0.5f, 0.5f};
  return {static_cast<float>(sum[0] / weight / 255.0), static_cast<float>(sum[1] / weight / 255.0), static_cast<float>(sum[2] / weight / 255.0)};
}

std::array<float, 3> skyAverageOf(const Scene& scene, TextureId sky) {
  const auto index = static_cast<std::size_t>(sky);
  if (index >= scene.textures.size() || scene.textures[index].levels.empty()) return {0.5f, 0.5f, 0.5f};
  const SceneTexture& texture = scene.textures[index];
  if (texture.storage != TextureStorage::Rgba8) throw std::logic_error("skyAverageOf: a compressed texture (the scene is compressed after its lighting is planned)");
  const SceneTextureLevel& level = texture.levels[0];
  if (level.width == 0 || level.height == 0 || level.texels.size() < std::size_t{level.width} * level.height) return {0.5f, 0.5f, 0.5f};
  const std::uint32_t fullHeight = texture.crop.cropped() ? texture.crop.fullHeight : level.height;
  const std::uint32_t firstRow = texture.crop.cropped() ? texture.crop.y : 0;
  const std::uint32_t half = std::max(fullHeight / 2, 1u);
  double sum[3] = {};
  std::uint64_t n = 0;
  for (std::uint32_t row = 0; row < level.height; ++row) {
    if (firstRow + row >= half) break;
    for (std::uint32_t col = 0; col < level.width; ++col) {
      const std::uint32_t t = level.texels[std::size_t{row} * level.width + col];
      sum[0] += static_cast<double>(t & 0xFFu);
      sum[1] += static_cast<double>((t >> 8) & 0xFFu);
      sum[2] += static_cast<double>((t >> 16) & 0xFFu);
      ++n;
    }
  }
  if (n == 0) return {0.5f, 0.5f, 0.5f};   // (a cropped rectangle entirely in the lower half)
  return {static_cast<float>(sum[0] / static_cast<double>(n) / 255.0), static_cast<float>(sum[1] / static_cast<double>(n) / 255.0), static_cast<float>(sum[2] / static_cast<double>(n) / 255.0)};
}

namespace {

// The tunnel weight of every vertex of the course's meshes: the nearest course node's (a grid of the nodes, 3 x 3 x 3 cells around the vertex, within `kRtTunnelNodeReach`), the nodes' 0 and 1 box-averaged along the ring.
void addTunnelWeights(const Scene& scene, RtLightingBake& bake, const std::vector<RtTunnelNode>& nodes) {
  const std::size_t count = nodes.size();
  if (count == 0) return;
  std::vector<float> weight(count, 0.0f);
  bool any = false;
  for (std::size_t i = 0; i < count; ++i) any = any || nodes[i].tunnel;
  if (!any) return;
  const auto n = static_cast<std::int64_t>(count);
  const auto blur = static_cast<std::int64_t>(kRtTunnelBlurNodes);
  const auto wrap = [n](std::int64_t i) { return static_cast<std::size_t>(((i % n) + n) % n); };   // (the course is a ring)
  for (std::int64_t i = 0; i < n; ++i) {
    float sum = 0.0f;
    for (std::int64_t k = -blur; k <= blur; ++k) sum += nodes[wrap(i + k)].tunnel ? 1.0f : 0.0f;
    weight[static_cast<std::size_t>(i)] = sum / static_cast<float>(2 * blur + 1);
  }
  const float cell = kRtTunnelNodeReach;
  const auto key = [&](std::int64_t x, std::int64_t y, std::int64_t z) { return (static_cast<std::uint64_t>(x + 0x100000) << 42) ^ (static_cast<std::uint64_t>(y + 0x100000) << 21) ^ static_cast<std::uint64_t>(z + 0x100000); };
  const auto cellOfCoordinate = [&](float v) { return static_cast<std::int64_t>(std::floor(v / cell)); };
  std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> grid;
  for (std::size_t i = 0; i < count; ++i) grid[key(cellOfCoordinate(nodes[i].position[0]), cellOfCoordinate(nodes[i].position[1]), cellOfCoordinate(nodes[i].position[2]))].push_back(static_cast<std::uint32_t>(i));
  bake.tunnelOfMesh.resize(bake.meshes.size());
  for (std::size_t m = 0; m < bake.meshes.size(); ++m) {
    const SceneMesh& mesh = scene.meshes[static_cast<std::size_t>(bake.meshes[m])];
    std::vector<float>& out = bake.tunnelOfMesh[m];
    out.assign(mesh.vertices.size(), 0.0f);
    for (std::size_t v = 0; v < mesh.vertices.size(); ++v) {
      const float* p = mesh.vertices[v].position;
      const std::int64_t cx = cellOfCoordinate(p[0]), cy = cellOfCoordinate(p[1]), cz = cellOfCoordinate(p[2]);
      float best = kRtTunnelNodeReach * kRtTunnelNodeReach;
      std::uint32_t at = 0xFFFFFFFFu;
      for (std::int64_t dz = -1; dz <= 1; ++dz) {
        for (std::int64_t dy = -1; dy <= 1; ++dy) {
          for (std::int64_t dx = -1; dx <= 1; ++dx) {
            const auto found = grid.find(key(cx + dx, cy + dy, cz + dz));
            if (found == grid.end()) continue;
            for (const std::uint32_t n : found->second) {
              const float ex = nodes[n].position[0] - p[0], ey = nodes[n].position[1] - p[1], ez = nodes[n].position[2] - p[2];
              const float d2 = ex * ex + ey * ey + ez * ez;
              if (d2 < best || (d2 == best && n < at)) {
                best = d2;
                at = n;
              }
            }
          }
        }
      }
      if (at != 0xFFFFFFFFu) out[v] = weight[at];
    }
  }
}

}  // namespace

std::shared_ptr<const RtLightingBake> makeLightingBake(Scene& scene, const view::LightFacts* startLight, RtSceneState& state, const std::vector<MaterialClass>* textureClasses, const std::vector<RtTunnelNode>* tunnelNodes) {
  auto bake = std::make_shared<RtLightingBake>();
  bake->normals = addCourseNormals(scene, kRtCreaseCosine);
  // The sun: the game's light of the start line by the per-frame rule; none on a lit course (its light is the lamps').
  if (startLight != nullptr && !state.litCourse) {
    core::Vec4 colour;
    if (chooseRtSunOfLight(*startLight, bake->sun, &colour)) {
      state.gameSun = bake->sun;
      bake->sun = tiltedSun(bake->sun);   // (the look choice: not steeper than `kRtSunMaxElevationSin`)
      state.sun = bake->sun;     // (L3: the bake, the objects' light and the frames' shadow pass use one sun, the lowered one)
      bake->sunOn = true;
      const float sunLuminance = 0.2126f * colour.x + 0.7152f * colour.y + 0.0722f * colour.z;   // (the game's sun colour moves towards the grey of its luminance first: its evening courses' sun is orange)
      bake->sunColour[0] = (colour.x + (sunLuminance - colour.x) * kRtSunDesaturation) * kRtSunStrength * kRtSunWarmth[0];
      bake->sunColour[1] = (colour.y + (sunLuminance - colour.y) * kRtSunDesaturation) * kRtSunStrength * kRtSunWarmth[1];
      bake->sunColour[2] = (colour.z + (sunLuminance - colour.z) * kRtSunDesaturation) * kRtSunStrength * kRtSunWarmth[2];
      state.sunChosen = true;
      state.sunSeeded = true;
    }
  }
  const std::array<float, 3> sky = skyAverageOf(scene, scene.reflection.sky);
  const float skyGrey = (sky[0] + sky[1] + sky[2]) / 3.0f;
  for (int k = 0; k < 3; ++k) {
    const float saturated = std::max(skyGrey + (sky[static_cast<std::size_t>(k)] - skyGrey) * kRtSkySaturation, 0.0f);
    bake->skyColour[k] = std::max(saturated * kRtSkyAmbientStrength, kRtSkyAmbientFloor[k]);
  }
  bake->lamps = buildLampGrid(collectStreetLamps(scene, &bake->rawLamps), kRtLampGridCell);
  bake->emitters = collectStripEmitters(scene);
  // The albedo factor of each material by its texture's class (M0's signals), 0 where the course pipeline is not used.
  const std::vector<MaterialSignal> signals = classifyScene(scene);
  bake->albedoFactor.assign(scene.materials.size(), 0.0f);
  bake->bounceAlbedo.assign(scene.materials.size() * 4, 0.0f);
  std::vector<std::array<float, 3>> meanOfTexture(scene.textures.size());
  std::vector<bool> meanKnown(scene.textures.size(), false);
  for (std::size_t m = 0; m < scene.materials.size(); ++m) {
    const Material& material = scene.materials[m];
    const auto texture = static_cast<std::size_t>(material.texture);
    const bool textured = material.texture != kNoTexture && texture < scene.textures.size();
    const MaterialSignal s = textured && texture < signals.size() ? signals[texture] : MaterialSignal{};
    MaterialClass classOfTexture = s.settled() ? s.classId : MaterialClass::Mixed;
    if (textured && textureClasses != nullptr && texture < textureClasses->size()) classOfTexture = (*textureClasses)[texture];   // (the table has merged the signals and the labels)
    const float factor = rtAlbedoFactorOf(classOfTexture);
    if (rtLitMaterial(material)) bake->albedoFactor[m] = factor;
    std::array<float, 3> albedo = {kRtBounceUntexturedAlbedo, kRtBounceUntexturedAlbedo, kRtBounceUntexturedAlbedo};
    if (textured) {
      if (!meanKnown[texture]) {
        meanOfTexture[texture] = meanColourOf(scene.textures[texture]);
        meanKnown[texture] = true;
      }
      for (std::size_t k = 0; k < 3; ++k) albedo[k] = meanOfTexture[texture][k] * factor;
    }
    for (std::size_t k = 0; k < 3; ++k) bake->bounceAlbedo[m * 4 + k] = albedo[k];
  }
  for (const SceneBlockLamps& block : scene.courseLamps) {
    bake->glares += block.glares.size();
    for (const SceneBlinkStrips& strips : block.strips) {
      ++bake->stripBatches;
      bake->stripTriangles += strips.indices.size() / 3;
    }
  }
  std::vector<bool> seen(scene.meshes.size(), false);
  for (const std::array<MeshDraws, 2>& block : scene.courseBlocks) {
    for (const MeshDraws& pass : block) {
      const auto mesh = static_cast<std::size_t>(pass.mesh);
      if (mesh >= scene.meshes.size() || seen[mesh]) continue;
      seen[mesh] = true;
      bake->meshes.push_back(pass.mesh);
      bake->meshVertices.push_back(static_cast<std::uint32_t>(scene.meshes[mesh].vertices.size()));
    }
  }
  if (tunnelNodes != nullptr && bake->sunOn) addTunnelWeights(scene, *bake, *tunnelNodes);   // (a course with a sun: the tunnels' light is the game's)
  return bake;
}

}  // namespace kamata::render

#include "render/execute/gpu_scene.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>

#include "render/execute/execute_layout.h"
#include "render/frontend/character_geometry.h"
#include "rhi/error.h"

namespace kamata::render {

namespace {

// The shader's compare values are the enum's (execute_layout.h).
static_assert(static_cast<int>(Compare::Never) == PASS_COMPARE_NEVER && static_cast<int>(Compare::Always) == PASS_COMPARE_ALWAYS && static_cast<int>(Compare::Less) == PASS_COMPARE_LESS &&
              static_cast<int>(Compare::LessEqual) == PASS_COMPARE_LESS_EQUAL && static_cast<int>(Compare::Equal) == PASS_COMPARE_EQUAL && static_cast<int>(Compare::GreaterEqual) == PASS_COMPARE_GREATER_EQUAL &&
              static_cast<int>(Compare::Greater) == PASS_COMPARE_GREATER && static_cast<int>(Compare::NotEqual) == PASS_COMPARE_NOT_EQUAL);

// The material table's row, as scene.hlsl reads it.
struct MaterialGpu {
  std::uint32_t texture = 0;
  std::uint32_t flags = 0;
  std::uint32_t wrapU = 0, wrapV = 0;
  std::uint32_t regionU = 0, regionV = 0;
  std::uint32_t maxMip = 0;
  float lodBias = 0.0f;
  std::uint32_t passTest = 0;   // PASS_TEST_*
  std::uint32_t passShade = 0;  // PASS_*
  std::uint32_t cropOrigin = 0; // the texture's crop (`SceneTexture::crop`, docs/status/k8/memory.md P1): its corner, x | y << 16, in the whole texture's texels
  std::uint32_t fullSize = 0;   // the whole texture's width | height << 16; 0: the texture is whole
};
static_assert(sizeof(MaterialGpu) == kMaterialGpuBytes);
static_assert(offsetof(MaterialGpu, cropOrigin) == 40 && offsetof(MaterialGpu, fullSize) == 44);   // scene.hlsl's MaterialGpu

MaterialGpu toGpu(const Material& m, const SceneTextureCrop& crop) {
  MaterialGpu g;
  if (m.texture != kNoTexture) {
    g.texture = static_cast<std::uint32_t>(m.texture);
    g.flags |= MAT_TEXTURED;
  }
  if (m.fogged) g.flags |= MAT_FOGGED;
  if (m.lit) g.flags |= MAT_LIT;
  if (m.paintColour) g.flags |= MAT_PAINT;
  if (m.magnify == Filter::Linear) g.flags |= MAT_MAG_LINEAR;
  if (m.minify == Filter::Linear) g.flags |= MAT_MIN_LINEAR;
  if (m.mipmapped) g.flags |= MAT_MIPMAPPED;
  if (m.frontOnly) g.flags |= MAT_FRONT_ONLY;
  if (m.billboard) g.flags |= MAT_BILLBOARD;
  if (m.aniso) g.flags |= MAT_ANISO;
  g.wrapU = static_cast<std::uint32_t>(m.wrapU);
  g.wrapV = static_cast<std::uint32_t>(m.wrapV);
  g.regionU = m.regionMinU | (std::uint32_t{m.regionMaxU} << 16);
  g.regionV = m.regionMinV | (std::uint32_t{m.regionMaxV} << 16);
  g.maxMip = m.maxMipLevel;
  g.lodBias = m.lodBias;
  const OutputState& output = m.state.output;
  const ShadeState& shade = m.state.shade;
  if (output.alphaTest.enabled) g.passTest = PASS_TEST_ENABLED | (static_cast<std::uint32_t>(output.alphaTest.compare) << PASS_TEST_COMPARE_SHIFT) | (std::uint32_t{output.alphaTest.reference} << PASS_TEST_REF_SHIFT);
  const bool fixedFactor = output.blend.enabled && output.blend.factor == BlendFactor::Fixed && output.blend.b == BlendTerm::Zero;   // (the lerp by a constant is the pipeline's blend factor)
  if (output.blend.enabled) g.flags |= MAT_BLENDED;
  if (shade.function == TextureFunction::Decal) g.passShade |= PASS_DECAL;
  if (shade.textureAlpha) g.passShade |= PASS_TEXTURE_ALPHA;
  if (shade.vertexColour == VertexColourUnit::Over255) g.passShade |= PASS_COLOUR_OVER_255;
  if (fixedFactor) g.passShade |= PASS_FACTOR_FIXED | (std::uint32_t{output.blend.fixed} << PASS_FIXED_SHIFT);
  if (m.texture != kNoTexture && crop.cropped()) {
    g.cropOrigin = crop.x | (crop.y << 16);
    g.fullSize = crop.fullWidth | (crop.fullHeight << 16);
  }
  return g;
}

[[noreturn]] void refuse(const std::string& what) { rhi::fail(rhi::kLimitExceeded, what.c_str(), __FILE__, __LINE__); }

// The scene's meshes joined into one vertex list and one index list, and where each begins.
struct Geometry {
  std::vector<SceneVertex> vertices;
  std::vector<std::uint32_t> indices;
  std::vector<MeshPlacement> placements;
};

Geometry joinMeshes(const Scene& scene) {
  Geometry g;
  for (const SceneMesh& mesh : scene.meshes) {
    g.placements.push_back({static_cast<std::int32_t>(g.vertices.size()), static_cast<std::uint32_t>(g.indices.size()), static_cast<std::uint32_t>(mesh.indices.size())});
    g.vertices.insert(g.vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
    g.indices.insert(g.indices.end(), mesh.indices.begin(), mesh.indices.end());
  }
  return g;
}

std::vector<MaterialGpu> materialRows(const Scene& scene) {
  std::vector<MaterialGpu> rows;
  for (std::size_t i = 0; i < scene.materials.size(); ++i) {
    const Material& m = scene.materials[i];
    if (m.texture != kNoTexture && static_cast<std::size_t>(m.texture) >= scene.textures.size()) {
      refuse("material " + std::to_string(i) + " names texture " + std::to_string(static_cast<std::uint32_t>(m.texture)) + ", and the scene has " + std::to_string(scene.textures.size()));
    }
    const SceneTextureCrop crop = m.texture != kNoTexture ? scene.textures[static_cast<std::size_t>(m.texture)].crop : SceneTextureCrop{};
    if (crop.cropped() && (crop.x > 0xFFFFu || crop.y > 0xFFFFu || crop.fullWidth > 0xFFFFu || crop.fullHeight > 0xFFFFu)) {   // the row holds each in 16 bits
      refuse("material " + std::to_string(i) + "'s texture is cut at " + std::to_string(crop.x) + ", " + std::to_string(crop.y) + " of " + std::to_string(crop.fullWidth) + " x " + std::to_string(crop.fullHeight) +
             ": past the row's 16 bits");
    }
    rows.push_back(toGpu(m, crop));
  }
  return rows;
}

std::shared_ptr<rhi::Buffer> stage(rhi::Device& device, const void* data, std::uint64_t bytes) {
  rhi::BufferDesc d;
  d.bytes = std::max<std::uint64_t>(bytes, 16);
  d.mem = rhi::Memory::Upload;
  return device.createBuffer(d, data, bytes);
}

std::shared_ptr<rhi::Buffer> gpuBuffer(rhi::Device& device, std::uint64_t bytes, std::uint32_t usage, std::uint32_t stride, const char* name) {
  rhi::BufferDesc d;
  d.bytes = std::max<std::uint64_t>(bytes, 16);
  d.mem = rhi::Memory::Gpu;
  d.usage = usage;
  d.stride = stride;
  d.name = name;
  return device.createBuffer(d);
}

constexpr std::size_t kTexturesCursor = 4;          // `StagedUpload::Impl::cursor` past the three buffers and the opaque alpha texel
constexpr std::uint64_t kOpaqueAlphaRoom = 4096;    // the opaque alpha texel's room in the ring (a placement's alignment at most is 512 on Direct3D 12; a row's pitch 256)

// The format of a texture's colour: RGBA8, or BC7 for a compressed texture (whose alpha is an R8 plane beside it, execute_layout.h SCENE_TEXTURE_ALPHA).
rhi::Format colourFormat(const SceneTexture& texture) { return texture.storage == TextureStorage::Bc7 ? rhi::Format::BC7 : rhi::Format::RGBA8Unorm; }

// The pieces a texture's copies are made of: its colour's levels, then (a compressed texture) its alpha plane's levels.
std::size_t piecesOf(const SceneTexture& texture) { return texture.levels.size() * (texture.storage == TextureStorage::Bc7 ? 2 : 1); }

// Each texture's levels checked as the halving chain of the first, each holding what its storage needs, and the bytes the copies move (each piece's layout at offset 0: the ring places it at its own offset when it is
// copied). A compressed texture needs a device that samples BC7.
struct TexturePlan {
  std::vector<std::size_t> pieces;   // by texture
  std::uint64_t bytes = 0;           // all pieces, each at the placement alignment
  std::uint64_t largestPiece = 0;
};

TexturePlan planTextures(rhi::Device& device, const Scene& scene) {
  TexturePlan plan;
  std::vector<rhi::SubresourceLayout> chain;
  for (std::size_t t = 0; t < scene.textures.size(); ++t) {
    const SceneTexture& texture = scene.textures[t];
    if (texture.levels.empty()) refuse("texture " + std::to_string(t) + " has no levels");
    const std::uint32_t w = texture.levels[0].width, h = texture.levels[0].height;
    for (std::size_t l = 0; l < texture.levels.size(); ++l) {
      const SceneTextureLevel& level = texture.levels[l];
      if (level.width != std::max(1u, w >> l) || level.height != std::max(1u, h >> l) || !holdsLevel(texture.storage, level)) {
        refuse("texture " + std::to_string(t) + " level " + std::to_string(l) + " is not the halving chain of the first level");
      }
    }
    const bool compressed = texture.storage == TextureStorage::Bc7;
    if (compressed && (w % 4 != 0 || h % 4 != 0)) refuse("texture " + std::to_string(t) + " is compressed and its first level's sides are not multiples of 4");
    if (compressed && !device.supports(rhi::Format::BC7, rhi::FormatSample)) refuse("texture " + std::to_string(t) + " is compressed and the device does not sample BC7");
    const auto addChain = [&](rhi::Format format) {
      chain.resize(texture.levels.size());
      device.copyLayoutChain(format, w, h, static_cast<std::uint32_t>(texture.levels.size()), plan.bytes, chain.data());
      for (const rhi::SubresourceLayout& at : chain) plan.largestPiece = std::max(plan.largestPiece, at.bytes);
      plan.bytes = chain.back().offset + chain.back().bytes;
    };
    addChain(colourFormat(texture));
    if (compressed) addChain(rhi::Format::R8Unorm);
    plan.pieces.push_back(piecesOf(texture));
  }
  return plan;
}

// The bytes of row `y` of a piece of `level` (a row of texels, or of BC7 blocks), and their count.
std::span<const std::uint8_t> pieceRow(const SceneTextureLevel& level, rhi::Format format, std::uint32_t y) {
  switch (format) {
    case rhi::Format::BC7: {
      const std::size_t bytes = std::size_t{(level.width + 3) / 4} * 16;
      return {level.blocks.data() + bytes * y, bytes};
    }
    case rhi::Format::R8Unorm: return {level.alpha.data() + std::size_t{level.width} * y, level.width};
    default: return {reinterpret_cast<const std::uint8_t*>(level.texels.data() + std::size_t{level.width} * y), std::size_t{level.width} * 4};
  }
}
std::uint32_t pieceRows(const SceneTextureLevel& level, rhi::Format format) { return format == rhi::Format::BC7 ? (level.height + 3) / 4 : level.height; }

// The texture ring's room: regions in the order they were taken, each held until the GPU passes the fence of the list that copies from it (0: the list is not submitted yet).
struct RingRegion {
  std::uint64_t begin = 0, end = 0;
  std::uint64_t fence = 0;
};

}  // namespace

struct StagedUpload::Impl {
  explicit Impl(rhi::Device& d, const Scene& s) : device(d), scene(s) {}
  rhi::Device& device;
  const Scene& scene;   // its texels are read by each slice (`recordSlice`)
  std::shared_ptr<rhi::Buffer> vertexStage, indexStage, materialStage, textureRing;
  std::uint64_t vertexBytes = 0, indexBytes = 0, materialBytes = 0;
  TexturePlan plan;
  std::uint64_t ringBytes = 0;
  std::uint64_t head = 0;                    // where the next level goes in the ring
  std::vector<RingRegion> inFlight;          // oldest first
  std::size_t textureCount = 0;
  std::size_t cursor = 0;                    // the pieces before the textures done (0 to kTexturesCursor): the three buffers and the opaque alpha texel
  std::size_t texture = 0, level = 0;        // the next piece of the textures (`level`: the piece's number, a level of the colour, then of the alpha plane)

  // The piece `piece` of texture `t`: the level it copies, in which format, to which mip of which texture; the first and the last piece of that texture.
  struct Piece {
    const SceneTextureLevel* level = nullptr;
    rhi::Format format = rhi::Format::RGBA8Unorm;
    bool plane = false;
    std::uint32_t mip = 0;
    bool first = false, last = false;
  };
  Piece pieceAt(std::size_t t, std::size_t piece) const {
    const SceneTexture& texture = scene.textures[t];
    const std::size_t levels = texture.levels.size();
    Piece p;
    p.plane = piece >= levels;
    p.mip = static_cast<std::uint32_t>(p.plane ? piece - levels : piece);
    p.level = &texture.levels[p.mip];
    p.format = p.plane ? rhi::Format::R8Unorm : colourFormat(texture);
    p.first = p.mip == 0;
    p.last = p.mip + 1 == levels;
    return p;
  }

  // A piece that has no room in the ring even when the ring is empty: no wait for the GPU would ever make room for it, so the upload fails here, naming it, instead of
  // trying again every slice (a scene that never becomes whole, and the menus' car gate waiting on it with the screen black: issue #27).
  [[noreturn]] void refuseUnplaceable(const Piece& p) const {
    const rhi::SubresourceLayout at = device.copyLayout(p.format, p.level->width, p.level->height, 0);
    refuse("texture " + std::to_string(texture) + " level " + std::to_string(p.mip) + (p.plane ? " (its alpha plane)" : "") + ", " + std::to_string(p.level->width) + " x " + std::to_string(p.level->height) +
           ": its copy layout of " + std::to_string(at.bytes) + " bytes does not fit the upload ring of " + std::to_string(ringBytes) + " bytes");
  }

  // The room the GPU has finished with comes back; an empty ring starts again at 0.
  void reclaim() {
    const std::uint64_t completed = device.completed();
    std::size_t done = 0;
    while (done < inFlight.size() && inFlight[done].fence != 0 && inFlight[done].fence <= completed) ++done;
    inFlight.erase(inFlight.begin(), inFlight.begin() + static_cast<std::ptrdiff_t>(done));
    if (inFlight.empty()) head = 0;
  }
  // A place in the ring for a `width` x `height` level, or none when the ring has no room for it now: after `head` up to the oldest region (or the ring's end), else from 0 up to the oldest region.
  std::optional<rhi::SubresourceLayout> place(rhi::Format format, std::uint32_t width, std::uint32_t height) {
    const auto fits = [&](std::uint64_t from, std::uint64_t limit) -> std::optional<rhi::SubresourceLayout> {
      const rhi::SubresourceLayout at = device.copyLayout(format, width, height, from);
      if (at.offset + at.bytes <= limit) return at;
      return std::nullopt;
    };
    if (inFlight.empty()) return fits(0, ringBytes);
    const std::uint64_t tail = inFlight.front().begin;
    if (head > tail) {   // the used room is [tail, head): the free room is after head, then before tail
      if (auto at = fits(head, ringBytes)) return at;
      return fits(0, tail);
    }
    return head < tail ? fits(head, tail) : std::nullopt;   // wrapped: the free room is [head, tail); head == tail is full
  }
};

StagedUpload::StagedUpload(rhi::Device& device, const Scene& scene, std::uint64_t ringBytes, std::shared_ptr<rhi::Buffer> ring) : impl_(std::make_unique<Impl>(device, scene)) {
  const Geometry geometry = joinMeshes(scene);
  const std::vector<MaterialGpu> materials = materialRows(scene);
  gpu_.meshes = geometry.placements;
  gpu_.materialCount = static_cast<std::uint32_t>(materials.size());
  if (scene.cinematic.character.geometry != nullptr) gpu_.characterSlots = scene.cinematic.character.geometry->slotCount;

  Impl& m = *impl_;
  m.vertexBytes = geometry.vertices.size() * sizeof(SceneVertex);
  m.indexBytes = geometry.indices.size() * sizeof(std::uint32_t);
  m.materialBytes = materials.size() * sizeof(MaterialGpu);
  gpu_.vertices = gpuBuffer(device, m.vertexBytes, rhi::UseVertex, 0, "scene vertices");
  gpu_.indices = gpuBuffer(device, m.indexBytes, rhi::UseIndex, 0, "scene indices");
  gpu_.materials = gpuBuffer(device, m.materialBytes, rhi::UseShaderRead, kMaterialGpuBytes, "scene materials");
  m.vertexStage = stage(device, geometry.vertices.data(), m.vertexBytes);
  m.indexStage = stage(device, geometry.indices.data(), m.indexBytes);
  m.materialStage = stage(device, materials.data(), m.materialBytes);

  m.plan = planTextures(device, scene);
  // The ring: room for a few slices (a slice is about 8 MB), never more than the scene's texels, never less than two of its largest level (so that a level always fits once the ring is empty, with room for the next).
  m.ringBytes = std::min(m.plan.bytes + kOpaqueAlphaRoom, std::max(ringBytes, 2 * m.plan.largestPiece));
  if (ring != nullptr && ring->bytes() >= std::max<std::uint64_t>(m.ringBytes, 16)) {
    m.textureRing = std::move(ring);
    m.ringBytes = m.textureRing->bytes();
  } else {
    rhi::BufferDesc ringDesc;
    ringDesc.bytes = std::max<std::uint64_t>(m.ringBytes, 16);
    ringDesc.mem = rhi::Memory::Upload;
    m.textureRing = device.createBuffer(ringDesc);
  }
  for (const SceneTexture& texture : scene.textures) {
    rhi::TextureDesc d;
    d.fmt = colourFormat(texture);
    d.w = texture.levels[0].width;
    d.h = texture.levels[0].height;
    d.mips = static_cast<std::uint32_t>(texture.levels.size());
    gpu_.textures.push_back(device.createTexture(d));
    if (texture.storage == TextureStorage::Bc7) {
      d.fmt = rhi::Format::R8Unorm;
      gpu_.alphaPlanes.push_back(device.createTexture(d));
    } else {
      gpu_.alphaPlanes.push_back(nullptr);
    }
  }
  rhi::TextureDesc opaque;
  opaque.fmt = rhi::Format::R8Unorm;
  opaque.w = opaque.h = opaque.mips = 1;
  gpu_.opaqueAlpha = device.createTexture(opaque);
  m.textureCount = scene.textures.size();
}

StagedUpload::~StagedUpload() = default;

std::vector<std::shared_ptr<rhi::Object>> StagedUpload::staging() const { return {impl_->vertexStage, impl_->indexStage, impl_->materialStage, impl_->textureRing}; }
std::shared_ptr<rhi::Object> StagedUpload::takeRing() { return std::move(impl_->textureRing); }
std::vector<std::shared_ptr<rhi::Object>> StagedUpload::takeStaging() { return {std::move(impl_->vertexStage), std::move(impl_->indexStage), std::move(impl_->materialStage), std::move(impl_->textureRing)}; }

// The copies in order: the three buffers, the opaque alpha texel, then each texture's pieces (its colour's levels, then a compressed texture's alpha plane's). `cursor` counts the pieces
// before the textures; the textures advance by their own.
bool StagedUpload::recordSlice(rhi::CommandList& cl, std::uint64_t budget) {
  Impl& m = *impl_;
  std::uint64_t spent = 0;
  const auto copyBuffer = [&](rhi::Buffer& to, rhi::Buffer& from, std::uint64_t bytes, std::uint32_t usage) {
    cl.use(&to, rhi::UseCopyDst);
    if (bytes > 0) cl.copyBuffer(&to, 0, &from, 0, bytes);
    cl.use(&to, usage);
    spent += bytes;
  };
  // `rows` rows of `rowBytes(y)` bytes into free room of the ring, copied to mip `mip` of `texture`; false when the ring has no room now.
  const auto copyPiece = [&](rhi::Texture* texture, rhi::Format format, std::uint32_t width, std::uint32_t height, std::uint32_t mip, std::uint32_t rows, auto rowBytes) {
    const auto at = m.place(format, width, height);
    if (!at) return false;
    for (std::uint32_t y = 0; y < rows; ++y) {
      const std::span<const std::uint8_t> row = rowBytes(y);
      std::memcpy(m.textureRing->mapped() + at->offset + std::size_t{at->rowPitch} * y, row.data(), row.size());
    }
    m.inFlight.push_back({at->offset, at->offset + at->bytes, 0});
    m.head = at->offset + at->bytes;
    cl.copyBufferToTexture(texture, mip, m.textureRing.get(), *at);
    spent += at->bytes;
    return true;
  };
  m.reclaim();
  while (spent < budget || spent == 0) {
    if (m.cursor == 0) copyBuffer(*gpu_.vertices, *m.vertexStage, m.vertexBytes, rhi::UseVertex);
    else if (m.cursor == 1) copyBuffer(*gpu_.indices, *m.indexStage, m.indexBytes, rhi::UseIndex);
    else if (m.cursor == 2) copyBuffer(*gpu_.materials, *m.materialStage, m.materialBytes, rhi::UseShaderRead);
    else if (m.cursor == 3) {
      static constexpr std::uint8_t kOpaque = 255;
      cl.use(gpu_.opaqueAlpha.get(), rhi::UseCopyDst);
      if (!copyPiece(gpu_.opaqueAlpha.get(), rhi::Format::R8Unorm, 1, 1, 0, 1, [](std::uint32_t) { return std::span<const std::uint8_t>(&kOpaque, 1); })) {
        if (m.inFlight.empty()) refuse("the opaque alpha texel does not fit the upload ring of " + std::to_string(m.ringBytes) + " bytes");   // (as a texture's level below: no wait would make room)
        break;
      }
      cl.use(gpu_.opaqueAlpha.get(), rhi::UseShaderRead);
    } else {
      while (m.texture < m.textureCount && m.level >= m.plan.pieces[m.texture]) ++m.texture, m.level = 0;
      if (m.texture >= m.textureCount) return true;
      const Impl::Piece piece = m.pieceAt(m.texture, m.level);
      const SceneTextureLevel& level = *piece.level;
      if (!holdsLevel(m.scene.textures[m.texture].storage, level)) {   // the scene's texels were released before the upload read them
        refuse("texture " + std::to_string(m.texture) + " level " + std::to_string(piece.mip) + " has no texels to copy (released before its upload)");
      }
      rhi::Texture* const texture = piece.plane ? gpu_.alphaPlanes[m.texture].get() : gpu_.textures[m.texture].get();
      if (piece.first) cl.use(texture, rhi::UseCopyDst);
      if (!copyPiece(texture, piece.format, level.width, level.height, piece.mip, pieceRows(level, piece.format), [&](std::uint32_t y) { return pieceRow(level, piece.format, y); })) {
        if (m.inFlight.empty()) m.refuseUnplaceable(piece);   // the ring is empty and the level still has no room: no wait would ever give it (issue #27 stalled here, the screen black)
        break;   // no room until the GPU passes the lists before: the next slice goes on
      }
      if (piece.last) cl.use(texture, rhi::UseShaderRead);
      ++m.level;
      continue;   // textures advance by their own cursor
    }
    ++m.cursor;
  }
  return done();
}

void StagedUpload::submitted(std::uint64_t fence) {
  for (RingRegion& region : impl_->inFlight) {
    if (region.fence == 0) region.fence = fence;
  }
}

bool StagedUpload::canRecord() {
  Impl& m = *impl_;
  if (m.cursor < kTexturesCursor || done()) return true;
  m.reclaim();
  if (m.inFlight.empty()) return true;   // an empty ring: the next slice records, and refuses a piece that has no room even now (`refuseUnplaceable`) rather than waiting for room that never comes
  const Impl::Piece piece = m.pieceAt(m.texture, m.level);
  return m.place(piece.format, piece.level->width, piece.level->height).has_value();
}

bool StagedUpload::done() const {
  Impl& m = *impl_;
  while (m.cursor >= kTexturesCursor && m.texture < m.textureCount && m.level >= m.plan.pieces[m.texture]) ++m.texture, m.level = 0;
  return m.cursor >= kTexturesCursor && m.texture >= m.textureCount;
}

void StagedUpload::waitForRoom() {
  Impl& m = *impl_;
  for (const RingRegion& region : m.inFlight) {
    if (region.fence != 0) {
      m.device.wait(region.fence);
      break;
    }
  }
  m.reclaim();
}

void StagedUpload::retireDestinations(rhi::Device& device, std::uint64_t fence) {
  for (const std::shared_ptr<rhi::Object>& object : std::initializer_list<std::shared_ptr<rhi::Object>>{gpu_.vertices, gpu_.indices, gpu_.materials}) {
    if (object) device.retire(object, fence);
  }
  for (const auto& texture : gpu_.textures) device.retire(texture, fence);
  for (const auto& plane : gpu_.alphaPlanes) {
    if (plane) device.retire(plane, fence);
  }
  if (gpu_.opaqueAlpha) device.retire(gpu_.opaqueAlpha, fence);
  gpu_ = {};
}

std::uint64_t StagedUpload::bytes() const { return impl_->vertexBytes + impl_->indexBytes + impl_->materialBytes + impl_->plan.bytes; }

GpuScene uploadScene(rhi::Device& device, const Scene& scene) {
  StagedUpload upload(device, scene);
  std::uint64_t fence = 0;
  for (;;) {
    rhi::CommandList* cl = device.begin();
    const bool done = upload.recordSlice(*cl, ~std::uint64_t{0});   // as much as the ring has room for
    fence = device.submit(cl);
    upload.submitted(fence);
    if (done) break;
    upload.waitForRoom();
  }
  device.wait(fence);
  return upload.take();
}

}  // namespace kamata::render

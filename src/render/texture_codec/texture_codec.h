#pragma once
// The scene textures' compressed form (memory audit 2026-12-10, plan `bc7-plan-2026-12-10.md`; docs/status/k8/memory.md): each texture's colour as BC7 and its alpha kept exactly in a plane
// of one byte a texel (`TextureStorage::Bc7`, scene.h): half of RGBA8. The colour is lossy (BC7, encoded with the alpha at 255 so that every bit goes to the colour, and so that the
// blocks decode to an alpha of exactly 1); the alpha is not, because the game's passes test and blend on it: a lossy alpha flips texels across the alpha test (the spike's facades).
// Every compressed texture has its plane, a texture whose alpha never changes too (a few MB a race), so that a draw reads every texture the same way.
// Pure: no file, no device. The GPU encoder and the upload are the executor's.
#include <cstdint>
#include <span>
#include <vector>

#include "render/frontend/scene.h"

namespace kamata::render {

struct TextureCodecOptions {
  unsigned quality = 2;   // bc7enc's uber level, 0 to 4 (higher is slower and a little better; the spike: 2 gives 45.4 dB of RGB PSNR over a race's textures)
};

// Whether `texture` can be compressed: RGBA8, every level holding its texels, the levels halving, and the first level's sides multiples of 4 (Direct3D 12 refuses a block-compressed
// texture whose first level is not). A texture that cannot stays RGBA8.
bool compressible(const SceneTexture& texture);

// `texture` compressed (`TextureStorage::Bc7`; the crop carried). Call only for a `compressible` texture (else `std::invalid_argument`). Thread-safe: textures may be compressed on several threads.
// The same texels give the same bytes in one build. Builds by other compilers may differ in the colour's last bits (the encoder is floating point and not under the simulation's float
// rules). The alpha is the texels' own in every build.
SceneTexture compressTexture(const SceneTexture& texture, const TextureCodecOptions& options = {});

// Whether `texture` is a well-formed compressed texture: `TextureStorage::Bc7`, levels that halve from a first level of sides multiples of 4, each holding its blocks and its plane
// (what a test checks an encode against).
bool wellFormed(const SceneTexture& texture);

// `texture` compressed with colour blocks another encoder made (`TextureEncoder`, one run of blocks a level, opaque as `blocksOpaque` says) and its alpha plane taken from the texels, as
// `compressTexture` takes it. Refuses a texture that is not `compressible` or blocks of the wrong size with `std::invalid_argument`.
SceneTexture compressedFrom(const SceneTexture& texture, std::vector<std::vector<std::uint8_t>> colour);

// Encodes the colour of RGBA8 levels as BC7 blocks whose alpha decodes to exactly 255 (16 bytes a block, rows of blocks packed): a second encoder beside `compressTexture`'s, on another processor
// (render/execute/texture_encode_device.h: the GPU). Its blocks may differ from `compressTexture`'s (a load uses one or the other).
class TextureEncoder {
 public:
  virtual ~TextureEncoder() = default;
  // The blocks of each of `levels`. May be called from several threads (each call is whole). Throws (any `std::exception`) when it cannot: the caller encodes on the processor instead.
  virtual std::vector<std::vector<std::uint8_t>> encodeColour(std::span<const SceneTextureLevel* const> levels) = 0;
  // A load's encoding is over (`compressSceneTextures`, after its last call): what the encoder holds for it may go (the GPU encoder's device and its video memory, made again by the next call).
  virtual void loadDone() = 0;
  // The blocks the encoder takes in one level at most (a texture with a larger level is encoded on the processor).
  virtual std::uint64_t maxLevelBlocks() const = 0;
};

// Whether every block of `blocks` (16 bytes each) is valid BC7 and decodes to an alpha of exactly 255 at every texel: what a block of the colour must be, since the draw multiplies it by the plane. A check for tests (texture_compression_gpu_test.cpp); here because this library is the one that holds the decoder.
bool blocksOpaque(std::span<const std::uint8_t> blocks);

// The RGBA8 texels a compressed texture holds (the colour decoded, the alpha put back): what a draw of it reads at a texel's centre. For the tests and the quality checks. Refuses a
// texture that is not `wellFormed` with `std::invalid_argument`.
SceneTexture decompressTexture(const SceneTexture& texture);

// The bytes `texture`'s levels hold (texels, or blocks and planes).
std::uint64_t textureBytes(const SceneTexture& texture);

}  // namespace kamata::render

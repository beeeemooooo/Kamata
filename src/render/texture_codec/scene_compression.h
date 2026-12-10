#pragma once
// A scene's textures compressed at its load (memory audit 2026-12-10, plan `bc7-plan-2026-12-10.md` part 3; texture_codec.h): every `compressible` texture replaced in place by its compressed form,
// encoded at every load (owner 2026-12-10: no disk cache; the GPU encodes a race's textures in about a second). The pass runs last in a scene's preparation, after every reader of the RGBA8 texels
// on the processor (the crops, the mip levels texture filtering and the reflections add, the RT lighting's averages): those refuse or skip a compressed texture. Pure: no file and no device here
// (the GPU encoder is the caller's, `TextureEncoder`).
#include <cstddef>
#include <cstdint>
#include <string>

#include "render/frontend/scene.h"
#include "render/texture_codec/texture_codec.h"

namespace kamata::render {

// What `compressSceneTextures` did, for the load's line.
struct SceneCompressionStats {
  std::size_t compressed = 0;       // textures held compressed now
  std::size_t kept = 0;             // textures left RGBA8 (not `compressible`: a first level whose sides are not multiples of 4, levels that do not halve, a placeholder without texels)
  std::size_t onEncoder = 0;        // of `compressed`, encoded by the `TextureEncoder` (the rest on the processor)
  std::string encoderFailure;       // what the encoder threw, when it did: its textures from then on were encoded on the processor
  std::uint64_t bytesBefore = 0;    // the scene's texture bytes before and after (`textureBytes`)
  std::uint64_t bytesAfter = 0;
};

// The texels one call of the encoder takes at most (the blocks of two chunks wait in memory beside the scene's RGBA8 until they replace it).
constexpr std::uint64_t kEncoderChunkBytes = std::uint64_t{64} << 20;

// Replaces every `compressible` texture of `scene` by its compressed form: by `encoder` when one is given (the GPU; in chunks of `chunkBytes` of texels, the next chunk encoding while this one's
// textures are made; `loadDone` at the end, however the pass ends), on the processor (`compressTexture`, on `workers` threads, at least 1) otherwise, for a texture with a level over the encoder's
// `maxLevelBlocks`, and once `encoder` has thrown. The result does not depend on `workers` or `chunkBytes` (a test's: small chunks).
SceneCompressionStats compressSceneTextures(Scene& scene, const TextureCodecOptions& options, unsigned workers, TextureEncoder* encoder, std::uint64_t chunkBytes = kEncoderChunkBytes);

}  // namespace kamata::render

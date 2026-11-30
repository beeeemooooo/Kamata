#pragma once
// The room of the ring of upload memory a staged scene's textures are copied through (`render::StagedUpload`, docs/status/k8/memory.md P5): a few slices of about 8 MB, never more than the scene's texels, never
// less than two of its largest level. Its own header so that `render::StagedScene`'s callers need not see the upload.
#include <cstdint>

namespace kamata::render {

inline constexpr std::uint64_t kTextureRingBytes = 128ull << 20;

}  // namespace kamata::render

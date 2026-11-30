#pragma once
// The names of the ray-tracing module's GPU scopes (CommandList::beginScope; read with Device::takeScopeTimes). The top-level build is the frame log's `tlas_build` column (render/pass_names.h).
#include "render/pass_names.h"

namespace kamata::render {

inline constexpr const char* kRtTlasScopeName = kTlasBuildPassName;   // the top-level structure's build, before the scene's pass
inline constexpr const char* kRtDebugScopeName = "rt-debug";          // the check picture's dispatch (no column)

}  // namespace kamata::render

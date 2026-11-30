#pragma once
// The post passes' common start: a pipeline description that draws the one triangle covering the picture (baked vertex shader, no vertex input, no depth, no
// culling, one colour target of RGBA8 unless the pass says otherwise). A pass sets its pixel shader's format and blend and makes the pipeline.
#include "rhi/gpu.h"

namespace kamata::render {

// `layout` must outlive the pipeline's creation (it is read while the pipeline is made).
rhi::GraphicsDesc fullscreenPipeline(const rhi::Layout& layout, const rhi::ShaderRef& pixelShader);

}  // namespace kamata::render

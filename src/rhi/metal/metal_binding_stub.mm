// rhi/metal/metal_binding_stub.mm -- the binding model of a build without Metal Shader Converter (rhi/CMakeLists.txt did not find libmetalirconverter): there is none, and the
// device refuses descriptor sets and pipelines with kUnsupportedAdapter, which GPU tests skip for. K13 phase 2, slice B1.
#include "rhi/metal/metal_binding.h"
#include "rhi/metal/metal_impl.h"

namespace kamata::rhi::metal {

// `make` returns null, so the device never calls the rest; they exist so the device's code links, and refuse all the same.
std::shared_ptr<BindingModel> BindingModel::make(id<MTLDevice>, uint32_t, std::shared_ptr<Residency>) { return nullptr; }
BindingModel::BindingModel(std::shared_ptr<Impl>) {}
BindingModel::~BindingModel() = default;
std::shared_ptr<DescriptorSet> BindingModel::createSet(uint32_t, const char *) { unsupported("createDescriptorSet (this build has no Metal Shader Converter)"); }
std::shared_ptr<Pipeline> BindingModel::computePipeline(const Layout &, const ShaderRef &) { unsupported("computePipeline (this build has no Metal Shader Converter)"); }
std::shared_ptr<const RootSignature> BindingModel::rootSignature(const Layout &) { unsupported("bindLayout (this build has no Metal Shader Converter)"); }
std::shared_ptr<Pipeline> BindingModel::graphicsPipeline(const GraphicsDesc &) { unsupported("graphicsPipeline (this build has no Metal Shader Converter)"); }
void BindingModel::draw(id<MTLRenderCommandEncoder>, uint32_t, uint32_t, uint32_t, uint32_t) {}
void BindingModel::drawIndexed(id<MTLRenderCommandEncoder>, uint32_t, id<MTLBuffer>, uint64_t, int32_t, uint32_t, uint32_t) {}
uint64_t BindingModel::heapAddress() const { return 0; }
uint64_t BindingModel::samplerTableAddress() const { return 0; }

} // namespace kamata::rhi::metal

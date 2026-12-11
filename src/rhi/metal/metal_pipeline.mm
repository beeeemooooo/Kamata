// rhi/metal/metal_pipeline.mm -- compute and graphics pipelines: DXIL turned into Metal code at pipeline creation by Metal Shader Converter (libmetalirconverter), with the root
// signature of the pipeline's Layout (K13 phase 2, slices B1 and B2; the owner's decision of 2026-12-07 is in docs/status/k13/phase1.md). Written fresh for Kamata; the Direct3D 12
// backend (d3d12_pipeline.cpp, d3d12_root_sig.cpp) is the reference for what each call means.
//
// Caching. The converted library of a shader is kept by content (a vertex shader, a pixel shader and a compute shader of one DXIL are three entries); a pipeline state is the caller's:
// gpu.h has callers keep their pipelines, the library is the slow part (the state of a converted shader takes a millisecond or two), so no state is cached by description.
#import <Metal/Metal.h>

#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>

#include "rhi/metal/metal_binding_impl.h"

namespace kamata::rhi::metal {

namespace {

// The converter's C objects, released on every path (fail() throws).
template <class T, void (*Destroy)(T *)>
struct Owned
{
    explicit Owned(T *p = nullptr) : ptr(p) {}
    ~Owned()
    {
        if (ptr)
            Destroy(ptr);
    }
    Owned(const Owned &) = delete;
    Owned &operator=(const Owned &) = delete;
    T *ptr;
};
using Compiler = Owned<IRCompiler, IRCompilerDestroy>;
using ConverterObject = Owned<IRObject, IRObjectDestroy>;
using Library = Owned<IRMetalLibBinary, IRMetalLibBinaryDestroy>;
using Reflection = Owned<IRShaderReflection, IRShaderReflectionDestroy>;

// The compute reflection copy, released on every path (a refusal after it would leak it).
struct ComputeInfo
{
    ComputeInfo() = default;
    ~ComputeInfo()
    {
        if (filled)
            IRShaderReflectionReleaseComputeInfo(&info);
    }
    ComputeInfo(const ComputeInfo &) = delete;
    ComputeInfo &operator=(const ComputeInfo &) = delete;
    IRVersionedCSInfo info{};
    bool filled = false;
};

// The vertex reflection copy, released on every path.
struct VertexInfo
{
    VertexInfo() = default;
    ~VertexInfo()
    {
        if (filled)
            IRShaderReflectionReleaseVertexInfo(&info);
    }
    VertexInfo(const VertexInfo &) = delete;
    VertexInfo &operator=(const VertexInfo &) = delete;
    IRVersionedVSInfo info{};
    bool filled = false;
};

// The cache key: the content of the DXIL, never where it is (a freed blob's address is reused by another shader), the size, and the bindings of the layout. A DXIL container
// ("DXBC") carries a 16-byte digest of its content; a container without one (all zero, or no container) is hashed whole, 64 bits of FNV-1a.
std::string cacheKey(const Layout &l, const ShaderRef &cs)
{
    const uint8_t *bytes = static_cast<const uint8_t *>(cs.bytecode);
    std::string key;
    bool digested = false;
    if (cs.bytes >= 20 && std::memcmp(bytes, "DXBC", 4) == 0)
    {
        static const uint8_t zero[16] = {};
        if (std::memcmp(bytes + 4, zero, sizeof zero) != 0)
        {
            key.push_back('D');
            key.append(reinterpret_cast<const char *>(bytes + 4), 16);
            digested = true;
        }
    }
    if (!digested)
    {
        uint64_t h = 14695981039346656037ull;
        for (size_t i = 0; i < cs.bytes; ++i)
            h = (h ^ bytes[i]) * 1099511628211ull;
        key.push_back('H');
        key.append(reinterpret_cast<const char *>(&h), sizeof h);
    }
    key.append(reinterpret_cast<const char *>(&cs.bytes), sizeof cs.bytes);
    key.push_back(char(cs.stage)); // the same DXIL converts differently as another stage's entry
    return key + layoutKey(l);
}

[[noreturn]] void refuse(const char *call, const ShaderRef &sh, const std::string &why)
{
    const std::string message = std::string(call) + " '" + (sh.name ? sh.name : "?") + "': " + why;
    fail(kLimitExceeded, message.c_str(), __FILE__, __LINE__);
}

[[noreturn]] void refuseDesc(const GraphicsDesc &d, const std::string &why)
{
    const std::string message = std::string("graphicsPipeline '") + (d.vs.name ? d.vs.name : "?") + "': " + why;
    fail(kLimitExceeded, message.c_str(), __FILE__, __LINE__);
}

// What the converter says: for a compilation error its payload is the message (a C string; checked with converter 4.0.3: "Unrecognized DXIL program header"), for the other
// codes only the code.
std::string converterMessage(IRError *error)
{
    if (!error)
        return "the converter refused the shader";
    const uint32_t code = IRErrorGetCode(error);
    char text[80];
    std::snprintf(text, sizeof text, "the converter refused the shader (error code %u)", code);
    const void *payload = IRErrorGetPayload(error);
    if (code == IRErrorCodeCompilationError && payload)
    {
        const char *s = static_cast<const char *>(payload);
        return std::string(text) + ": " + std::string(s, strnlen(s, 400));
    }
    return text;
}

// DXIL to a Metal library, through the converter (its compiler is not reentrant: one per call). Throws kLimitExceeded with the converter's or Metal's message.
CompiledShader compile(BindingModel::Impl &m, const char *call, const ShaderRef &sh, const RootSignature &root)
{
    const IRShaderStage stage = sh.stage == ShaderStage::Vertex ? IRShaderStageVertex : sh.stage == ShaderStage::Pixel ? IRShaderStageFragment : IRShaderStageCompute;
    Compiler compiler(IRCompilerCreate());
    IRCompilerSetGlobalRootSignature(compiler.ptr, root.get());
    // The flags are on for every pipeline, because a layout does not know which shader it will meet.
    // - NaN and Inf are kept: the shaders were written for Direct3D 12's IEEE rules, and character_skin and render_reciprocal_sweep_gpu compare their results bit for bit with the
    //   CPU's or Direct3D 12's (parity); the converter's 4.0 default assumes NaN and Inf away.
    // - Bounds checks: a read past a view (or of a null descriptor, whose view is a few KiB of zeros) gives 0 and a write past one is dropped, as on Direct3D 12 (S1 of the review).
    // - Position invariance: a vertex shader gives the same position, bit for bit, in every pipeline it is part of, whatever the pixel shader and the state beside it. The renderer draws one mesh in several steps with
    //   different pipelines and compares their depths for equality (the mark step of an item drawn whole first, `PlannedStep::markOnly`; render_execute_gpu draws one), as one vertex bytecode gives on Direct3D 12.
    IRCompilerSetCompatibilityFlags(compiler.ptr, IRCompatibilityFlags(IRCompatibilityFlagDisableNanInfOptimization | IRCompatibilityFlagBoundsCheck | IRCompatibilityFlagPositionInvariance));
    if (stage == IRShaderStageVertex)
        IRCompilerSetInputTopology(compiler.ptr, IRInputTopologyTriangle); // the RHI draws triangle lists only
    ConverterObject dxil(IRObjectCreateFromDXIL(static_cast<const uint8_t *>(sh.bytecode), sh.bytes, IRBytecodeOwnershipNone));
    IRError *error = nullptr;
    ConverterObject converted(IRCompilerAllocCompileAndLink(compiler.ptr, nullptr, dxil.ptr, &error));
    if (!converted.ptr)
    {
        const std::string why = converterMessage(error);
        if (error)
            IRErrorDestroy(error);
        refuse(call, sh, why);
    }
    Library lib(IRMetalLibBinaryCreate());
    Reflection reflection(IRShaderReflectionCreate());
    if (!IRObjectGetMetalLibBinary(converted.ptr, stage, lib.ptr) || !IRObjectGetReflection(converted.ptr, stage, reflection.ptr))
        refuse(call, sh, "the converter gave no library for the shader's stage (is the entry point of that stage?)");
    if (IRShaderReflectionNeedsFunctionConstants(reflection.ptr))
        refuse(call, sh, "the shader needs function constants (not on the RHI: nothing in it asks for one)");
    CompiledShader out;
    if (stage == IRShaderStageCompute)
    {
        ComputeInfo cinfo;
        cinfo.filled = IRShaderReflectionCopyComputeInfo(reflection.ptr, IRReflectionVersion_1_0, &cinfo.info);
        if (!cinfo.filled)
            refuse(call, sh, "the converter gave no compute reflection");
        const IRCSInfo_1_0 &c = cinfo.info.info_1_0;
        out.group = MTLSizeMake(c.tg_size[0], c.tg_size[1], c.tg_size[2]);
    }
    else if (stage == IRShaderStageVertex)
    {
        VertexInfo vinfo;
        vinfo.filled = IRShaderReflectionCopyVertexInfo(reflection.ptr, IRReflectionVersion_1_0, &vinfo.info);
        if (!vinfo.filled)
            refuse(call, sh, "the converter gave no vertex reflection");
        const IRVSInfo_1_0 &v = vinfo.info.info_1_0;
        for (size_t i = 0; i < v.num_vertex_inputs; ++i)
            out.inputs.push_back(ShaderInput{v.vertex_inputs[i].name ? v.vertex_inputs[i].name : "", v.vertex_inputs[i].attributeIndex});
    }
    NSError *nserror = nil;
    id<MTLLibrary> library = [m.device newLibraryWithData:IRMetalLibGetBytecodeData(lib.ptr) error:&nserror];
    const char *entry = IRShaderReflectionGetEntryPointFunctionName(reflection.ptr);
    if (library == nil || entry == nullptr)
        refuse(call, sh, std::string("Metal refused the converted library: ") + (nserror ? nserror.localizedDescription.UTF8String : "no entry point"));
    out.library = library;
    out.entry = entry;
    return out;
}

// The converted shader of `sh` under `root`: from the device's cache by content, else converted (outside the lock: the converter takes a while).
CompiledShader shaderOf(BindingModel::Impl &m, const char *call, const Layout &l, const ShaderRef &sh, const RootSignature &root)
{
    const std::string key = cacheKey(l, sh);
    {
        std::lock_guard<std::mutex> lock(m.cacheLock);
        auto it = m.shaders.find(key);
        if (it != m.shaders.end())
            return it->second;
    }
    CompiledShader made = compile(m, call, sh, root);
    std::lock_guard<std::mutex> lock(m.cacheLock);
    return m.shaders.emplace(key, std::move(made)).first->second; // another thread may have compiled it first: its library is the one kept
}

id<MTLFunction> functionOf(const char *call, const ShaderRef &sh, const CompiledShader &c)
{
    id<MTLFunction> f = [c.library newFunctionWithName:[NSString stringWithUTF8String:c.entry.c_str()]];
    if (f == nil)
        refuse(call, sh, "the converted library has no entry point");
    return f;
}

} // namespace

std::string layoutKey(const Layout &l)
{
    std::string key;
    key.push_back(char(l.graphics));
    key.push_back(char(l.paramCount));
    for (uint8_t p = 0; p < l.paramCount && p < kMaxParams; ++p)
    {
        const Param &q = l.params[p];
        key.push_back(char(q.kind)), key.push_back(char(q.reg)), key.push_back(char(q.words)), key.push_back(char(q.stages));
    }
    return key;
}

std::shared_ptr<const RootSignature> BindingModel::rootSignature(const Layout &l)
{
    const std::string key = layoutKey(l);
    {
        std::lock_guard<std::mutex> lock(impl_->cacheLock);
        auto it = impl_->roots.find(key);
        if (it != impl_->roots.end())
            return it->second;
    }
    auto made = std::make_shared<RootSignature>(l, impl_->anisotropy); // outside the lock: the converter takes a while
    std::lock_guard<std::mutex> lock(impl_->cacheLock);
    return impl_->roots.emplace(key, std::move(made)).first->second;
}

std::shared_ptr<Pipeline> BindingModel::computePipeline(const Layout &l, const ShaderRef &cs)
{
    @autoreleasepool {
        constexpr const char *call = "computePipeline";
        if (cs.stage != ShaderStage::Compute)
            refuse(call, cs, "the shader is not a compute shader");
        if (l.graphics)
            refuse(call, cs, "a compute pipeline needs a compute layout");
        if (!cs.bytecode || cs.bytes == 0)
            refuse(call, cs, "the shader has no bytecode");
        if (cs.bytes == 1) // the one-byte blob a build without DXC bakes (cmake/Shaders.cmake)
            unsupported("computePipeline (a placeholder blob: this build baked no DXIL)");
        std::shared_ptr<const RootSignature> root = rootSignature(l);
        const CompiledShader shader = shaderOf(*impl_, call, l, cs, *root);
        // The pipeline is the caller's: it is freed when the caller drops it (as on Direct3D 12); only the converted library is kept, which is the slow part.
        NSError *nserror = nil;
        id<MTLFunction> function = functionOf(call, cs, shader);
        id<MTLComputePipelineState> state = [impl_->device newComputePipelineStateWithFunction:function error:&nserror];
        if (state == nil)
            refuse(call, cs, std::string("Metal refused the compute state: ") + (nserror ? nserror.localizedDescription.UTF8String : "?"));
        const uint64_t threads = uint64_t(shader.group.width) * shader.group.height * shader.group.depth;
        if (threads == 0 || threads > state.maxTotalThreadsPerThreadgroup)
            refuse(call, cs, "the threadgroup the shader declares does not fit this GPU");
        return std::make_shared<PipelineImpl>(l, state, std::move(root), shader.group);
    }
}


// ---- graphics ---------------------------------------------------------------------------------------------------------------------------------

namespace {

MTLBlendFactor blendFactorOf(BlendFactor f)
{
    switch (f)
    {
    case BlendFactor::Zero: return MTLBlendFactorZero;
    case BlendFactor::One: return MTLBlendFactorOne;
    case BlendFactor::SrcColor: return MTLBlendFactorSourceColor;
    case BlendFactor::InvSrcColor: return MTLBlendFactorOneMinusSourceColor;
    case BlendFactor::DestColor: return MTLBlendFactorDestinationColor;
    case BlendFactor::InvDestColor: return MTLBlendFactorOneMinusDestinationColor;
    case BlendFactor::SrcAlpha: return MTLBlendFactorSourceAlpha;
    case BlendFactor::InvSrcAlpha: return MTLBlendFactorOneMinusSourceAlpha;
    case BlendFactor::DestAlpha: return MTLBlendFactorDestinationAlpha;
    case BlendFactor::InvDestAlpha: return MTLBlendFactorOneMinusDestinationAlpha;
    case BlendFactor::Constant: return MTLBlendFactorBlendColor; // setBlendFactor sets the same value on every channel
    case BlendFactor::InvConstant: return MTLBlendFactorOneMinusBlendColor;
    }
    return MTLBlendFactorZero;
}

MTLBlendOperation blendOpOf(BlendOp o)
{
    switch (o)
    {
    case BlendOp::Add: return MTLBlendOperationAdd;
    case BlendOp::Subtract: return MTLBlendOperationSubtract;
    case BlendOp::RevSubtract: return MTLBlendOperationReverseSubtract;
    }
    return MTLBlendOperationAdd;
}

MTLCompareFunction compareOf(Compare c)
{
    switch (c)
    {
    case Compare::Never: return MTLCompareFunctionNever;
    case Compare::Less: return MTLCompareFunctionLess;
    case Compare::Equal: return MTLCompareFunctionEqual;
    case Compare::LessEqual: return MTLCompareFunctionLessEqual;
    case Compare::Greater: return MTLCompareFunctionGreater;
    case Compare::NotEqual: return MTLCompareFunctionNotEqual;
    case Compare::GreaterEqual: return MTLCompareFunctionGreaterEqual;
    case Compare::Always: return MTLCompareFunctionAlways;
    }
    return MTLCompareFunctionAlways;
}

MTLStencilOperation stencilOpOf(StencilOp o)
{
    switch (o)
    {
    case StencilOp::Keep: return MTLStencilOperationKeep;
    case StencilOp::Zero: return MTLStencilOperationZero;
    case StencilOp::Replace: return MTLStencilOperationReplace;
    case StencilOp::IncrSat: return MTLStencilOperationIncrementClamp;
    case StencilOp::DecrSat: return MTLStencilOperationDecrementClamp;
    case StencilOp::Invert: return MTLStencilOperationInvert;
    }
    return MTLStencilOperationKeep;
}

// The RHI numbers the colour channels from red (bit 0); Metal from alpha (bit 0) to red (bit 3).
MTLColorWriteMask writeMaskOf(uint8_t m)
{
    return MTLColorWriteMask(((m & 1) ? MTLColorWriteMaskRed : 0) | ((m & 2) ? MTLColorWriteMaskGreen : 0) | ((m & 4) ? MTLColorWriteMaskBlue : 0) |
                             ((m & 8) ? MTLColorWriteMaskAlpha : 0));
}

MTLVertexFormat vertexFormatOf(VertexFormat f)
{
    switch (f)
    {
    case VertexFormat::Float1: return MTLVertexFormatFloat;
    case VertexFormat::Float2: return MTLVertexFormatFloat2;
    case VertexFormat::Float3: return MTLVertexFormatFloat3;
    case VertexFormat::Float4: return MTLVertexFormatFloat4;
    case VertexFormat::Unorm8x4: return MTLVertexFormatUChar4Normalized; // four bytes in memory order, as DXGI R8G8B8A8_UNORM
    }
    return MTLVertexFormatInvalid;
}

std::string semanticName(const VertexAttr &a)
{
    std::string s = a.semantic ? a.semantic : "";
    for (char &c : s)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return s + std::to_string(unsigned(a.semanticIndex));
}

// ---- graphicsPipeline's steps ------------------------------------------------------------------------------------------------------------------------------------

// The shaders and the description must be well-formed before anything is made.
void checkGraphicsDesc(const GraphicsDesc &d)
{
    constexpr const char *call = "graphicsPipeline";
    if (!d.layout)
        refuseDesc(d, "the description has no layout");
    if (!d.layout->graphics)
        refuseDesc(d, "a graphics pipeline needs a graphics layout");
    if (d.vs.stage != ShaderStage::Vertex || d.ps.stage != ShaderStage::Pixel)
        refuseDesc(d, "the shaders are not a vertex shader and a pixel shader");
    for (const ShaderRef *sh : {&d.vs, &d.ps})
    {
        if (!sh->bytecode || sh->bytes == 0)
            refuse(call, *sh, "the shader has no bytecode");
        if (sh->bytes == 1)
            unsupported("graphicsPipeline (a placeholder blob: this build baked no DXIL)");
    }
    if (d.depthFormat != Format::Unknown && !formatInfo(d.depthFormat).depth)
        refuseDesc(d, "the depth format is not a depth format");
    if (d.attrCount > 0 && !d.attrs)
        refuseDesc(d, "attrCount without attrs");
}

// Colour targets: formats until the first Unknown, each with its blend state.
void colorAttachments(const GraphicsDesc &d, MTLRenderPipelineDescriptor *rpd, GraphicsPipelineImpl::Fixed &fx)
{
    uint32_t colorCount = 0;
    while (colorCount < kMaxColorTargets && d.colorFormats[colorCount] != Format::Unknown)
        ++colorCount;
    for (uint32_t i = colorCount; i < kMaxColorTargets; ++i)
        if (d.colorFormats[i] != Format::Unknown)
            refuseDesc(d, "colour formats must be contiguous from target 0");
    for (uint32_t i = 0; i < colorCount; ++i)
    {
        const Format f = d.colorFormats[i];
        const FormatInfo fi = formatInfo(f);
        if (fi.blockBytes == 0 || fi.depth || fi.compressed)
            refuseDesc(d, "a colour format of a target is not a renderable colour format");
        MTLRenderPipelineColorAttachmentDescriptor *c = rpd.colorAttachments[i];
        const BlendDesc &b = d.blend[i];
        c.pixelFormat = pixelFormat(f);
        c.writeMask = writeMaskOf(b.writeMask);
        if (b.enable)
        {
            c.blendingEnabled = YES;
            c.rgbBlendOperation = blendOpOf(b.op);
            c.alphaBlendOperation = blendOpOf(b.opAlpha);
            c.sourceRGBBlendFactor = blendFactorOf(b.src);
            c.destinationRGBBlendFactor = blendFactorOf(b.dst);
            c.sourceAlphaBlendFactor = blendFactorOf(b.srcAlpha);
            c.destinationAlphaBlendFactor = blendFactorOf(b.dstAlpha);
        }
        fx.colors[i] = c.pixelFormat;
    }
    fx.colorCount = colorCount;
}

// The depth and stencil attachments' formats.
void depthAttachment(const GraphicsDesc &d, MTLRenderPipelineDescriptor *rpd, GraphicsPipelineImpl::Fixed &fx)
{
    fx.stencil = d.depthFormat == Format::D32S8;
    if (d.depthFormat == Format::Unknown)
        return;
    rpd.depthAttachmentPixelFormat = fx.depth = pixelFormat(d.depthFormat);
    if (fx.stencil)
        rpd.stencilAttachmentPixelFormat = MTLPixelFormatDepth32Float_Stencil8;
}

// The depth-stencil state (the encoder's own: it is not part of the render pipeline state), from the device's cache by the fields that matter: a game makes a handful of these for
// hundreds of pipelines.
id<MTLDepthStencilState> depthStencilState(BindingModel::Impl &m, const GraphicsDesc &d)
{
    const DepthStencilDesc &ds = d.depthStencil;
    const bool hasDepth = d.depthFormat != Format::Unknown;
    if (ds.stencil && d.depthFormat != Format::D32S8)
        refuseDesc(d, "the stencil test needs the depth format D32S8");
    const bool depthOn = ds.depthTest && hasDepth; // Direct3D 12: no depth buffer or no test, and nothing is written either
    const uint8_t key[] = {uint8_t(depthOn ? uint8_t(ds.depthFunc) : uint8_t(Compare::Always)), uint8_t(depthOn && ds.depthWrite), uint8_t(ds.stencil),
                           uint8_t(ds.stencil ? uint8_t(ds.stencilFunc) : 0), uint8_t(ds.stencil ? uint8_t(ds.stencilFail) : 0), uint8_t(ds.stencil ? uint8_t(ds.stencilDepthFail) : 0),
                           uint8_t(ds.stencil ? uint8_t(ds.stencilPass) : 0), uint8_t(ds.stencil ? ds.stencilReadMask : 0), uint8_t(ds.stencil ? ds.stencilWriteMask : 0)};
    const std::string k(reinterpret_cast<const char *>(key), sizeof key);
    {
        std::lock_guard<std::mutex> lock(m.cacheLock);
        auto it = m.depthStencils.find(k);
        if (it != m.depthStencils.end())
            return it->second;
    }
    MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
    dsd.depthCompareFunction = depthOn ? compareOf(ds.depthFunc) : MTLCompareFunctionAlways;
    dsd.depthWriteEnabled = depthOn && ds.depthWrite;
    if (ds.stencil)
    {
        MTLStencilDescriptor *sd = [[MTLStencilDescriptor alloc] init];
        sd.stencilCompareFunction = compareOf(ds.stencilFunc);
        sd.stencilFailureOperation = stencilOpOf(ds.stencilFail);
        sd.depthFailureOperation = stencilOpOf(ds.stencilDepthFail);
        sd.depthStencilPassOperation = stencilOpOf(ds.stencilPass);
        sd.readMask = ds.stencilReadMask;
        sd.writeMask = ds.stencilWriteMask;
        dsd.frontFaceStencil = sd; // front and back alike: the RHI has one stencil state
        dsd.backFaceStencil = sd;
    }
    id<MTLDepthStencilState> state = [m.device newDepthStencilStateWithDescriptor:dsd];
    if (state == nil)
        refuseDesc(d, "Metal refused the depth-stencil state");
    std::lock_guard<std::mutex> lock(m.cacheLock);
    return m.depthStencils.emplace(k, state).first->second; // another thread may have made it first: its state is the one kept
}

// Rasteriser state the encoder keeps. Direct3D 12 calls a triangle front-facing when it is clockwise on the render target (FrontCounterClockwise false); Metal's default
// winding is the same sense (checked by the cull cases of rhi_metal_graphics_gpu). Depth bias: see the note in metal_graphics.mm.
void rasterState(const GraphicsDesc &d, GraphicsPipelineImpl::Fixed &fx)
{
    const RasterDesc &r = d.raster;
    fx.cull = r.cull == CullMode::None ? MTLCullModeNone : r.cull == CullMode::Back ? MTLCullModeBack : MTLCullModeFront;
    fx.winding = r.frontCounterClockwise ? MTLWindingCounterClockwise : MTLWindingClockwise;
    fx.clip = r.depthClip ? MTLDepthClipModeClip : MTLDepthClipModeClamp;
    fx.depthBias = float(r.depthBias);
    fx.slopeScale = r.slopeScaledDepthBias;
}

// Vertex input uses Metal's own vertex fetch (the converter's default; manual, "Vertex attribute fetch"): a MTLVertexDescriptor whose attributes the converter numbers from
// kIRStageInAttributeStartIndex and whose buffers start at kIRVertexBufferBindPoint. The alternative, a separate stage-in function, is for shaders that need data conversions
// Metal's vertex formats lack; every format of the RHI (Float1..4, Unorm8x4) is one of Metal's, and a stage-in function would need the input layout at conversion time, which
// would make the converted library depend on the layout and break the cache by shader content. The strides are not in a GraphicsDesc (they come with setVertexBuffers), so the
// layouts have dynamic strides (MTLBufferLayoutStrideDynamic, bound with setVertexBuffer:offset:attributeStride:atIndex:).
MTLVertexDescriptor *vertexDescriptor(const GraphicsDesc &d, const CompiledShader &vs, GraphicsPipelineImpl::Fixed &fx)
{
    std::vector<bool> slotPerInstance(kMaxVertexSlots, false);
    std::vector<bool> slotSeen(kMaxVertexSlots, false);
    for (uint8_t i = 0; i < d.attrCount; ++i)
    {
        const VertexAttr &a = d.attrs[i];
        if (a.slot >= kMaxVertexSlots)
            refuseDesc(d, "a vertex attribute is in a slot past the 8 vertex buffers");
        if (slotSeen[a.slot] && slotPerInstance[a.slot] != a.perInstance)
            refuseDesc(d, "a vertex buffer slot is both per-vertex and per-instance");
        slotSeen[a.slot] = true, slotPerInstance[a.slot] = a.perInstance;
    }
    MTLVertexDescriptor *vd = [MTLVertexDescriptor vertexDescriptor];
    for (const ShaderInput &in : vs.inputs)
    {
        const VertexAttr *found = nullptr;
        for (uint8_t i = 0; i < d.attrCount && !found; ++i)
            if (semanticName(d.attrs[i]) == in.name)
                found = &d.attrs[i];
        if (!found)
            refuseDesc(d, "the vertex shader reads an input (" + in.name + ") that no attribute supplies");
        MTLVertexAttributeDescriptor *a = vd.attributes[kStageInAttributeStart + in.attribute];
        a.format = vertexFormatOf(found->format);
        a.offset = found->offset;
        a.bufferIndex = kVertexBufferIndex + found->slot;
        MTLVertexBufferLayoutDescriptor *lay = vd.layouts[kVertexBufferIndex + found->slot];
        lay.stride = MTLBufferLayoutStrideDynamic;
        lay.stepFunction = found->perInstance ? MTLVertexStepFunctionPerInstance : MTLVertexStepFunctionPerVertex;
        lay.stepRate = 1;
        fx.slots |= 1u << found->slot;
    }
    return vd;
}

} // namespace

std::shared_ptr<Pipeline> BindingModel::graphicsPipeline(const GraphicsDesc &d)
{
    @autoreleasepool {
        constexpr const char *call = "graphicsPipeline";
        checkGraphicsDesc(d);
        const Layout &l = *d.layout;
        GraphicsPipelineImpl::Fixed fx;
        MTLRenderPipelineDescriptor *rpd = [[MTLRenderPipelineDescriptor alloc] init];
        rpd.label = [NSString stringWithUTF8String:d.vs.name ? d.vs.name : "graphics"];
        rpd.inputPrimitiveTopology = MTLPrimitiveTopologyClassTriangle;
        colorAttachments(d, rpd, fx);
        depthAttachment(d, rpd, fx);
        fx.depthStencil = depthStencilState(*impl_, d);
        rasterState(d, fx);
        std::shared_ptr<const RootSignature> root = rootSignature(l);
        const CompiledShader vs = shaderOf(*impl_, call, l, d.vs, *root);
        const CompiledShader ps = shaderOf(*impl_, call, l, d.ps, *root);
        rpd.vertexDescriptor = vertexDescriptor(d, vs, fx);
        rpd.vertexFunction = functionOf(call, d.vs, vs);
        rpd.fragmentFunction = functionOf(call, d.ps, ps);
        NSError *nserror = nil;
        fx.state = [impl_->device newRenderPipelineStateWithDescriptor:rpd error:&nserror];
        if (fx.state == nil)
            refuseDesc(d, std::string("Metal refused the render pipeline state: ") + (nserror ? nserror.localizedDescription.UTF8String : "?"));
        return std::make_shared<GraphicsPipelineImpl>(l, fx, std::move(root));
    }
}

} // namespace kamata::rhi::metal

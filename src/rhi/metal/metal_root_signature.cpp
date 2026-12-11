// rhi/metal/metal_root_signature.cpp -- a Layout as Metal Shader Converter's root signature (see metal_root_signature.h). Written fresh for Kamata; the Direct3D 12
// backend's d3d12_layout.cpp is the reference for what is in it.
#include "rhi/metal/metal_root_signature.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <string>
#include <vector>

#include <metal_irconverter/metal_irconverter.h>

#include "rhi/error.h"
#include "rhi/heap_spaces.h"

namespace kamata::rhi::metal {

namespace {

[[noreturn]] void refuse(const Layout &l, const char *why)
{
    char message[200];
    std::snprintf(message, sizeof message, "root signature of layout '%s': %s", l.name, why);
    fail(kLimitExceeded, message, __FILE__, __LINE__);
}

// As Direct3D 12 has it (d3d12_layout.cpp): anything but exactly Vertex or exactly Pixel is visible to all.
IRShaderVisibility visibilityOf(uint8_t stages)
{
    return stages == StageVertex ? IRShaderVisibilityVertex : stages == StagePixel ? IRShaderVisibilityPixel : IRShaderVisibilityAll;
}

// The static samplers every layout has, from kStaticSamplerKinds (the order of the StaticSampler enumerators, rhi/layout.h): border transparent black, LOD 0 to infinity, no bias, never a comparison.
void fillStaticSamplers(IRStaticSamplerDescriptor (&out)[kStaticSamplerCount], uint32_t anisotropy)
{
    for (uint32_t k = 0; k < kStaticSamplerCount; ++k)
    {
        IRStaticSamplerDescriptor &s = out[k];
        s = IRStaticSamplerDescriptor{};
        const StaticSamplerKind &kind = kStaticSamplerKinds[k];
        s.Filter = kind.filter == SamplerFilter::Point ? IRFilterMinMagMipPoint : kind.filter == SamplerFilter::Linear ? IRFilterMinMagMipLinear : IRFilterAnisotropic;
        s.AddressU = s.AddressV = s.AddressW = kind.address == SamplerAddress::Clamp ? IRTextureAddressModeClamp : IRTextureAddressModeWrap;
        s.MaxAnisotropy = kind.filter == SamplerFilter::Anisotropic ? anisotropy : 1;   // the anisotropic filters' alone (as the Direct3D 12 layout and `samplerDescriptor`)
        s.ComparisonFunc = IRComparisonFunctionNever;
        s.BorderColor = IRStaticBorderColorTransparentBlack;
        s.MinLOD = 0.0f;
        s.MaxLOD = FLT_MAX;
        s.ShaderRegister = k;
        s.ShaderVisibility = IRShaderVisibilityAll;
    }
}

// One unbounded range per register space of rhi/heap_spaces.h (an SRV range at t0 of its space, a UAV range at u0), each starting at the first descriptor of the heap, so entry i
// of every one is heap entry i. Volatile, as Direct3D 12's version 1.0 root signatures are (descriptors and data: the entries change between dispatches). Bounds checks are not
// the root signature's: the converter adds them to every access when the pipeline is compiled with IRCompatibilityFlagBoundsCheck (metal_pipeline.mm).
std::vector<IRDescriptorRange1> heapRanges()
{
    std::vector<IRDescriptorRange1> ranges;
    auto add = [&ranges](IRDescriptorRangeType type, uint32_t space) {
        IRDescriptorRange1 r{};
        r.RangeType = type;
        r.NumDescriptors = UINT32_MAX;
        r.BaseShaderRegister = 0;
        r.RegisterSpace = space;
        r.Flags = IRDescriptorRangeFlags(IRDescriptorRangeFlagDescriptorsVolatile | IRDescriptorRangeFlagDataVolatile);
        r.OffsetInDescriptorsFromTableStart = 0;
        ranges.push_back(r);
    };
#define KAMATA_ADD_SRV_SPACE(Name) add(IRDescriptorRangeTypeSRV, KAMATA_HEAP_SPACE_##Name);
#define KAMATA_ADD_UAV_SPACE(Name) add(IRDescriptorRangeTypeUAV, KAMATA_HEAP_SPACE_##Name);
    KAMATA_HEAP_SRV_SPACES(KAMATA_ADD_SRV_SPACE)
    KAMATA_HEAP_UAV_SPACES(KAMATA_ADD_UAV_SPACE)
#undef KAMATA_ADD_SRV_SPACE
#undef KAMATA_ADD_UAV_SPACE
    return ranges;
}

std::string errorText(IRError *error)
{
    if (!error)
        return "no message";
    char code[40];
    std::snprintf(code, sizeof code, "converter error %u", IRErrorGetCode(error));
    return code;
}

} // namespace

RootSignature::RootSignature(const Layout &l, uint32_t anisotropy) : layout_(l)
{
    if (!valid(l))
        refuse(l, "the layout is not valid (too many parameters or root dwords, or a register used twice)");
    std::vector<IRDescriptorRange1> ranges = heapRanges();
    std::vector<IRRootParameter1> params(l.paramCount + 1u); // the layout's, then the heap table
    for (uint8_t p = 0; p < l.paramCount; ++p)
    {
        const Param &q = l.params[p];
        IRRootParameter1 &rp = params[p];
        rp = IRRootParameter1{};
        rp.ShaderVisibility = visibilityOf(q.stages);
        switch (q.kind)
        {
        case ParamKind::Constants:
            rp.ParameterType = IRRootParameterType32BitConstants;
            rp.Constants.ShaderRegister = q.reg;
            rp.Constants.RegisterSpace = 0;
            rp.Constants.Num32BitValues = q.words;
            break;
        case ParamKind::Buffer:
            rp.ParameterType = IRRootParameterTypeSRV;
            rp.Descriptor.ShaderRegister = q.reg;
            rp.Descriptor.Flags = IRRootDescriptorFlagDataVolatile; // as Direct3D 12's version 1.0 root descriptors (d3d12_layout.cpp serializes a 1.0 signature)
            break;
        case ParamKind::RwBuffer:
            rp.ParameterType = IRRootParameterTypeUAV;
            rp.Descriptor.ShaderRegister = q.reg;
            rp.Descriptor.Flags = IRRootDescriptorFlagDataVolatile;
            break;
        }
    }
    IRRootParameter1 &table = params[l.paramCount];
    table = IRRootParameter1{};
    table.ParameterType = IRRootParameterTypeDescriptorTable;
    table.DescriptorTable.NumDescriptorRanges = uint32_t(ranges.size());
    table.DescriptorTable.pDescriptorRanges = ranges.data();
    table.ShaderVisibility = IRShaderVisibilityAll;
    IRStaticSamplerDescriptor samplers[kStaticSamplerCount];
    fillStaticSamplers(samplers, anisotropy);

    IRVersionedRootSignatureDescriptor desc{};
    desc.version = IRRootSignatureVersion_1_1;
    desc.desc_1_1.NumParameters = uint32_t(params.size());
    desc.desc_1_1.pParameters = params.data();
    desc.desc_1_1.NumStaticSamplers = kStaticSamplerCount;
    desc.desc_1_1.pStaticSamplers = samplers;
    desc.desc_1_1.Flags = l.graphics ? IRRootSignatureFlagAllowInputAssemblerInputLayout : IRRootSignatureFlagNone;
    IRError *error = nullptr;
    root_ = IRRootSignatureCreateFromDescriptor(&desc, &error);
    if (!root_)
    {
        const std::string text = errorText(error);
        if (error)
            IRErrorDestroy(error);
        refuse(l, text.c_str());
    }

    // Where each parameter sits in the argument buffer is the converter's to say.
    std::vector<IRResourceLocation> found(IRRootSignatureGetResourceCount(root_));
    IRRootSignatureGetResourceLocations(root_, found.data());
    std::vector<bool> placed(l.paramCount, false);
    int tables = 0; // the converter lists the heap's table, then the static samplers' (checked with converter 4.0.3: the two tables carry no space or slot, both are reported as -1 and
                    // 8 bytes, so nothing in the reflection tells them apart; a converter update re-runs rhi_metal_compute_gpu, whose heap reads would fail if they swapped)
    for (const IRResourceLocation &loc : found)
    {
        arguments_.bytes = std::max<uint32_t>(arguments_.bytes, uint32_t(loc.topLevelOffset + loc.sizeBytes));
        if (loc.resourceType == IRResourceTypeTable)
        {
            (tables == 0 ? arguments_.heapTableOffset : arguments_.samplerTableOffset) = loc.topLevelOffset;
            ++tables;
            continue;
        }
        for (uint8_t p = 0; p < l.paramCount; ++p)
        {
            const Param &q = l.params[p];
            const IRResourceType want = q.kind == ParamKind::Constants ? IRResourceTypeConstant : q.kind == ParamKind::Buffer ? IRResourceTypeSRV : IRResourceTypeUAV;
            if (!placed[p] && loc.resourceType == want && loc.space == 0 && loc.slot == q.reg)
            {
                arguments_.paramOffset[p] = loc.topLevelOffset, placed[p] = true;
                break;
            }
        }
    }
    bool all = tables == 2;
    for (uint8_t p = 0; p < l.paramCount; ++p)
        all = all && placed[p];
    if (!all)
    {
        IRRootSignatureDestroy(root_);
        root_ = nullptr;
        refuse(l, "the converter did not place every parameter in the argument buffer");
    }
    arguments_.bytes = (arguments_.bytes + 7u) & ~7u;
}

RootSignature::~RootSignature()
{
    if (root_)
        IRRootSignatureDestroy(root_);
}

} // namespace kamata::rhi::metal

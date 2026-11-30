// The shader blobs of FSR 2.2.1's Direct3D 12 backend (K9 AA1). AMD's build makes this function with its own shader tool (the SDK's ffx_fsr2_shaders_dx12.cpp, not used here);
// Kamata serves the nine passes baked by DXC at build time (src/rhi/CMakeLists.txt) with the names and registers of what each binds (fsr2_bindings.inc, from
// scripts/gen_fsr2_bindings.py). One permutation is served whatever the backend asks for: it asks for wave64, FP16 and the Lanczos table by what the adapter can do, and a
// result that depends on the adapter would make every picture of it differ from the next adapter's; the served one is the portable path (FP32, no wave operations,
// the reference Lanczos), the one Fukami's FXC path compiled too. The only bit that selects another pass is the sharpening one of the accumulate pass.
#include <cstdint>
#include <vector>

#include "dx12/shaders/ffx_fsr2_shaders_dx12.h"
#include "g_fsr2_accumulate_cs.h"
#include "g_fsr2_accumulate_sharpen_cs.h"
#include "g_fsr2_autogen_reactive_cs.h"
#include "g_fsr2_compute_luminance_pyramid_cs.h"
#include "g_fsr2_depth_clip_cs.h"
#include "g_fsr2_lock_cs.h"
#include "g_fsr2_rcas_cs.h"
#include "g_fsr2_reconstruct_previous_depth_cs.h"
#include "g_fsr2_tcr_autogen_cs.h"

namespace {

struct Binding {
  const char* name;
  std::uint32_t reg;
};

struct PassBindings {
  FfxFsr2Pass pass;
  std::vector<Binding> srv, uav, cb;
};

// The blob of a pass and the arrays the backend reads (parallel names and registers), made once.
struct PassBlob {
  const unsigned char* code = nullptr;
  std::uint32_t size = 0;
  std::vector<const char*> names[3];   // SRV, UAV, CB
  std::vector<std::uint32_t> regs[3];
};

const std::vector<PassBlob>& blobs() {
  static const std::vector<PassBlob> all = [] {
    const std::vector<PassBindings> tables = {
#include "fsr2_bindings.inc"
    };
    const auto code = [](FfxFsr2Pass pass, const unsigned char*& data, std::uint32_t& size) {
      const auto use = [&](const unsigned char* d, std::size_t n) { data = d; size = static_cast<std::uint32_t>(n); };
      switch (pass) {
        case FFX_FSR2_PASS_DEPTH_CLIP: use(g_fsr2_depth_clip_cs, sizeof g_fsr2_depth_clip_cs); break;
        case FFX_FSR2_PASS_RECONSTRUCT_PREVIOUS_DEPTH: use(g_fsr2_reconstruct_previous_depth_cs, sizeof g_fsr2_reconstruct_previous_depth_cs); break;
        case FFX_FSR2_PASS_LOCK: use(g_fsr2_lock_cs, sizeof g_fsr2_lock_cs); break;
        case FFX_FSR2_PASS_ACCUMULATE: use(g_fsr2_accumulate_cs, sizeof g_fsr2_accumulate_cs); break;
        case FFX_FSR2_PASS_ACCUMULATE_SHARPEN: use(g_fsr2_accumulate_sharpen_cs, sizeof g_fsr2_accumulate_sharpen_cs); break;
        case FFX_FSR2_PASS_RCAS: use(g_fsr2_rcas_cs, sizeof g_fsr2_rcas_cs); break;
        case FFX_FSR2_PASS_COMPUTE_LUMINANCE_PYRAMID: use(g_fsr2_compute_luminance_pyramid_cs, sizeof g_fsr2_compute_luminance_pyramid_cs); break;
        case FFX_FSR2_PASS_GENERATE_REACTIVE: use(g_fsr2_autogen_reactive_cs, sizeof g_fsr2_autogen_reactive_cs); break;
        case FFX_FSR2_PASS_TCR_AUTOGENERATE: use(g_fsr2_tcr_autogen_cs, sizeof g_fsr2_tcr_autogen_cs); break;
        default: break;
      }
    };
    std::vector<PassBlob> out(FFX_FSR2_PASS_COUNT);
    for (const PassBindings& t : tables) {
      PassBlob& b = out[static_cast<std::size_t>(t.pass)];
      code(t.pass, b.code, b.size);
      const std::vector<Binding>* kinds[3] = {&t.srv, &t.uav, &t.cb};
      for (int k = 0; k < 3; ++k)
        for (const Binding& x : *kinds[k]) {
          b.names[k].push_back(x.name);
          b.regs[k].push_back(x.reg);
        }
    }
    return out;
  }();
  return all;
}

// The options that change what the shader computes (not the adapter's wave64, FP16 and Lanczos-table bits): what the baked shaders were compiled for (fsr2_defines.txt:
// LOW_RESOLUTION_MOTION_VECTORS=1, INVERTED_DEPTH=1, HDR_COLOR_INPUT=0, JITTERED_MOTION_VECTORS=0). The backend derives them from the context's flags; a context made with
// other flags would otherwise run shaders that do not match it, so it is refused (an empty blob: the context's creation fails and the caller falls back).
constexpr std::uint32_t kSemanticBits = FSR2_SHADER_PERMUTATION_HDR_COLOR_INPUT | FSR2_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS | FSR2_SHADER_PERMUTATION_JITTER_MOTION_VECTORS |
                                        FSR2_SHADER_PERMUTATION_DEPTH_INVERTED;
constexpr std::uint32_t kBakedSemantics = FSR2_SHADER_PERMUTATION_LOW_RES_MOTION_VECTORS | FSR2_SHADER_PERMUTATION_DEPTH_INVERTED;

}  // namespace

extern "C" Fsr2ShaderBlobDX12 fsr2GetPermutationBlobByIndexDX12(FfxFsr2Pass passId, std::uint32_t options) {
  Fsr2ShaderBlobDX12 out{};
  if ((options & kSemanticBits) != kBakedSemantics) return out;   // the context's flags are not the ones the shaders were baked for
  if (passId < 0 || passId >= FFX_FSR2_PASS_COUNT) return out;
  const PassBlob& b = blobs()[static_cast<std::size_t>(passId)];
  if (!b.code) return out;
  out.data = b.code;
  out.size = b.size;
  out.srvCount = static_cast<std::uint32_t>(b.names[0].size());
  out.uavCount = static_cast<std::uint32_t>(b.names[1].size());
  out.cbvCount = static_cast<std::uint32_t>(b.names[2].size());
  out.boundSRVResourceNames = const_cast<const char**>(b.names[0].data());
  out.boundSRVResources = b.regs[0].data();
  out.boundUAVResourceNames = const_cast<const char**>(b.names[1].data());
  out.boundUAVResources = b.regs[1].data();
  out.boundCBVResourceNames = const_cast<const char**>(b.names[2].data());
  out.boundCBVResources = b.regs[2].data();
  return out;
}

// The RHI's state bookkeeping on the CPU, with no device (register row D12): the Usage-to-state map, the transitions a use() plans for a buffer and for a
// texture of one mip, of a uniform chain and of a chain whose mips are in different states, and the barrier batch's one-transition-per-resource rule.
// It lives under src/rhi because it includes the backend's private headers, which nothing outside src/rhi may.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "rhi/d3d12/d3d12_scope_timer.h"
#include "rhi/d3d12/d3d12_state_tracker.h"
#include "rhi/d3d12/d3d12_states.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

namespace {

using namespace kamata::rhi;
using namespace kamata::rhi::d3d12;
using States = std::vector<D3D12_RESOURCE_STATES>;
using Plan = std::vector<Transition>;

constexpr D3D12_RESOURCE_STATES kCommon = D3D12_RESOURCE_STATE_COMMON;
constexpr D3D12_RESOURCE_STATES kTarget = D3D12_RESOURCE_STATE_RENDER_TARGET;
constexpr D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
constexpr D3D12_RESOURCE_STATES kCopySrc = D3D12_RESOURCE_STATE_COPY_SOURCE;

bool is(const Transition &t, UINT subresource, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to) {
  return t.subresource == subresource && t.from == from && t.to == to;
}

// A resource pointer that is only compared, never used.
ID3D12Resource *fake(std::uintptr_t id) { return reinterpret_cast<ID3D12Resource *>(id); }

// Timestamp ticks as nanoseconds: the two adapters' counters (1 GHz and 100 MHz), a difference of a few seconds and of hours with no overflow, and 0.
void tickConversion() {
  CHECK(ticksToNanoseconds(0, 1000000000ull) == 0);
  CHECK(ticksToNanoseconds(1500, 1000000000ull) == 1500);        // the RTX: a tick is a nanosecond
  CHECK(ticksToNanoseconds(15, 100000000ull) == 150);            // the AMD iGPU: a tick is ten
  CHECK(ticksToNanoseconds(100000000ull * 3 + 5, 100000000ull) == 3000000050ull);
  CHECK(ticksToNanoseconds(100000000ull * 36000, 100000000ull) == 36000ull * 1000000000ull);  // ten hours of the 100 MHz counter
  CHECK(ticksToNanoseconds(1, 3) == 333333333ull);                // rounds down
}

void usageMap() {
  CHECK(stateOf(UseNone) == kCommon && stateOf(UsePresent) == kCommon);  // COMMON is PRESENT
  CHECK(stateOf(UseRenderTarget) == kTarget);
  CHECK(stateOf(UseDepthStencil) == D3D12_RESOURCE_STATE_DEPTH_WRITE);
  CHECK(stateOf(UseCopyDst) == D3D12_RESOURCE_STATE_COPY_DEST);
  CHECK(stateOf(UseCopySrc) == kCopySrc);
  CHECK(stateOf(UseShaderRead) == (D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE));
  CHECK(stateOf(UseNonPixelRead) == D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  CHECK(stateOf(UseVertex) == D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER && stateOf(UseConstant) == stateOf(UseVertex));
  CHECK(stateOf(UseIndex) == D3D12_RESOURCE_STATE_INDEX_BUFFER && stateOf(UseIndirect) == D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT);
  // Reads combine; a write stands alone and wins over reads asked with it.
  CHECK(stateOf(UseVertex | UseShaderRead) ==
        (D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE));
  CHECK(stateOf(UseShaderWrite) == D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
  CHECK(stateOf(UseShaderWrite | UseShaderRead) == D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
  CHECK(stateOf(UseRenderTarget | UseShaderRead) == kTarget);
}

void bufferPlans() {
  Plan plan;
  D3D12_RESOURCE_STATES state = kCommon;
  planBufferUse(state, kCommon, plan);
  CHECK(plan.empty() && state == kCommon);  // no transition from a state to itself
  planBufferUse(state, kCopySrc, plan);
  CHECK(plan.size() == 1 && is(plan[0], kAllSubresources, kCommon, kCopySrc) && state == kCopySrc);
  planBufferUse(state, kCopySrc, plan);
  CHECK(plan.size() == 1);  // the second use of the same state adds nothing
}

void singleMipTexture() {
  Plan plan;
  States mips{kCommon};
  planTextureUse(mips, kTarget, 0, plan);  // a mip of a one-mip texture is the whole resource
  CHECK(plan.size() == 1 && is(plan[0], kAllSubresources, kCommon, kTarget) && mips[0] == kTarget);
  plan.clear();
  planTextureUse(mips, kTarget, -1, plan);
  CHECK(plan.empty());
}

void uniformChain() {
  Plan plan;
  States mips(3, kCommon);
  planTextureUse(mips, kRead, -1, plan);  // one transition moves every mip
  CHECK(plan.size() == 1 && is(plan[0], kAllSubresources, kCommon, kRead));
  CHECK(mips == States(3, kRead));
  plan.clear();
  planTextureUse(mips, kRead, 2, plan);  // a mip already there
  CHECK(plan.empty());
}

void mixedChain() {
  Plan plan;
  States mips(3, kCommon);
  planTextureUse(mips, kCopySrc, 1, plan);  // one mip on its own: its subresource only
  CHECK(plan.size() == 1 && is(plan[0], 1, kCommon, kCopySrc));
  CHECK(mips == States({kCommon, kCopySrc, kCommon}));
  plan.clear();
  // The chain is no longer uniform: asking for all of it moves each mip that is not there, from its own state, and leaves the one that is.
  planTextureUse(mips, kCopySrc, -1, plan);
  CHECK(plan.size() == 2 && is(plan[0], 0, kCommon, kCopySrc) && is(plan[1], 2, kCommon, kCopySrc));
  CHECK(mips == States(3, kCopySrc));
  plan.clear();
  planTextureUse(mips, kTarget, -1, plan);  // uniform again: one transition
  CHECK(plan.size() == 1 && is(plan[0], kAllSubresources, kCopySrc, kTarget));
}

// What CommandListImpl does with a plan: a chain in mixed states asked for as a whole is one batch (each mip a different subresource of one resource).
void mixedChainIsOneBatch() {
  Plan plan;
  States mips({kCommon, kCopySrc, kCommon});
  planTextureUse(mips, kRead, -1, plan);
  BarrierBatch batch;
  int flushes = 0;
  for (const Transition &t : plan) {
    const D3D12_RESOURCE_BARRIER b = transitionBarrier(fake(7), t);
    if (batch.conflicts(b)) {
      ++flushes;
      batch.clear();
    }
    batch.push(b);
  }
  CHECK(plan.size() == 3 && flushes == 0 && batch.pending().size() == 3);
}

void barrierBatch() {
  BarrierBatch batch;
  CHECK(batch.empty());
  const D3D12_RESOURCE_BARRIER a0 = transitionBarrier(fake(1), {0, kCommon, kRead});
  const D3D12_RESOURCE_BARRIER a1 = transitionBarrier(fake(1), {1, kCommon, kRead});
  const D3D12_RESOURCE_BARRIER b = transitionBarrier(fake(2), {kAllSubresources, kCommon, kRead});
  D3D12_RESOURCE_BARRIER uav{};
  uav.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
  uav.UAV.pResource = fake(1);

  CHECK(a0.Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && a0.Transition.pResource == fake(1) && a0.Transition.Subresource == 0 &&
        a0.Transition.StateBefore == kCommon && a0.Transition.StateAfter == kRead);
  CHECK(!batch.conflicts(a0));
  batch.push(a0);
  CHECK(!batch.empty() && batch.pending().size() == 1);
  CHECK(!batch.conflicts(a1));  // the same resource, another subresource: the same batch
  CHECK(batch.conflicts(a0));   // the same subresource again: the next batch
  CHECK(batch.conflicts(transitionBarrier(fake(1), {kAllSubresources, kCommon, kRead})));  // all subresources overlap the one waiting
  CHECK(!batch.conflicts(b));   // another resource shares the batch
  CHECK(!batch.conflicts(uav)); // a UAV barrier never conflicts, even on a resource with a transition waiting
  batch.push(uav);
  batch.push(b);
  CHECK(batch.pending().size() == 3);
  CHECK(!batch.conflicts(transitionBarrier(fake(3), {0, kCommon, kRead})));
  batch.clear();
  CHECK(batch.empty() && !batch.conflicts(a0));
  batch.push(transitionBarrier(fake(1), {kAllSubresources, kCommon, kRead}));
  CHECK(batch.conflicts(a1));  // a waiting all-subresources transition overlaps any subresource of its resource
  batch.clear();
  batch.push(uav);
  CHECK(!batch.conflicts(a0));  // a UAV barrier waiting does not make a transition of its resource conflict
}

}  // namespace

int main() {
  tickConversion();
  usageMap();
  bufferPlans();
  singleMipTexture();
  uniformChain();
  mixedChain();
  mixedChainIsOneBatch();
  barrierBatch();
  if (g_failures != 0) {
    std::printf("rhi state tracker: %d failures\n", g_failures);
    return 1;
  }
  std::printf("rhi state tracker: ok\n");
  return 0;
}

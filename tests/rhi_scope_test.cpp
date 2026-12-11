// The named GPU scopes (CommandList::beginScope and endScope, Device::takeScopeTimes) on every hardware adapter, through rhi/gpu.h only, with the debug
// layer on: nested scopes come back in the order they began with the fence value of their submission and a GPU time, the heavy one longer than the empty
// one, nothing comes twice, and the misuses (a scope never ended, ended with none open, nested too deep, too many in a list) are refused with rhi::Error.
// Exit 77 when no adapter can run the renderer. The PIX and Tracy sides of a scope are in the profile build and are not seen by this test: it proves that
// the calls run there (the same test runs in that build), not that a tool shows them.
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

int g_failures = 0;

namespace {

using namespace kamata::rhi;

constexpr int kSkip = 77;

// A target big enough that clearing it a few dozen times takes the GPU measurably long on either adapter.
std::shared_ptr<Texture> makeBigTarget(Device &device) {
  TextureDesc d;
  d.fmt = Format::RGBA16F;
  d.w = d.h = 4096;
  d.usage = UseRenderTarget;
  d.name = "scope test target";
  return device.createTexture(d);
}

template <class F>
bool refused(F &&call) {
  try {
    call();
  } catch (const Error &e) {
    CHECK(e.code == kLimitExceeded);
    return true;
  }
  return false;
}

void timedScopes(Device &device, Texture &target) {
  CommandList *cl = device.begin();
  cl->use(&target, UseRenderTarget);
  const float clear[4] = {0.1f, 0.2f, 0.3f, 1.0f};
  cl->beginScope("outer");
  cl->beginScope("empty");
  cl->endScope();
  cl->beginScope("heavy");
  for (int i = 0; i < 40; ++i) cl->clearColor(&target, clear);
  cl->endScope();
  cl->endScope();
  const auto steadyNs = [] { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); };
  const uint64_t beforeSubmit = steadyNs();
  const uint64_t fence = device.submit(cl);
  device.wait(fence);
  const uint64_t afterWait = steadyNs();

  std::vector<ScopeTime> times;
  device.takeScopeTimes(times);
  CHECK(times.size() == 3);
  if (times.size() != 3) return;
  const std::string order = std::string(times[0].name) + "," + times[1].name + "," + times[2].name;
  CHECK(order == "outer,empty,heavy");  // the order the scopes began
  for (const ScopeTime &t : times) CHECK(t.list == fence && t.ns < 1000000000ull);
  CHECK(times[2].ns > 0);                                        // forty clears of 4096 x 4096 took time
  CHECK(times[0].ns >= times[2].ns && times[2].ns > times[1].ns);  // outer holds heavy, and heavy is longer than empty
  std::printf("    outer %.1f us, empty %.1f us, heavy %.1f us\n", double(times[0].ns) / 1e3, double(times[1].ns) / 1e3, double(times[2].ns) / 1e3);

  // K10 deck pacing: the stamps of each scope are on the GPU's clock (the length is their difference to a nanosecond: each is floored from ticks on its own, the outer scope holds the others), and the end is where the
  // host's steady clock says, when the device can say it: after the moment the list was submitted and before the moment the wait for it returned (the clock calibration relates the two clocks, to a few
  // microseconds of drift; 200 us of slack). A device that cannot calibrate says 0. A calibration in another time domain (a driver that returns a counter that is not the performance counter) fails here.
  const auto within = [](uint64_t a, uint64_t b) { return a > b ? a - b <= 1 : b - a <= 1; };
  for (const ScopeTime &t : times) CHECK(t.endNs >= t.beginNs && within(t.ns, t.endNs - t.beginNs));
  CHECK(times[0].beginNs <= times[1].beginNs && times[2].endNs <= times[0].endNs);
  constexpr uint64_t kSlack = 200000;
  for (const ScopeTime &t : times) {
    if (t.endHostNs == 0) {
      std::printf("    (no host time for scope %s: the device cannot calibrate its clock)\n", t.name);
      continue;
    }
    CHECK(t.endHostNs + kSlack >= beforeSubmit && t.endHostNs <= afterWait + kSlack);
  }
  CHECK(times[2].endHostNs == 0 || times[2].endHostNs - times[1].endHostNs == times[2].endNs - times[1].endNs);   // one calibration for the call: the offsets of its scopes are the GPU's own

  std::vector<ScopeTime> again;
  device.takeScopeTimes(again);
  CHECK(again.empty());  // each scope comes once
}

void notYetFinished(Device &device, Texture &target) {
  // Two lists, the second not waited for: its times come only when the GPU is past it, and never before it was submitted.
  std::vector<ScopeTime> times;
  device.takeScopeTimes(times);
  CHECK(times.empty());
  CommandList *a = device.begin();
  a->use(&target, UseRenderTarget);
  a->beginScope("a");
  a->endScope();
  const uint64_t first = device.submit(a);
  CommandList *b = device.begin();
  b->beginScope("b");
  b->endScope();
  const uint64_t second = device.submit(b);
  CHECK(second > first);
  device.wait(second);
  device.takeScopeTimes(times);
  CHECK(times.size() == 2 && times[0].list == first && times[1].list == second && std::string(times[0].name) == "a" && std::string(times[1].name) == "b");
}

void misuse(Device &device) {
  CommandList *cl = device.begin();
  CHECK(refused([&] { cl->endScope(); }));  // none open
  for (uint32_t i = 0; i < kMaxScopeDepth; ++i) cl->beginScope("deep");
  CHECK(refused([&] { cl->beginScope("too deep"); }));
  for (uint32_t i = 0; i < kMaxScopeDepth; ++i) cl->endScope();
  for (uint32_t i = kMaxScopeDepth; i < kMaxScopesPerList; ++i) {
    cl->beginScope("many");
    cl->endScope();
  }
  CHECK(refused([&] { cl->beginScope("one too many"); }));
  device.wait(device.submit(cl));  // the list is still good: the refusals changed nothing
  std::vector<ScopeTime> times;
  device.takeScopeTimes(times);
  CHECK(times.size() == kMaxScopesPerList);

  CommandList *open = device.begin();
  open->beginScope("never ended");
  CHECK(refused([&] { device.submit(open); }));  // a scope still open at submit: the list goes back unsubmitted
  times.clear();
  device.takeScopeTimes(times);
  CHECK(times.empty());  // and nothing of it is timed

  // The refusal gave the list, its allocator and its stamps back: later lists work, and only their scopes are timed.
  for (int i = 0; i < 4; ++i) {
    CommandList *next = device.begin();
    next->beginScope("after");
    next->endScope();
    device.wait(device.submit(next));
  }
  device.takeScopeTimes(times);
  CHECK(times.size() == 4);
}

int runOn(std::size_t adapter) {
  DeviceOptions options;
  options.adapter = std::to_string(adapter);
  options.debug = true;
  options.passTimings = true;
  std::unique_ptr<Device> device;
  try {
    device = Device::create(builtBackend(), options);   // Metal times its scopes since K13 slice 12 (rhi/metal/metal_scopes.mm)
  } catch (const Error &e) {
    const bool unsupported = e.code == kUnsupportedAdapter;
    std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
    return unsupported ? kSkip : 1;
  }
  std::printf("  %s\n", device->adapterName().c_str());
  const int failuresBefore = g_failures;
  try {
    const std::shared_ptr<Texture> target = makeBigTarget(*device);
    timedScopes(*device, *target);
    notYetFinished(*device, *target);
    misuse(*device);
    device->flush();
    for (const DebugMessage &m : device->takeDebugMessages()) CHECK(!m.error);
  } catch (const Error &e) {
    std::printf("  ERROR: %s\n", e.what());
    return 1;
  }
  return g_failures == failuresBefore ? 0 : 1;
}

}  // namespace

int main() {
  int code = kSkip;
  const std::vector<std::string> adapters = Device::adapters();
  for (std::size_t i = 0; i < adapters.size(); ++i) {
    std::printf("adapter [%zu]: %s\n", i, adapters[i].c_str());
    const int c = runOn(i);
    if (c == 1)
      code = 1;
    else if (c == 0 && code == kSkip)
      code = 0;
  }
  return code;
}

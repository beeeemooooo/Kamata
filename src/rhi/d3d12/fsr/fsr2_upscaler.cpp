#include "rhi/d3d12/fsr/fsr2_upscaler.h"

#include <chrono>
#include <map>
#include <mutex>
#include <memory>
#include <vector>

#include "ffx_fsr2.h"
#include "dx12/ffx_fsr2_dx12.h"
#include "rhi/d3d12/d3d12_impl.h"
#include "rhi/error.h"

namespace kamata::rhi::d3d12 {

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint32_t kMaxSide = 16384;

constexpr float kFallbackFrameMs = 1000.0f / 60.0f;   // a frame time FSR 2 can use when the caller has none (the first frame, a counter clock)

// One FSR 2 context with the memory it points into. It is an Object so that the device's retire queue can hold it until the GPU is past every list that used it: destroying a
// context releases its history and internal targets at once, which must not happen under a running list.
class Context final : public Object {
public:
    Context() = default;
    ~Context() override {
        if (created) ffxFsr2ContextDestroy(&context);
    }
    Kind kind() const override { return Kind::Other; }

    std::vector<unsigned char> scratch;   // the backend's memory: the context points into it, so it stays where it is
    FfxFsr2Context context{};
    bool created = false;
};

// One picture's FSR 2 context: its history and internal targets live in it, so each picture of the renderer (the whole output, the second picture, a split view) has its own.
struct View {
    std::shared_ptr<Context> context;   // none until the view's first record, and none again once it has been idle for kIdleRecords
    std::uint32_t width = 0, height = 0;
    Clock::time_point lastRecord{};     // when the view last recorded (or was prepared)
    bool stale = false;   // a list that held a dispatch of this context was abandoned or failed: FSR 2's CPU-side record of its resources' states no longer matches the GPU's
};

class FsrUpscaler final : public TemporalUpscaler {
public:
    explicit FsrUpscaler(DeviceImpl &device) : device_(device) {}
    // The recorder that owns the upscaler is done with the GPU's work on it by the time it goes (its frames' fences), and the device's retire queue holds the contexts until then.
    ~FsrUpscaler() override {
        drainReleases();
        for (auto &v : views_) retire(v.second);
    }

    void setIdleSeconds(double seconds) override { idle_ = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds)); }
    void settleReleases() override { drainReleases(); }
    std::size_t viewCount() const override { return views_.size(); }
    bool hasContext(std::uint32_t viewId) const override {
        const auto it = views_.find(viewId);
        return it != views_.end() && it->second.context != nullptr && !it->second.stale;
    }
    std::size_t viewsWithContext() const override {
        std::size_t n = 0;
        for (const auto &v : views_) n += v.second.context ? 1 : 0;
        return n;
    }

    bool prepare(std::uint32_t w, std::uint32_t h, std::uint32_t viewId, std::string &why) override {
        if (w == 0 || h == 0 || w > kMaxSide || h > kMaxSide) {
            why = "FSR 2: a size of " + std::to_string(w) + "x" + std::to_string(h) + " is not one it serves";
            return false;
        }
        drainReleases();
        View &v = views_[viewId];
        if (v.width != w || v.height != h) retire(v);   // the old size's context goes to the retire queue: no wait for the GPU
        v.width = w;
        v.height = h;
        v.lastRecord = Clock::now();
        return true;
    }

    // Any thread (a recorder may be destroyed on a worker): the key is queued; the submit thread erases the view in its next `prepare`, `record`, `settleReleases` or destructor.
    void release(std::uint32_t viewId) override {
        const std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.push_back(viewId);
    }

    void record(CommandList &cl, std::uint32_t viewId, const UpscaleInputs &in) override {
        drainReleases();
        const auto it = views_.find(viewId);
        if (it == views_.end() || it->second.width == 0) fail(kLimitExceeded, "FSR 2: record before prepare", __FILE__, __LINE__);
        View &v = it->second;
        if (!in.colour || !in.depth || !in.motion || !in.output) fail(kLimitExceeded, "FSR 2: colour, depth, motion and output are required", __FILE__, __LINE__);
        if (in.colour->width() != v.width || in.colour->height() != v.height || in.output->width() != v.width || in.output->height() != v.height)
            fail(kLimitExceeded, "FSR 2: the inputs are not the size the view was prepared for (native mode: render size = output size)", __FILE__, __LINE__);
        bool reset = in.reset;
        if (v.stale) retire(v);   // the context's CPU-side state is of a list that never ran
        if (!v.context) {         // the first record, a record after the view was idle, or after a stale context: a new context has no history, so the frame is a reset
            auto made = std::make_shared<Context>();
            std::string why;
            if (!create(*made, v.width, v.height, why)) fail(kLimitExceeded, why.c_str(), __FILE__, __LINE__);
            v.context = std::move(made);
            v.stale = false;
            reset = true;
        }
        v.lastRecord = Clock::now();
        releaseIdle(viewId, v.lastRecord);

        // The states FSR 2 is told the resources are in (it moves what it needs and leaves them there): non-pixel shader reads for the inputs, UAV for the output.
        cl.use(in.colour, UseNonPixelRead);
        cl.use(in.depth, UseNonPixelRead);
        cl.use(in.motion, UseNonPixelRead);
        if (in.reactive) cl.use(in.reactive, UseNonPixelRead);
        cl.use(in.output, UseShaderWrite);

        CommandListImpl &list = static_cast<CommandListImpl &>(cl);
        FfxFsr2Context *ctx = &v.context->context;
        const auto res = [&](Texture *t, const wchar_t *name, FfxResourceStates state) {
            return ffxGetResourceDX12(ctx, t ? static_cast<TextureImpl *>(t)->res.Get() : nullptr, name, state);
        };
        FfxFsr2DispatchDescription d{};
        d.commandList = ffxGetCommandListDX12(list.beginForeign());
        d.color = res(in.colour, L"FSR2_InputColor", FFX_RESOURCE_STATE_COMPUTE_READ);
        d.depth = res(in.depth, L"FSR2_InputDepth", FFX_RESOURCE_STATE_COMPUTE_READ);
        d.motionVectors = res(in.motion, L"FSR2_InputMotionVectors", FFX_RESOURCE_STATE_COMPUTE_READ);
        d.exposure = res(nullptr, L"FSR2_InputExposure", FFX_RESOURCE_STATE_COMPUTE_READ);
        // The reactive mask: R8, 0 to 1, where 1 is a surface that blends and the history is not to be trusted (FSR 2's reactive mask has the same sense: it lowers the history's
        // weight where it is above 0). Ours is 1 on translucent surfaces and 0 elsewhere (`SceneTargets::reactive`).
        d.reactive = in.reactive ? res(in.reactive, L"FSR2_InputReactiveMap", FFX_RESOURCE_STATE_COMPUTE_READ) : res(nullptr, L"FSR2_EmptyInputReactiveMap", FFX_RESOURCE_STATE_COMPUTE_READ);
        d.transparencyAndComposition = res(nullptr, L"FSR2_EmptyTransparencyAndCompositionMap", FFX_RESOURCE_STATE_COMPUTE_READ);
        d.output = res(in.output, L"FSR2_OutputUpscaledColor", FFX_RESOURCE_STATE_UNORDERED_ACCESS);
        d.jitterOffset = {in.jitterX, in.jitterY};   // pixels, +x right, +y down: what the frame was drawn at, against the unjittered grid (FSR 2's own convention)
        d.motionVectorScale = {in.motionScaleX, in.motionScaleY};   // FSR 2 reads the vector times this, divided by the render size, as a UV step to the last position
        d.renderSize = {v.width, v.height};
        d.enableSharpening = false;   // RCAS off: Fukami measured it lower against its reference; the sharpness of the native picture is the question of V5
        d.sharpness = 0.0f;
        d.frameTimeDelta = in.deltaSeconds > 0.0f ? in.deltaSeconds * 1000.0f : kFallbackFrameMs;
        d.preExposure = in.exposure;
        d.reset = reset;
        d.cameraNear = in.nearPlane;   // FSR 2 takes the smaller as near and the larger as far whichever way they are given; the depth flag decides the transform
        d.cameraFar = in.farPlane;
        d.cameraFovAngleVertical = in.verticalFov;
        d.viewSpaceToMetersFactor = 1.0f;
        // From the dispatch on, FSR 2 has recorded what it did to its resources' states: if this list is abandoned the next use of the context must start from a new one.
        list.onAbandon([this, viewId] { markStale(viewId); });
        const FfxErrorCode e = ffxFsr2ContextDispatch(ctx, &d);
        list.endForeign();   // FSR 2 set its own heap and root signatures
        if (e != FFX_OK) {
            v.stale = true;
            fail(kLimitExceeded, ("FSR 2: dispatch failed (" + std::to_string(static_cast<int>(e)) + ")").c_str(), __FILE__, __LINE__);
        }
    }

private:
    bool create(Context &c, std::uint32_t w, std::uint32_t h, std::string &why) {
        c.scratch.resize(ffxFsr2GetScratchMemorySizeDX12());
        FfxFsr2ContextDescription d{};
        if (ffxFsr2GetInterfaceDX12(&d.callbacks, device_.dev(), c.scratch.data(), c.scratch.size()) != FFX_OK) {
            why = "FSR 2: ffxFsr2GetInterfaceDX12 failed";
            return false;
        }
        d.device = ffxGetDeviceDX12(device_.dev());
        d.maxRenderSize = {w, h};
        d.displaySize = {w, h};
        d.flags = FFX_FSR2_ENABLE_DEPTH_INVERTED;   // reversed-Z; LDR colour; vectors at the render size and not jittered; no auto exposure (the game has none). The shaders are baked for exactly these (fsr2_shaders.cpp checks)
        if (const FfxErrorCode e = ffxFsr2ContextCreate(&c.context, &d); e != FFX_OK) {
            why = "FSR 2: ffxFsr2ContextCreate failed (" + std::to_string(static_cast<int>(e)) + ")";
            return false;
        }
        c.created = true;
        return true;
    }

    void retire(View &v) {
        if (v.context) device_.retireForTeardown(std::static_pointer_cast<Object>(std::move(v.context)));   // (also from the destructor: it must not throw on a lost device)
        v.context = nullptr;
    }

    // The contexts of the views other than `except` that have not recorded for the idle time.
    void releaseIdle(std::uint32_t except, Clock::time_point now) {
        for (auto &entry : views_)
            if (entry.first != except && entry.second.context && now - entry.second.lastRecord > idle_) retire(entry.second);
    }

    void drainReleases() {
        std::vector<std::uint32_t> keys;
        {
            const std::lock_guard<std::mutex> lock(pendingLock_);
            keys.swap(pending_);
        }
        for (const std::uint32_t key : keys) {
            const auto it = views_.find(key);
            if (it == views_.end()) continue;
            retire(it->second);
            views_.erase(it);
        }
    }

    void markStale(std::uint32_t viewId) {
        const auto it = views_.find(viewId);
        if (it != views_.end()) it->second.stale = true;
    }

    DeviceImpl &device_;
    std::map<std::uint32_t, View> views_;   // by the caller's view key; nodes do not move
    Clock::duration idle_ = std::chrono::seconds(1);
    std::mutex pendingLock_;                 // guards pending_, the one thing another thread touches
    std::vector<std::uint32_t> pending_;     // keys of released views, erased on the submit thread
};

} // namespace

std::unique_ptr<TemporalUpscaler> makeFsrUpscaler(DeviceImpl &device, std::string &why) {
    (void)why;
    return std::make_unique<FsrUpscaler>(device);
}

} // namespace kamata::rhi::d3d12

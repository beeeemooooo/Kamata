#include "rhi/d3d12/dlss/dlss_upscaler.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <sl.h>
#include <sl_dlss.h>
#include <sl_security.h>

#include "rhi/d3d12/d3d12_impl.h"
#include "rhi/error.h"

namespace {

// Process-wide by Streamline's design (its helper functions in sl_dlss.h are free functions that find the one loaded Streamline): set once when the interposer is loaded, read from the submit thread.
std::atomic<PFun_slGetFeatureFunction *> g_getFeatureFunction{nullptr};

} // namespace

// sl_dlss.h's helpers (slDLSSSetOptions, ...) call slGetFeatureFunction, which sl.interposer.lib would provide; the loaded DLL's provides it here instead. One Streamline per process.
extern "C" sl::Result slGetFeatureFunction(sl::Feature feature, const char *functionName, void *&function)
{
    PFun_slGetFeatureFunction *get = g_getFeatureFunction.load();
    return get ? get(feature, functionName, function) : sl::Result::eErrorNotInitialized;
}

namespace kamata::rhi::d3d12 {

namespace {

using Clock = std::chrono::steady_clock;
constexpr std::uint32_t kMaxSide = 16384;

// What Streamline logged last (its own words), for the reason a failure gives. Streamline calls the callback from its own threads, so it has a lock; the callback has no user data, so it is
// the one process-wide thing here (with the single Streamline).
std::mutex g_logLock;
std::string g_lastWarning;

void logMessage(sl::LogType type, const char *msg)
{
    if (type != sl::LogType::eInfo && !std::strstr(msg, "since it is was not requested")) {
        const std::lock_guard<std::mutex> lock(g_logLock);
        g_lastWarning = msg;
    }
}

std::string lastWarning()
{
    const std::lock_guard<std::mutex> lock(g_logLock);
    return g_lastWarning.empty() ? std::string() : ": " + g_lastWarning;
}

// A file held open for reading with other readers allowed and writers refused: the signature check and the load of the interposer see the same bytes (nothing can replace the file between).
class HeldFile {
public:
    explicit HeldFile(const std::wstring &path) : handle_(CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)) {}
    ~HeldFile() { if (handle_ != INVALID_HANDLE_VALUE) CloseHandle(handle_); }
    HeldFile(const HeldFile &) = delete;
    HeldFile &operator=(const HeldFile &) = delete;
    bool ok() const { return handle_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE handle_;
};

sl::float4x4 identity()
{
    sl::float4x4 m;
    for (std::uint32_t r = 0; r < 4; ++r)
        m[r] = sl::float4(r == 0, r == 1, r == 2, r == 3);
    return m;
}

std::wstring widenUtf8(const std::string &text)
{
    if (text.empty())
        return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

// What Streamline holds for one viewport (its DLSS feature's resources). An Object so that the device's retire queue can keep it until the GPU is past every list that used the feature: the
// resources are freed when it is destroyed.
class ViewResources final : public Object {
public:
    ViewResources(PFun_slFreeResources *freeFn, sl::ViewportHandle viewport) : free_(freeFn), viewport_(viewport) {}
    ~ViewResources() override { free_(sl::kFeatureDLSS, viewport_); }
    Kind kind() const override { return Kind::Other; }

private:
    PFun_slFreeResources *free_;
    sl::ViewportHandle viewport_;
};

struct View {
    std::shared_ptr<ViewResources> resources;   // none until the view's first record, and none again once it has been idle for kIdleRecords or its size changed
    std::uint32_t width = 0, height = 0;
    Clock::time_point lastRecord{};
    std::uint32_t handle = 0;    // the viewport handle of the current resources (a new one for each set: never the caller's key)
    std::uint32_t lastIndex = 0; // the frame token index of its last record
    bool recorded = false;
};

class DlssUpscaler final : public TemporalUpscaler, public PresentHooks {
public:
    explicit DlssUpscaler(DeviceImpl &device) : device_(device) {}

    // Only the device's destructor and `installUpscaler` destroy it, with the GPU idle and the retire queue already cleared: what the views still hold is freed at once, then Streamline.
    // Its module stays loaded for the process (its plugins may hold threads until exit).
    ~DlssUpscaler() override
    {
        drainReleases();
        for (auto &v : views_)
            v.second.resources.reset();
        if (shutdown_)
            shutdown_();
    }

    bool init(const std::string &directory, std::string &why)
    {
        if (directory.empty())
            return why = "DLSS: no folder for NVIDIA's files", false;
        dir_ = widenUtf8(directory);
        const std::wstring interposer = dir_ + L"\\sl.interposer.dll";
        const HeldFile held(interposer); // open (readers allowed, writers refused) across the check and the load
        if (!held.ok())
            return why = "DLSS: no sl.interposer.dll in the folder of NVIDIA's files", false;
        // Streamline's own check (Windows' signature and NVIDIA's certificate, sl_security.h) before any code runs.
        if (!sl::security::verifyEmbeddedSignature(interposer.c_str()))
            return why = "DLSS: sl.interposer.dll is not signed by NVIDIA", false;
        // Its own folder for its dependencies and the system's, never the current directory or the PATH.
        module_ = LoadLibraryExW(interposer.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module_)
            return why = "DLSS: sl.interposer.dll did not load", false;
        // Through void *: FARPROC's type is no function's (clang's -Wcast-function-type-mismatch).
        auto get = [&](const char *name) { return reinterpret_cast<void *>(GetProcAddress(module_, name)); };
        auto *slInit = reinterpret_cast<PFun_slInit *>(get("slInit"));
        auto *slIsFeatureSupported = reinterpret_cast<PFun_slIsFeatureSupported *>(get("slIsFeatureSupported"));
        auto *slSetD3DDevice = reinterpret_cast<PFun_slSetD3DDevice *>(get("slSetD3DDevice"));
        shutdown_ = reinterpret_cast<PFun_slShutdown *>(get("slShutdown"));
        g_getFeatureFunction.store(reinterpret_cast<PFun_slGetFeatureFunction *>(get("slGetFeatureFunction")));
        setTag_ = reinterpret_cast<PFun_slSetTagForFrame *>(get("slSetTagForFrame"));
        setConstants_ = reinterpret_cast<PFun_slSetConstants *>(get("slSetConstants"));
        evaluate_ = reinterpret_cast<PFun_slEvaluateFeature *>(get("slEvaluateFeature"));
        token_ = reinterpret_cast<PFun_slGetNewFrameToken *>(get("slGetNewFrameToken"));
        free_ = reinterpret_cast<PFun_slFreeResources *>(get("slFreeResources"));
        if (!slInit || !slIsFeatureSupported || !slSetD3DDevice || !shutdown_ || !g_getFeatureFunction.load() || !setTag_ || !setConstants_ || !evaluate_ || !token_ || !free_)
            return why = "DLSS: sl.interposer.dll lacks an entry point", false;

        const sl::Feature features[] = {sl::kFeatureDLSS};
        const wchar_t *paths[] = {dir_.c_str()};
        sl::Preferences pref{};
        pref.showConsole = false;
        pref.logLevel = sl::LogLevel::eDefault;
        pref.pathsToPlugins = paths;
        pref.numPathsToPlugins = 1;
        pref.logMessageCallback = logMessage;
        // Manual hooking: Kamata's own device, queue and lists, nothing proxied; no downloads (OTA) of NVIDIA code.
        pref.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking | sl::PreferenceFlags::eUseFrameBasedResourceTagging;   // slSetTagForFrame
        pref.featuresToLoad = features;
        pref.numFeaturesToLoad = 1;
        pref.engine = sl::EngineType::eCustom;
        pref.engineVersion = "Kamata";
        pref.projectId = "9d3b7c1e-4a58-4f0b-b6a2-71e0c5d28f94";   // Kamata's own (not Fukami's)
        pref.renderAPI = sl::RenderAPI::eD3D12;
        if (const sl::Result r = slInit(pref, sl::kSDKVersion); r != sl::Result::eOk)
            return why = "DLSS: slInit failed (" + std::to_string(static_cast<int>(r)) + ")", shutdown_ = nullptr, false;
        ID3D12Device *device = device_.dev();
        const LUID luid = device->GetAdapterLuid();
        sl::AdapterInfo adapter{};
        adapter.deviceLUID = reinterpret_cast<std::uint8_t *>(const_cast<LUID *>(&luid));
        adapter.deviceLUIDSizeInBytes = sizeof luid;
        if (const sl::Result r = slIsFeatureSupported(sl::kFeatureDLSS, adapter); r != sl::Result::eOk)
            return why = "DLSS is not supported on this adapter (" + std::to_string(static_cast<int>(r)) + ")", false;
        if (const sl::Result r = slSetD3DDevice(device); r != sl::Result::eOk)
            return why = "DLSS: slSetD3DDevice failed (" + std::to_string(static_cast<int>(r)) + ")", false;
        // After the device: the feature is fully set up there, or not at all.
        if (const sl::Result r = slIsFeatureSupported(sl::kFeatureDLSS, adapter); r != sl::Result::eOk)
            return why = "DLSS did not start on this device (" + std::to_string(static_cast<int>(r)) + ")", false;
        // The common plugin's present hooks (through its one export, slGetPluginFunction), now that slInit loaded it (by name: the interposer loads it by its own spelling of the folder).
        if (HMODULE common = GetModuleHandleW(L"sl.common.dll"))
            if (auto *lookup = reinterpret_cast<void *(*)(const char *)>(reinterpret_cast<void *>(GetProcAddress(common, "slGetPluginFunction"))))
            {
                hookPresent_ = reinterpret_cast<HookPresent *>(lookup("slHookPresent"));
                hookAfterPresent_ = reinterpret_cast<HookAfterPresent *>(lookup("slHookAfterPresent"));
            }
        return true;
    }

    void setIdleSeconds(double seconds) override { idle_ = std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(seconds)); }
    void settleReleases() override { drainReleases(); }
    std::size_t viewCount() const override { return views_.size(); }
    bool hasContext(std::uint32_t viewKey) const override
    {
        const auto it = views_.find(viewKey);
        return it != views_.end() && it->second.resources != nullptr;
    }
    std::size_t viewsWithContext() const override
    {
        std::size_t n = 0;
        for (const auto &v : views_)
            n += v.second.resources ? 1 : 0;
        return n;
    }

    // Streamline's per-frame bookkeeping (its common plugin's memory collection and frame accounting run in its Present hooks); the device calls these around every Present, and a presented
    // frame is the unit of the frame token's index.
    void presentBegin(IDXGISwapChain *swapChain, UINT syncInterval, UINT flags) override
    {
        // Streamline's `skip` output says "do not call the real Present" (only frame generation sets it, to present the frame itself). DLAA creates no generated frames and the plugin set that is loaded has none, so
        // it is never raised here and the Present always goes on; it is read and dropped on purpose.
        bool skip = false;
        if (hookPresent_)
            hookPresent_(swapChain, syncInterval, flags, skip);
    }
    void presentEnd(UINT flags) override
    {
        if (hookAfterPresent_)
            hookAfterPresent_(flags);
        ++presented_;
    }

    bool prepare(std::uint32_t w, std::uint32_t h, std::uint32_t viewKey, std::string &why) override
    {
        if (w == 0 || h == 0 || w > kMaxSide || h > kMaxSide)
        {
            why = "DLSS: a size of " + std::to_string(w) + "x" + std::to_string(h) + " is not one it serves";
            return false;
        }
        drainReleases();
        View &v = views_[viewKey];
        if (v.width != w || v.height != h)
            retire(v);
        v.width = w;
        v.height = h;
        v.lastRecord = Clock::now();
        return true;
    }

    // Any thread (a recorder may be destroyed on a worker): the key is queued, and the submit thread erases the view in its next `prepare`, `record`, `settleReleases` or destructor.
    void release(std::uint32_t viewKey) override
    {
        const std::lock_guard<std::mutex> lock(pendingLock_);
        pending_.push_back(viewKey);
    }

    void record(CommandList &cl, std::uint32_t viewKey, const UpscaleInputs &in) override
    {
        drainReleases();
        const auto it = views_.find(viewKey);
        if (it == views_.end() || it->second.width == 0)
            fail(kLimitExceeded, "DLSS: record before prepare", __FILE__, __LINE__);
        View &v = it->second;
        if (!in.colour || !in.depth || !in.motion || !in.output)
            fail(kLimitExceeded, "DLSS: colour, depth, motion and output are required", __FILE__, __LINE__);
        if (in.colour->width() != v.width || in.colour->height() != v.height || in.output->width() != v.width || in.output->height() != v.height)
            fail(kLimitExceeded, "DLSS: the inputs are not the size the view was prepared for (DLAA: render size = output size)", __FILE__, __LINE__);
        const bool fresh = !v.resources;
        if (fresh) // the first record, or one after the view was idle or resized: the feature is set up again (it has no history, so the frame is a reset)
            v.handle = ++lastHandle_;   // a viewport of its own for each set of resources: the old set's deferred `slFreeResources` (retire queue) must not free the new one's
        const sl::ViewportHandle viewport{v.handle};
        if (fresh)
        {
            sl::DLSSOptions o{};
            o.mode = sl::DLSSMode::eDLAA;
            o.outputWidth = v.width;
            o.outputHeight = v.height;
            o.colorBuffersHDR = sl::Boolean::eFalse; // the scene's colour is display-encoded, as the game draws it
            o.useAutoExposure = sl::Boolean::eFalse;
            if (const sl::Result r = slDLSSSetOptions(viewport, o); r != sl::Result::eOk)
                fail(kLimitExceeded, ("DLSS: options refused (" + std::to_string(static_cast<int>(r)) + ")" + lastWarning()).c_str(), __FILE__, __LINE__);
        }
        v.lastRecord = Clock::now();
        releaseIdle(viewKey, v.lastRecord);

        // The states DLSS is told the resources are in: non-pixel shader reads for the inputs, UAV for the output (it moves what it needs and leaves them there).
        cl.use(in.colour, UseNonPixelRead);
        cl.use(in.depth, UseNonPixelRead);
        cl.use(in.motion, UseNonPixelRead);
        if (in.reactive)
            cl.use(in.reactive, UseNonPixelRead);
        cl.use(in.output, UseShaderWrite);
        CommandListImpl &list = static_cast<CommandListImpl &>(cl);
        ID3D12GraphicsCommandList *native = list.beginForeign();

        sl::FrameToken *frame = nullptr;
        // One index per presented frame, shared by the views drawn in it; a view that records twice before a present (a deterministic run has none) moves to the next index. Streamline counts
        // from 0 and the indices never go back.
        std::uint32_t index = std::max(presented_, issued_);
        if (in.warmUp) // a warm-up (not a picture) takes an index of its own: Streamline accepts the constants of a viewport once per frame index (a second set is eErrorDuplicatedConstants), so the next record of the view is later.
        {              // It claims no picture's slot of the view (`v.recorded`, `v.lastIndex`). The indices run one ahead of the presented count for each warm-up of the process (a scene swap): they only have to be unique and rising.
            issued_ = index + 1;
        }
        else
        {
            if (v.recorded && v.lastIndex == index)
                ++index;
            issued_ = index;
            v.lastIndex = index;
            v.recorded = true;
        }
        if (token_(frame, &index) != sl::Result::eOk || !frame)
            failAfter(list, "DLSS: no frame token");
        const sl::Constants c = constantsOf(in, v, in.reset || fresh);
        if (const sl::Result r = setConstants_(c, *frame, viewport); r != sl::Result::eOk)
            failAfter(list, "DLSS: constants refused (" + std::to_string(static_cast<int>(r)) + ")");

        constexpr D3D12_RESOURCE_STATES kRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        const auto native_ = [](Texture *t) { return static_cast<TextureImpl *>(t)->res.Get(); };
        sl::Resource colourIn(sl::ResourceType::eTex2d, native_(in.colour), nullptr, nullptr, kRead);
        sl::Resource depthIn(sl::ResourceType::eTex2d, native_(in.depth), nullptr, nullptr, kRead);
        sl::Resource mvIn(sl::ResourceType::eTex2d, native_(in.motion), nullptr, nullptr, kRead);
        sl::Resource colourOut(sl::ResourceType::eTex2d, native_(in.output), nullptr, nullptr, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        const sl::Extent full{0, 0, v.width, v.height};
        // The targets live for the frame, so they are tagged valid until present (Streamline then keeps what it needs of them for the whole frame, and the allocation reads them so).
        const sl::ResourceLifecycle life = sl::ResourceLifecycle::eValidUntilPresent;
        // The reactive mask (R8, 1 where the history is not to be trusted) is Streamline's "bias for current colour" hint: lerp(history, current, bias), 1 rejects the history. It is
        // optional, so a frame without a mask is tagged without it.
        sl::Resource reactiveIn(sl::ResourceType::eTex2d, in.reactive ? native_(in.reactive) : nullptr, nullptr, nullptr, kRead);
        sl::ResourceTag tags[5] = {sl::ResourceTag(&colourIn, sl::kBufferTypeScalingInputColor, life, &full),
                                   sl::ResourceTag(&depthIn, sl::kBufferTypeDepth, life, &full),
                                   sl::ResourceTag(&mvIn, sl::kBufferTypeMotionVectors, life, &full),
                                   sl::ResourceTag(&colourOut, sl::kBufferTypeScalingOutputColor, life, &full),
                                   sl::ResourceTag(&reactiveIn, sl::kBufferTypeBiasCurrentColorHint, life, &full)};
        const char *stage = "tags";
        sl::Result r = setTag_(*frame, viewport, tags, in.reactive ? 5 : 4, native);
        if (r == sl::Result::eOk)
        {
            // The feature's resources are made by the first evaluate of the viewport, from the tagged inputs. `slAllocateResources` is not used. Observed behaviour, not a documented promise (the vendored
            // headers say nothing of lazy allocation): with the frame index the host gives (the presented frame) it answered eErrorInvalidParameter at any first use after the first frame, and the recorder
            // fell back to the own TAA (K9 gate, menus -> race flow); reproduced by starting a `--race` at index 7 or 1356, and gone with the call removed. The view owns the resources from here, so a
            // failed evaluate frees them. After a failure `fresh` is false at the next record (no new options, no reset): that is fine only because `UpscalerPass` latches its failure and never records again.
            if (fresh)
                v.resources = std::make_shared<ViewResources>(free_, viewport);
            stage = "evaluate";
            const sl::BaseStructure *inputs[] = {&viewport};
            r = evaluate_(sl::kFeatureDLSS, *frame, inputs, 1, native);
        }
        list.endForeign(); // Streamline set its own heaps, root signatures and pipelines
        if (r != sl::Result::eOk)
            fail(kLimitExceeded, ("DLSS: " + std::string(stage) + " failed (" + std::to_string(static_cast<int>(r)) + ", near " + std::to_string(in.nearPlane) + " far " + std::to_string(in.farPlane) + " fov " + std::to_string(in.verticalFov) + ")" + lastWarning()).c_str(), __FILE__, __LINE__);
    }

private:
    // The common constants of a frame: the camera, the jitter and the vectors' convention, the depth's direction and the reset (the matrices are identities, DLSS super resolution does not read them).
    static sl::Constants constantsOf(const UpscaleInputs &in, const View &v, bool reset)
    {
        sl::Constants c{};
        c.cameraViewToClip = c.clipToCameraView = c.clipToLensClip = c.clipToPrevClip = c.prevClipToClip = identity();
        c.jitterOffset = sl::float2(in.jitterX, in.jitterY);   // pixels, +x right, +y down: the same convention as FSR 2's, and as Fukami's measured one
        // The vectors are texture units, previous minus current: Streamline's own convention, so the scale is the identity (the caller's `motionScale` is the size, for a vendor that reads pixels).
        c.mvecScale = sl::float2(in.motionScaleX / static_cast<float>(v.width), in.motionScaleY / static_cast<float>(v.height));
        c.cameraPinholeOffset = sl::float2(0.0f, 0.0f);
        c.cameraPos = sl::float3(0.0f, 0.0f, 0.0f);
        c.cameraUp = sl::float3(0.0f, 1.0f, 0.0f);
        c.cameraRight = sl::float3(1.0f, 0.0f, 0.0f);
        c.cameraFwd = sl::float3(0.0f, 0.0f, 1.0f);
        c.cameraNear = in.nearPlane;
        c.cameraFar = in.farPlane;
        c.cameraFOV = in.verticalFov;
        c.cameraAspectRatio = static_cast<float>(v.width) / static_cast<float>(v.height);
        c.motionVectorsInvalidValue = 0.0f;
        c.depthInverted = sl::Boolean::eTrue;        // reversed-Z
        c.cameraMotionIncluded = sl::Boolean::eTrue; // the vectors hold the camera's motion
        c.motionVectors3D = sl::Boolean::eFalse;
        c.reset = reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
        c.orthographicProjection = sl::Boolean::eFalse;
        c.motionVectorsDilated = sl::Boolean::eFalse;
        c.motionVectorsJittered = sl::Boolean::eFalse;
        return c;
    }

    // A failure after the list was handed to Streamline: the list's cached state is given back first.
    [[noreturn]] void failAfter(CommandListImpl &list, const std::string &what)
    {
        list.endForeign();
        fail(kLimitExceeded, what.c_str(), __FILE__, __LINE__);
    }

    void retire(View &v)
    {
        if (v.resources)
            device_.retireForTeardown(std::static_pointer_cast<Object>(std::move(v.resources)));   // (also from the destructor: it must not throw on a lost device)
        v.resources = nullptr;
    }

    void releaseIdle(std::uint32_t except, Clock::time_point now)
    {
        for (auto &entry : views_)
            if (entry.first != except && entry.second.resources && now - entry.second.lastRecord > idle_)
                retire(entry.second);
    }

    void drainReleases()
    {
        std::vector<std::uint32_t> keys;
        {
            const std::lock_guard<std::mutex> lock(pendingLock_);
            keys.swap(pending_);
        }
        for (const std::uint32_t key : keys)
        {
            const auto it = views_.find(key);
            if (it == views_.end())
                continue;
            retire(it->second);
            views_.erase(it);
        }
    }

    DeviceImpl &device_;
    std::wstring dir_;
    HMODULE module_ = nullptr;
    PFun_slShutdown *shutdown_ = nullptr;
    PFun_slSetTagForFrame *setTag_ = nullptr;
    PFun_slSetConstants *setConstants_ = nullptr;
    PFun_slEvaluateFeature *evaluate_ = nullptr;
    PFun_slGetNewFrameToken *token_ = nullptr;
    PFun_slFreeResources *free_ = nullptr;
    using HookPresent = HRESULT(IDXGISwapChain *, UINT, UINT, bool &);
    using HookAfterPresent = HRESULT(UINT);
    HookPresent *hookPresent_ = nullptr;
    HookAfterPresent *hookAfterPresent_ = nullptr;
    std::uint32_t presented_ = 0, issued_ = 0;
    Clock::duration idle_ = std::chrono::seconds(1);
    std::mutex pendingLock_;             // guards pending_, the one thing another thread touches
    std::vector<std::uint32_t> pending_; // keys of released views, erased on the submit thread
    std::uint32_t lastHandle_ = 0;        // the last viewport handle given to a set of resources
    std::map<std::uint32_t, View> views_; // by the caller's view key; each set of resources has a viewport handle of its own (`View::handle`); nodes do not move
};

} // namespace

std::unique_ptr<TemporalUpscaler> makeDlssUpscaler(DeviceImpl &device, const std::string &directory, std::string &why)
{
    auto s = std::make_unique<DlssUpscaler>(device);
    if (!s->init(directory, why))
        return nullptr;
    return s;
}

} // namespace kamata::rhi::d3d12

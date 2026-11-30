// rhi/caps_smoke/main.cpp -- the RHI's capability smoke test: what the renderer needs of a GPU, run on every hardware adapter
// (K3_PLAN section 4, R1a; the GPU rule of the skill kamata-practices: a feature check is run on both vendors).
//
//   kamata_rhi_caps_smoke [--adapter all|<name part>] [--list] [--iterations N] [--draws N] [--debug]
//
// Exit codes: 0 every check that could run passed, 1 a check failed or the device was lost, 77 nothing could run (no hardware
// adapter, or none with shader model 6.6 and resource binding tier 3). Prints a report to stdout. --debug turns the API's debug layer on (an
// error it reports fails the run; its warnings are printed); the timings of a debug run are not the baselines'.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

#include "rhi/caps_smoke/check.h"
#include "rhi/error.h"
#include "rhi/gpu.h"

namespace {

using namespace kamata::rhi;
using namespace kamata::rhi::caps_smoke;

struct Options
{
    std::string adapter = "all";
    bool listOnly = false;
    bool debug = false;
    int iterations = 20;
    int warmup = 3;
    int draws = 300;
};

bool parse(int argc, char **argv, Options &o)
{
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (a == "--list")
            o.listOnly = true;
        else if (a == "--debug")
            o.debug = true;
        else if (a == "--adapter" && hasValue)
            o.adapter = argv[++i];
        else if (a == "--iterations" && hasValue)
            o.iterations = std::atoi(argv[++i]);
        else if (a == "--draws" && hasValue)
            o.draws = std::atoi(argv[++i]);
        else
        {
            std::fprintf(stderr, "usage: kamata_rhi_caps_smoke [--adapter all|<name part>] [--list] [--iterations N] [--draws N] [--debug]\n");
            return false;
        }
    }
    return o.iterations > 0 && o.draws > 0;
}

const char *verdict(const Outcome &o) { return !o.ran ? "SKIP" : o.ok ? "PASS" : "FAIL"; }

void report(const char *what, const Outcome &o)
{
    std::printf("  %s: %s%s%s\n", what, verdict(o), o.note.empty() ? "" : " - ", o.note.c_str());
}

// What the layer said that no submit or wait threw (warnings, and an error stored after the last of them), each distinct text once with how many
// times it came; true when one of them is an error.
bool printDebugMessages(Device &dev)
{
    std::vector<std::pair<std::string, int>> distinct;
    bool error = false;
    for (const DebugMessage &m : dev.takeDebugMessages())
    {
        error = error || m.error || m.clearValueMismatch();   // a pass that clears to another value than its target's is a failure
        const auto same = std::find_if(distinct.begin(), distinct.end(), [&](const auto &d) { return d.first == m.text; });
        if (same == distinct.end())
            distinct.emplace_back(m.text, 1);
        else
            ++same->second;
    }
    for (const auto &d : distinct)
        std::printf("  debug layer (x%d): %s\n", d.second, d.first.c_str());
    return error;
}

// Runs every check on one adapter; the exit code of that adapter (0, 1 or 77).
int runOn(size_t adapter, const Options &opt)
{
    DeviceOptions dopt;
    dopt.adapter = std::to_string(adapter); // a position in Device::adapters()
    dopt.debug = opt.debug;
    std::unique_ptr<Device> dev;
    try
    {
        dev = Device::create(Backend::D3D12, dopt);
    }
    catch (const Error &e)
    {
        const bool unsupported = e.code == kUnsupportedAdapter; // the adapter cannot do what the renderer needs: not a failure
        std::printf("  %s: %s\n", unsupported ? "SKIP" : "ERROR", e.what());
        return unsupported ? 77 : 1;
    }
    const Caps &c = dev->caps();
    std::printf("  %s: ray query %s, stencil reference from the shader %s, timestamp %.1f MHz%s\n", dev->adapterName().c_str(), c.rayQuery ? "yes" : "no", c.shaderStencilRef ? "yes" : "no", double(c.timestampFrequency) / 1e6,
                !opt.debug ? "" : dev->debugLayerActive() ? ", debug layer on" : ", debug layer NOT available");
    if (c.timestampFrequency == 0)
    {
        std::printf("  ERROR: the adapter reports no timestamp frequency (the GPU times would be meaningless)\n");
        return 1;
    }
    int code = 0;
    try
    {
        Harness harness(*dev, opt.warmup, opt.iterations);
        const Outcome formats = checkFormats(*dev), scene = checkScene(harness), indirect = checkIndirectDraws(harness, opt.draws),
                      rays = checkRayQueries(harness), ranges = checkRayRanges(harness);
        report("formats", formats);
        report("renderer-shaped draw (mips, two targets, depth, cull, instance attribute, stencil)", scene);
        report("bindless indirect draws", indirect);
        report("ray queries (BLAS, TLAS, inline query)", rays);
        report("ray query geometry (buffer ranges, per-geometry opaque, refit, compaction)", ranges);
        std::printf("  %-40s %12s %12s %14s %14s\n", "pass", "GPU med ms", "GPU min ms", "CPU rec med us", "CPU rec min us");
        for (const Row &r : harness.rows())
            std::printf("  %-40s %12.4f %12.4f %14.1f %14.1f\n", r.name.c_str(), r.gpuMs.median, r.gpuMs.min, r.cpuUs.median,
                        r.cpuUs.min);
        for (const Outcome *o : {&formats, &scene, &indirect, &rays, &ranges})
            if (o->ran && !o->ok)
                code = 1;
        dev->flush();
        if (printDebugMessages(*dev)) // an error stored after the last submit or wait, which nothing threw
            code = 1;
    }
    catch (const Error &e)
    {
        std::printf("  ERROR: %s%s\n", e.what(), e.deviceLost ? " (the device was lost)" : "");
        printDebugMessages(*dev);
        code = 1;
    }
    return code;
}

std::string lowerCase(std::string s)
{
    for (char &ch : s)
        ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

} // namespace

int main(int argc, char **argv)
{
    Options opt;
    if (!parse(argc, argv, opt))
        return 1;
    std::vector<std::string> adapters;
    try
    {
        adapters = Device::adapters();
    }
    catch (const Error &e)
    {
        std::printf("ERROR: the adapters could not be listed: %s\n", e.what());
        return 1;
    }
    for (size_t i = 0; i < adapters.size(); ++i)
        std::printf("[%zu] %s\n", i, adapters[i].c_str());
    if (opt.listOnly)
        return 0;
    std::vector<size_t> chosen;
    for (size_t i = 0; i < adapters.size(); ++i)
        if (opt.adapter == "all" || lowerCase(adapters[i]).find(lowerCase(opt.adapter)) != std::string::npos)
            chosen.push_back(i);
    if (chosen.empty())
    {
        std::printf("no hardware adapter matches '%s'\n", opt.adapter.c_str());
        return 77;
    }
    int code = 77;
    for (const size_t i : chosen)
    {
        std::printf("adapter [%zu]: %s\n", i, adapters[i].c_str());
        const int c = runOn(i, opt);
        if (c == 1)
            code = 1;
        else if (c == 0 && code == 77)
            code = 0;
    }
    return code;
}

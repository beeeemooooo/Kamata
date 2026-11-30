// rhi/caps_smoke/harness.cpp -- the timing harness of the capability smoke test (see check.h).
#include "rhi/caps_smoke/check.h"

#include <algorithm>
#include <chrono>

namespace kamata::rhi::caps_smoke {
namespace {

Stats statsOf(std::vector<double> v)
{
    Stats s;
    if (v.empty())
        return s;
    std::sort(v.begin(), v.end());
    s.min = v.front();
    s.median = v[v.size() / 2];
    return s;
}

} // namespace

Harness::Harness(Device &device, int warmup, int iterations)
    : dev_(device), stamps_(device.createTimestamps(2)), warmup_(warmup), iters_(iterations)
{
}

void Harness::timed(const char *name, const Pre &pre, const Record &record, const Record &post)
{
    std::vector<double> gpu, cpu;
    for (int i = -warmup_; i < iters_; ++i)
    {
        pre(i);
        CommandList *cl = dev_.begin();
        cl->timestamp(stamps_.get(), 0);
        const auto c0 = std::chrono::steady_clock::now();
        record(*cl, i);
        const auto c1 = std::chrono::steady_clock::now();
        cl->timestamp(stamps_.get(), 1);
        cl->resolveTimestamps(stamps_.get(), 0, 2);
        post(*cl, i);
        dev_.wait(dev_.submit(cl));
        if (i >= 0)
        {
            uint64_t t[2];
            dev_.readTimestamps(*stamps_, 0, 2, t);
            gpu.push_back(double(t[1] - t[0]) * 1000.0 / double(dev_.caps().timestampFrequency));
            cpu.push_back(std::chrono::duration<double, std::micro>(c1 - c0).count());
        }
    }
    rows_.push_back({name, statsOf(gpu), statsOf(cpu)});
}

void Harness::once(const std::function<void(CommandList &)> &record)
{
    CommandList *cl = dev_.begin();
    record(*cl);
    dev_.wait(dev_.submit(cl));
}

} // namespace kamata::rhi::caps_smoke

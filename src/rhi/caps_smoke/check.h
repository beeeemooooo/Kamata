// The capability smoke test's checks (rhi/caps_smoke): what a check returns, and the harness that times a recorded pass with
// GPU timestamps. Each check takes a Device and reports PASS, FAIL or SKIP with a note; nothing here names an API type.
#pragma once

#include <functional>
#include <string>
#include <vector>

#include "rhi/gpu.h"

namespace kamata::rhi::caps_smoke {

struct Outcome
{
    bool ran = false; // false: skipped (the device lacks what the check needs)
    bool ok = true;
    std::string note;
};

struct Stats
{
    double median = 0, min = 0;
};

// The GPU time (ms, from timestamps) and CPU record time (us) of one named pass.
struct Row
{
    std::string name;
    Stats gpuMs, cpuUs;
};

// Runs `record` several times between two timestamps and keeps the timing of each pass.
class Harness
{
public:
    Harness(Device &device, int warmup, int iterations);
    Device &device() { return dev_; }
    const std::vector<Row> &rows() const { return rows_; }

    using Pre = std::function<void(int)>;
    using Record = std::function<void(CommandList &, int)>;
    // `pre(i)` before each iteration, `record(list, i)` timed, `post(list, i)` after the closing timestamps and before submit.
    // The first warmup iterations are not kept.
    void timed(const char *name, const Pre &pre, const Record &record, const Record &post);
    // Records, submits and waits for one list.
    void once(const std::function<void(CommandList &)> &record);

private:
    Device &dev_;
    std::shared_ptr<TimestampSet> stamps_;
    int warmup_, iters_;
    std::vector<Row> rows_;
};

// The checks. A check that needs a feature the device lacks returns a skipped outcome.
Outcome checkFormats(Device &dev);
Outcome checkScene(Harness &harness);
Outcome checkIndirectDraws(Harness &harness, int draws);
Outcome checkRayQueries(Harness &harness);
// Bottom-level structures built from ranges of shared buffers (vertex and index offsets), per-geometry opaque flags, a refit and a compaction.
Outcome checkRayRanges(Harness &harness);

} // namespace kamata::rhi::caps_smoke

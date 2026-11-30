#pragma once
// The frame log's rows as the loop makes them (docs/behaviour/render-present.md 6): a frame's row is known when the frame is submitted (its timing, its CPU times), except
// its GPU time per pass, which the device delivers a few frames later (`Device::takeScopeTimes`, each time tagged with the fence the frame's list was submitted with). The
// collector holds the rows of the frames submitted and not yet finished, adds the scope times to them by fence, and hands a row out when the GPU has finished its list, in the
// order the frames were submitted. It does no I/O and reads no clock; the host's sink writes what it hands out.
//
// A frame is finished when a scope time of its own list or of a later one has come (lists finish in order); a frame with no scope (a blank frame) is therefore finished with
// the next frame that has one. `takeAll` hands out the rest at the end of a run, after the device was flushed and its last times taken.
#include <cstdint>
#include <deque>
#include <vector>

#include "render/present/plan/frame_log.h"
#include "rhi/gpu.h"

namespace kamata::render {

class FrameLogCollector {
 public:
  // A frame was submitted: `row` is its record with everything but the GPU times, `fence` the value `submit` returned for its last list. A frame recorded in several lists (K10 deck pacing) holds its scopes in all of them: its lists
// are the fences from `row.firstFence` (0: only the last) to `fence`, which no other picture's lists share; the scene's scopes of its parts add, and its span covers the lists from the first one's start to the last one's end.
  void submitted(const FrameLogRecord& row, std::uint64_t fence);

  // The GPU time of one scope. A scope whose name is not one of the logged passes is ignored (it still tells that its list is finished).
  void gpuTime(const rhi::ScopeTime& time);

  // The rows whose lists the GPU finished, oldest first.
  std::vector<FrameLogRecord> takeFinished();

  // Every row still held, oldest first: the end of a run.
  std::vector<FrameLogRecord> takeAll();

  std::size_t pending() const { return rows_.size(); }

 private:
  struct Pending {
    FrameLogRecord row;
    std::uint64_t fence = 0;        // the picture's last list
    std::uint64_t firstFence = 0;   // its first (the same for a picture of one list)
    std::uint64_t spanBegin = 0, spanEnd = 0;   // the frame span's first and last stamp on the GPU's clock, once a list has told one
    bool spanSeen = false;
  };
  static void addFrameSpan(Pending& pending, const rhi::ScopeTime& time);
  static void addGpuEnd(Pending& pending, const rhi::ScopeTime& time);
  std::deque<Pending> rows_;
  std::uint64_t finishedUpTo_ = 0;   // the largest fence a scope time has come for
  std::uint64_t lastFence_ = 0;      // the last fence a row was submitted with
};

}  // namespace kamata::render

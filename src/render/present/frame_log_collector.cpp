#include "render/present/frame_log_collector.h"

#include <algorithm>
#include <cstring>

#include "render/pass_names.h"

namespace kamata::render {

namespace {

// The scope each column of the log is the GPU time of, in column order (`LoggedPass`).
const char* scopeOf(LoggedPass pass) {
  switch (pass) {
    case LoggedPass::Scene: return kScenePassName;
    case LoggedPass::Resolve: return kResolvePassName;
    case LoggedPass::Hud: return kHudPassName;
    case LoggedPass::Compose: return kComposePassName;
    case LoggedPass::kCount: break;
  }
  return "";
}

}  // namespace

void FrameLogCollector::submitted(const FrameLogRecord& row, std::uint64_t fence) {
  Pending pending;
  pending.row = row;
  pending.fence = fence;
  pending.firstFence = row.firstFence != 0 && row.firstFence <= fence ? std::max(row.firstFence, lastFence_ + 1) : fence;   // (never the lists of a row before it)
  pending.firstFence = std::min(pending.firstFence, fence);
  lastFence_ = std::max(lastFence_, fence);
  rows_.push_back(pending);
}

// The frame's span is the first list's first stamp to the last list's last, on the GPU's clock; a time that has no stamps (a stand-in's) adds its length. The frame's end on the host's clock is the last list's.
void FrameLogCollector::addFrameSpan(Pending& pending, const rhi::ScopeTime& time) {
  if (time.endNs > time.beginNs) {
    pending.spanBegin = pending.spanSeen ? std::min(pending.spanBegin, time.beginNs) : time.beginNs;
    pending.spanEnd = pending.spanSeen ? std::max(pending.spanEnd, time.endNs) : time.endNs;
    pending.spanSeen = true;
    pending.row.gpuFrameSpanNs = static_cast<std::int64_t>(pending.spanEnd - pending.spanBegin);
  } else {
    pending.row.gpuFrameSpanNs += static_cast<std::int64_t>(time.ns);
  }
}

// The picture's end on the GPU is the latest end of any scope of its lists (the race's last list ends with its frame span; a menu's ends with its own scope, after the scene's lists).
void FrameLogCollector::addGpuEnd(Pending& pending, const rhi::ScopeTime& time) {
  const std::int64_t start = pending.row.pictureStartNs;
  const std::int64_t end = static_cast<std::int64_t>(time.endHostNs);
  if (time.endHostNs == 0 || start <= 0 || end <= start) return;
  pending.row.gpuEndFromStartNs = std::max(pending.row.gpuEndFromStartNs, end - start);
}

void FrameLogCollector::gpuTime(const rhi::ScopeTime& time) {
  finishedUpTo_ = std::max(finishedUpTo_, time.list);
  if (time.name == nullptr) return;
  for (Pending& pending : rows_) {   // the picture whose lists the scope's list is one of: from its first list's fence to its last's
    if (time.list < pending.firstFence || time.list > pending.fence) continue;
    for (std::size_t p = 0; p < kLoggedPassCount; ++p) {
      if (std::strcmp(time.name, scopeOf(static_cast<LoggedPass>(p))) == 0) pending.row.gpuPassNs[p] += static_cast<std::int64_t>(time.ns);
    }
    if (std::strcmp(time.name, kFrameSpanName) == 0) addFrameSpan(pending, time);
    if (std::strcmp(time.name, kPostPassName) == 0) pending.row.gpuPostNs += static_cast<std::int64_t>(time.ns);
    addGpuEnd(pending, time);
    for (std::size_t p = 0; p < kGpuOnlyPassCount; ++p) {
      if (std::strcmp(time.name, gpuOnlyPassName(static_cast<GpuOnlyPass>(p))) == 0) pending.row.gpuExtraNs[p] += static_cast<std::int64_t>(time.ns);
    }
    return;
  }
}

std::vector<FrameLogRecord> FrameLogCollector::takeFinished() {
  std::vector<FrameLogRecord> out;
  while (!rows_.empty() && rows_.front().fence <= finishedUpTo_) {
    out.push_back(rows_.front().row);
    rows_.pop_front();
  }
  return out;
}

std::vector<FrameLogRecord> FrameLogCollector::takeAll() {
  std::vector<FrameLogRecord> out;
  for (const Pending& pending : rows_) out.push_back(pending.row);
  rows_.clear();
  return out;
}

}  // namespace kamata::render

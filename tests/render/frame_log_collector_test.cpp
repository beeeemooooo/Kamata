// The frame log's collector (src/render/present/frame_log_collector.h): a row waits for the GPU's times, which come by fence a few frames after the frame was submitted, and goes
// out in order once its list is finished. No device: the scope times are made here.
#include <array>
#include <cstdint>
#include <cstdio>
#include <string>

#include "check.h"
#include "render/pass_names.h"
#include "render/present/frame_log_collector.h"

using namespace kamata::render;
namespace rhi = kamata::rhi;

namespace {

FrameLogRecord row(std::uint64_t frame) {
  FrameLogRecord r;
  r.frame = frame;
  r.cpuFrameNs = 1000 + static_cast<std::int64_t>(frame);
  return r;
}

rhi::ScopeTime scope(const char* name, std::uint64_t list, std::uint64_t ns) {
  rhi::ScopeTime t;
  t.name = name;
  t.list = list;
  t.ns = ns;
  return t;
}

// A row is not handed out before the GPU finished its list; the times of its scopes are added to the column of the pass of that name, a pass that ran in two scopes adds, and a
// scope of another name is ignored but still says its list is finished. Rows leave in the order the frames were submitted.
void rowsLeaveInOrderOnceTheirListsAreFinished() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);
  collector.submitted(row(1), 20);
  collector.submitted(row(2), 30);
  CHECK(collector.takeFinished().empty() && collector.pending() == 3);

  collector.gpuTime(scope(kScenePassName, 10, 700));
  collector.gpuTime(scope(kComposePassName, 10, 50));
  collector.gpuTime(scope(kComposePassName, 10, 25));      // a second scope of the same pass adds
  collector.gpuTime(scope("something else", 10, 999));     // no column: ignored
  const auto first = collector.takeFinished();
  CHECK(first.size() == 1 && first[0].frame == 0);
  CHECK(first[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 700);
  CHECK(first[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Compose)] == 75);
  CHECK(first[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Resolve)] == 0 && first[0].cpuFrameNs == 1000);
  CHECK(collector.pending() == 2);
}

// K9's passes (frame log version 2) have their own columns, filled from scopes of their names; a frame with none of them has 0 there.
void k9PassesFillTheirOwnColumns() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);
  collector.submitted(row(1), 20);
  collector.gpuTime(scope(kTlasBuildPassName, 10, 90));
  collector.gpuTime(scope(kRtShadowsPassName, 10, 400));
  collector.gpuTime(scope(kRtShadowsPassName, 10, 100));
  collector.gpuTime(scope(kAntiAliasingPassName, 10, 30));
  collector.gpuTime(scope(kScenePassName, 20, 700));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 2);
  if (out.size() != 2) return;
  CHECK(out[0].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::TlasBuild)] == 90 && out[0].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::RtShadows)] == 500);
  CHECK(out[0].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::AntiAliasing)] == 30 && out[0].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::RtReflections)] == 0);
  const std::array<std::int64_t, kGpuOnlyPassCount> none{};
  CHECK(out[1].gpuExtraNs == none && out[1].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 700);
  CHECK(std::string(gpuOnlyPassName(GpuOnlyPass::TlasBuild)) == kTlasBuildPassName && std::string(gpuOnlyPassName(GpuOnlyPass::AntiAliasing)) == kAntiAliasingPassName);
}

// A frame with no scope (a blank picture) is finished when a later list is: lists finish in order. The rows of the frames after it wait.
void aFrameWithNoScopeIsFinishedWithTheNextOne() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);   // blank: no scope will ever come for fence 10
  collector.submitted(row(1), 20);
  collector.submitted(row(2), 30);
  collector.gpuTime(scope(kResolvePassName, 20, 300));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 2 && out[0].frame == 0 && out[1].frame == 1);
  CHECK(out[1].gpuPassNs[static_cast<std::size_t>(LoggedPass::Resolve)] == 300);
  CHECK(collector.pending() == 1);
}

// At the end of a run what is left goes out, in order, with the times it has; a time for a list no row holds changes nothing.
void theEndOfARunHandsOutTheRest() {
  FrameLogCollector collector;
  collector.submitted(row(5), 10);
  collector.submitted(row(6), 20);
  collector.gpuTime(scope(kScenePassName, 99, 1));   // no row has fence 99 (and it says every list up to it is finished)
  CHECK(collector.takeFinished().size() == 2);
  collector.submitted(row(7), 100);
  const auto rest = collector.takeAll();
  CHECK(rest.size() == 1 && rest[0].frame == 7 && collector.pending() == 0 && collector.takeAll().empty());
}

// A scope with its stamps (the device's clock, nanoseconds) and where its end is on the host's clock (0: unknown).
rhi::ScopeTime stamped(const char* name, std::uint64_t list, std::uint64_t beginNs, std::uint64_t endNs, std::uint64_t endHostNs = 0) {
  rhi::ScopeTime t = scope(name, list, endNs - beginNs);
  t.beginNs = beginNs;
  t.endNs = endNs;
  t.endHostNs = endHostNs;
  return t;
}

// K10 deck pacing: a picture recorded in three lists (fences 21 to 23) is one row. The scene scope of each list adds to its column; its span runs from the first list's first stamp to the last list's last (the GPU's
// idle time between the lists is in it); the time from the picture's start to the GPU's end is the last list's end on the host's clock less the start. A list that is no picture's (15) is no row's.
void aPictureInPartsIsOneRow() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);
  FrameLogRecord parted = row(1);
  parted.firstFence = 21;
  parted.pictureStartNs = 1'000'000;
  collector.submitted(parted, 23);
  collector.submitted(row(2), 30);
  collector.gpuTime(stamped(kFrameSpanName, 10, 1000, 1100));
  collector.gpuTime(scope(kAntiAliasingPassName, 15, 77));   // a warm-up list between pictures: no row's
  collector.gpuTime(stamped(kFrameSpanName, 21, 5000, 5400));
  collector.gpuTime(stamped(kScenePassName, 21, 5010, 5390));
  collector.gpuTime(stamped(kFrameSpanName, 22, 6000, 6400));
  collector.gpuTime(stamped(kScenePassName, 22, 6010, 6310));
  collector.gpuTime(stamped(kFrameSpanName, 23, 7000, 7500, 9'000'000));
  collector.gpuTime(stamped(kScenePassName, 23, 7010, 7110));
  collector.gpuTime(stamped(kResolvePassName, 23, 7120, 7320));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 2 && collector.pending() == 1);
  if (out.size() != 2) return;
  const std::size_t scene = static_cast<std::size_t>(LoggedPass::Scene);
  CHECK(out[0].frame == 0 && out[0].gpuFrameSpanNs == 100 && out[0].gpuPassNs[scene] == 0 && out[0].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::AntiAliasing)] == 0);   // one list: its own length
  CHECK(out[1].frame == 1 && out[1].gpuPassNs[scene] == 380 + 300 + 100 && out[1].gpuPassNs[static_cast<std::size_t>(LoggedPass::Resolve)] == 200);
  CHECK(out[1].gpuFrameSpanNs == 7500 - 5000);
  CHECK(out[1].gpuEndFromStartNs == 9'000'000 - 1'000'000 && out[0].gpuEndFromStartNs == 0);   // (row 0 has no start and no host time)
}

// The time to the GPU's end is made only from honest figures: not without the device's host time, not without the picture's start, and never from a start that is after the end.
void theGpuEndIsNotInventedFromNothing() {
  FrameLogCollector collector;
  FrameLogRecord noHost = row(0), noStart = row(1), late = row(2);
  noHost.pictureStartNs = 500;
  noStart.pictureStartNs = 0;
  late.pictureStartNs = 5000;
  collector.submitted(noHost, 10);
  collector.submitted(noStart, 20);
  collector.submitted(late, 30);
  collector.gpuTime(stamped(kFrameSpanName, 10, 100, 200, 0));
  collector.gpuTime(stamped(kFrameSpanName, 20, 100, 200, 1000));
  collector.gpuTime(stamped(kFrameSpanName, 30, 100, 200, 4000));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 3 && out[0].gpuEndFromStartNs == 0 && out[1].gpuEndFromStartNs == 0 && out[2].gpuEndFromStartNs == 0);
}

// A row's first fence never reaches back into the row before it (a stale value from the sink must not take another picture's lists).
void aFirstFenceStaysAfterThePictureBefore() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);
  FrameLogRecord stale = row(1);
  stale.firstFence = 3;
  collector.submitted(stale, 20);
  collector.gpuTime(scope(kScenePassName, 10, 5));
  collector.gpuTime(scope(kScenePassName, 20, 7));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 2 && out[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 5 && out[1].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 7);
}

// A pause menu drawn over a race picture recorded in parts (lists 21 to 23) is its own row, reported with no first fence: the row is its list 30 alone, and the race picture's lists, which no row holds, add to nothing,
// whatever their scope names. The same row with a first fence (a picture of its own lists) takes them.
void aRangeHoldsOnlyItsOwnLists() {
  FrameLogCollector collector;
  collector.submitted(row(0), 10);
  collector.submitted(row(1), 30);   // the overlay: no first fence
  collector.gpuTime(scope(kScenePassName, 21, 400));    // the race picture's parts: no row's
  collector.gpuTime(scope(kScenePassName, 22, 300));
  collector.gpuTime(scope(kAntiAliasingPassName, 23, 50));
  collector.gpuTime(stamped(kFrameSpanName, 23, 7000, 7500));
  collector.gpuTime(scope(kScenePassName, 30, 20));     // the menu's own list
  const auto out = collector.takeFinished();
  CHECK(out.size() == 2);
  if (out.size() != 2) return;
  const std::size_t scene = static_cast<std::size_t>(LoggedPass::Scene);
  CHECK(out[1].gpuPassNs[scene] == 20 && out[1].gpuFrameSpanNs == 0 && out[1].gpuExtraNs[static_cast<std::size_t>(GpuOnlyPass::AntiAliasing)] == 0);
  CHECK(out[0].gpuPassNs[scene] == 0);
}

// A menu's picture with a 3D scene: the scene's list (40, with its scene scope and frame span) and the menu's own list (41, whose scope is not a logged pass) are one row from the scene's first fence to the menu's. The scene
// is in the scene column, and the picture ends when the menu's list does.
void aMenuPictureEndsWithItsOwnList() {
  FrameLogCollector collector;
  FrameLogRecord menu = row(0);
  menu.firstFence = 40;
  menu.pictureStartNs = 1'000'000;
  collector.submitted(menu, 41);
  collector.gpuTime(stamped(kFrameSpanName, 40, 5000, 5400, 3'000'000));
  collector.gpuTime(stamped(kScenePassName, 40, 5010, 5390, 2'990'000));
  collector.gpuTime(stamped(kMenuPassName, 41, 5500, 5600, 3'500'000));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 1 && out[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 380 && out[0].gpuFrameSpanNs == 400 && out[0].gpuEndFromStartNs == 3'500'000 - 1'000'000);
}

// K10 cinematic parts: a picture of an early list (the pre-grade layer's), the scene's parts and the last list with the post passes' scope: the post scope is its own column, and the other columns do not hold it.
void thePostPassesHaveTheirOwnColumn() {
  FrameLogCollector collector;
  FrameLogRecord cinematic = row(0);
  cinematic.firstFence = 50;
  collector.submitted(cinematic, 52);
  collector.gpuTime(stamped(kHudPassName, 50, 1000, 1430));
  collector.gpuTime(stamped(kScenePassName, 51, 2000, 5000));
  collector.gpuTime(stamped(kPostPassName, 52, 5100, 7300));
  collector.gpuTime(stamped(kResolvePassName, 52, 7300, 7400));
  const auto out = collector.takeFinished();
  CHECK(out.size() == 1 && out[0].gpuPostNs == 2200 && out[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Hud)] == 430 && out[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Scene)] == 3000 &&
        out[0].gpuPassNs[static_cast<std::size_t>(LoggedPass::Resolve)] == 100);
}

}  // namespace

// One suite of a merged test executable: its runner's main calls it (tests/suite_runner.h).
int runFrameLogCollectorUnit() {
  aMenuPictureEndsWithItsOwnList();
  aRangeHoldsOnlyItsOwnLists();
  aPictureInPartsIsOneRow();
  theGpuEndIsNotInventedFromNothing();
  aFirstFenceStaysAfterThePictureBefore();
  rowsLeaveInOrderOnceTheirListsAreFinished();
  k9PassesFillTheirOwnColumns();
  aFrameWithNoScopeIsFinishedWithTheNextOne();
  theEndOfARunHandsOutTheRest();
  thePostPassesHaveTheirOwnColumn();
  if (g_failures == 0) std::printf("all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

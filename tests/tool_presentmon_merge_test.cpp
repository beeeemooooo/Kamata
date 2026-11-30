// PresentMon's capture merged into a frame log (tools/kamatatool/commands/presentmon_merge.h): made-up captures in the 1.x metrics format, no PresentMon and no display. Each case
// protects one way a run's pacing could be misjudged: a time converted wrongly, a frame the display never showed counted as shown, rows of two runs or two swap chains paired.
// The header below is PresentMon 1.x's column set as documented, not yet a real capture's (the first display run checks it).
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "render/present/plan/frame_gates.h"
#include "commands/presentmon_merge.h"

using namespace kamata::render;
using namespace kamata::tool;

int g_failures = 0;

namespace {

constexpr const char* kHeader =
    "Application,ProcessID,SwapChainAddress,Runtime,SyncInterval,PresentFlags,AllowsTearing,PresentMode,Dropped,TimeInSeconds,QPCTime,msBetweenPresents,msInPresentAPI,"
    "msBetweenDisplayChange,msUntilRenderComplete,msUntilDisplayed\n";

// One row: `dropped` 0 or 1, the counter reading, then the two times as written.
std::string row(const char* app, int pid, const char* chain, int dropped, std::int64_t qpc, const char* between, const char* until) {
  return std::string(app) + "," + std::to_string(pid) + "," + chain + ",DXGI,1,0,0,Hardware: Independent Flip," + std::to_string(dropped) + ",0.0," + std::to_string(qpc) + ",4.0,0.1," + between +
         ",1.0," + until + "\n";
}

// A capture of kamata.exe at 240 Hz (a display interval of 4.1667 ms) with one present the display never showed and another program's present in between.
std::string capture() {
  return std::string(kHeader) + row("kamata.exe", 100, "0xA", 0, 100000000, "NA", "4.0") + row("other.exe", 200, "0xB", 0, 100010000, "4.1", "3.0") +
         row("kamata.exe", 100, "0xA", 0, 100041667, "4.1667", "4.0") + row("kamata.exe", 100, "0xA", 1, 100083334, "NA", "NA") + row("kamata.exe", 100, "0xA", 0, 100125000, "8.3333", "4.1");
}

// The frame log of such a run: rows predicted close to their presents (the log's clock is the capture's).
std::vector<FrameLogRecord> logOf(std::size_t rows, std::int64_t firstPredictedNs) {
  std::vector<FrameLogRecord> log(rows);
  for (std::size_t i = 0; i < rows; ++i) {
    log[i].frame = i;
    log[i].predictedDisplayNs = firstPredictedNs + static_cast<std::int64_t>(i) * 4'166'667;
  }
  return log;
}

PresentFilter kamataFilter() { return {"kamata.exe", 0}; }

}  // namespace

int main() {
  // The counter's ticks become nanoseconds exactly (10 MHz: a tick is 100 ns) and the application filter drops the other program's presents.
  const auto parsed = parsePresentMon(capture(), 10'000'000, kamataFilter());
  CHECK(parsed.ok() && parsed.value.size() == 4);
  if (!parsed.ok() || parsed.value.size() != 4) return 1;
  const std::vector<PresentRow>& rows = parsed.value;
  CHECK(rows[0].startNs == 10'000'000'000 && rows[0].untilDisplayedNs == 4'000'000 && rows[0].displayed);
  CHECK(rows[0].betweenDisplayNs == 0);   // the first shown frame has no interval ("NA"): shown, interval 0
  CHECK(rows[1].startNs == 10'004'166'700 && rows[1].betweenDisplayNs == 4'166'700);
  CHECK(!rows[2].displayed && rows[2].untilDisplayedNs == 0);   // the "NA" times of a present never shown are not read
  CHECK(!parsePresentMon(capture(), 10'000'000, {}).ok());   // no filter: two programs' swap chains are in it, and a frame log is one swap chain's

  // A counter reading that is not a whole number of seconds converts by its remainder: 123,456,789 ticks of 10 MHz is 12.3456789 s.
  const auto odd = parsePresentMon(std::string(kHeader) + row("kamata.exe", 1, "0xA", 0, 123456789, "4.0", "4.0"), 10'000'000, kamataFilter());
  CHECK(odd.ok() && odd.value[0].startNs == 12'345'678'900);
  // Milliseconds round half up at the seventh digit and are exact before it.
  const auto ms = parsePresentMon(std::string(kHeader) + row("kamata.exe", 1, "0xA", 0, 1, "0.0000005", "16.6666666"), 10'000'000, kamataFilter());
  CHECK(ms.ok() && ms.value[0].betweenDisplayNs == 1 && ms.value[0].untilDisplayedNs == 16'666'667);
  // A counter reading beyond what a frame log holds is refused with its line.
  const auto huge = parsePresentMon(std::string(kHeader) + row("kamata.exe", 1, "0xA", 0, 9'000'000'000'000'000'000, "4.0", "4.0"), 1'000'000, kamataFilter());
  CHECK(!huge.ok() && huge.error.find("line 2") != std::string::npos);

  // Quoted fields: an application name with a comma and a quote does not shift the columns, and CRLF line ends read.
  std::string quoted = kHeader;
  quoted += "\"my,app \"\"x\"\".exe\",100,0xA,DXGI,1,0,0,Hardware,0,0.0,100000000,4.0,0.1,4.0,1.0,4.0\r\n";
  const auto q = parsePresentMon(quoted, 10'000'000, {"my,app \"x\".exe", 0});
  CHECK(q.ok() && q.value.size() == 1);
  std::string crlf = capture();
  for (std::size_t at = crlf.find('\n'); at != std::string::npos; at = crlf.find('\n', at + 2)) crlf.insert(at, "\r");
  CHECK(parsePresentMon(crlf, 10'000'000, kamataFilter()).value.size() == 4);

  // A displayed row whose time to the display is "NA" (a present still pending at the capture's end) is counted as not shown, not a failure.
  const auto pending = parsePresentMon(std::string(kHeader) + row("kamata.exe", 1, "0xA", 0, 100, "4.0", "NA"), 10'000'000, kamataFilter());
  CHECK(pending.ok() && !pending.value[0].displayed);

  // The process filter keeps one program instance; two swap chains of what is kept are refused, naming them.
  const std::string twoRuns = std::string(kHeader) + row("kamata.exe", 100, "0xA", 0, 100000000, "NA", "4.0") + row("kamata.exe", 300, "0xC", 0, 100000000, "NA", "4.0");
  CHECK(parsePresentMon(twoRuns, 10'000'000, {"kamata.exe", 300}).value.size() == 1);
  const auto chains = parsePresentMon(twoRuns, 10'000'000, kamataFilter());
  CHECK(!chains.ok() && chains.error.find("0xA") != std::string::npos && chains.error.find("0xC") != std::string::npos);

  // Merged: the actual time is the call plus the time until display; a frame the display never showed counts as dropped and has no times.
  std::vector<FrameLogRecord> log = logOf(4, 10'000'000'000);
  const auto merged = mergePresents(log, rows);
  CHECK(merged.ok() && merged.value.matched == 4 && merged.value.notDisplayed == 1 && merged.value.surplusPresents == 0);
  CHECK(log[0].actualDisplayNs == 10'004'000'000 && log[1].actualDisplayNs == 10'008'166'700 && log[1].displayIntervalNs == 4'166'700);
  CHECK(log[2].actualDisplayNs == 0 && log[2].dropped == 1 && log[2].displayIntervalNs == 0);
  CHECK(log[3].displayIntervalNs == 8'333'300);   // the display skipped a flip: twice the period

  // A shorter log takes the first presents and ignores the rest, said so; a capture with fewer presents than the log is another run and is refused.
  std::vector<FrameLogRecord> shorter = logOf(2, 10'000'000'000);
  CHECK(mergePresents(shorter, rows).value.surplusPresents == 2);
  std::vector<FrameLogRecord> longer = logOf(5, 10'000'000'000);   // one row more than the capture has presents: its last frame, which the capture ended before
  const auto tail = mergePresents(longer, rows);
  CHECK(tail.ok() && tail.value.missingTail == 1 && longer[4].actualDisplayNs == 0 && longer[3].displayIntervalNs == 8'333'300);
  std::vector<FrameLogRecord> muchLonger = logOf(8, 10'000'000'000);   // more than the tail the capture may lack: another run
  const auto refused = mergePresents(muchLonger, rows);
  CHECK(!refused.ok() && refused.error.find("same run") != std::string::npos);
  // A capture that starts long before the log's first prediction (another run's presents in front, or a wrong counter frequency) is refused by the plausibility bound, with the offset.
  std::vector<FrameLogRecord> later = logOf(4, 20'000'000'000);
  const auto far = mergePresents(later, rows);
  CHECK(!far.ok() && far.error.find("not of the same run") != std::string::npos && far.error.find("-10000 ms") != std::string::npos);

  // The merged log is what `perf` reads: at the display's period the 8.33 ms interval is a refresh multiple and the pacing gate passes; a log with an interval that is not one fails it.
  FrameLimits limits;
  limits.refreshPeriodNs = 4'166'700;
  const auto gate = [&](const std::vector<FrameLogRecord>& records) {
    for (const GateResult& g : analyzeFrameLog(records, limits).gates)
      if (g.name == "pacing") return g.state;
    return GateState::Skipped;
  };
  CHECK(gate(log) == GateState::Passed);
  std::vector<FrameLogRecord> uneven = log;
  uneven[3].displayIntervalNs = 6'000'000;   // between one and two periods: not a refresh multiple
  CHECK(gate(uneven) == GateState::Failed);

  // What is not a capture of this format is refused with the column it lacks or the line that does not read.
  const auto v2 = parsePresentMon("Application,CPUStartQPC,MsBetweenDisplayChange\nkamata.exe,1,2\n", 10'000'000, {});
  CHECK(!v2.ok() && v2.error.find("--v1_metrics") != std::string::npos);
  CHECK(!parsePresentMon("", 10'000'000, {}).ok());
  CHECK(!parsePresentMon(std::string(kHeader) + "kamata.exe,1,0xA,DXGI,1,0,0,Hardware,0,0.0\n", 10'000'000, {}).ok());   // too few fields
  CHECK(!parsePresentMon(std::string(kHeader) + row("kamata.exe", 1, "0xA", 0, 100, "x", "4.0"), 10'000'000, {}).ok());   // not a time
  CHECK(!parsePresentMon(capture(), 0, {}).ok());
  CHECK(!parsePresentMon(capture(), 10'000'000, {"kamata.exe", 5}).ok() || parsePresentMon(capture(), 10'000'000, {"kamata.exe", 5}).value.empty());
  CHECK(parsePresentMon(std::string("\xEF\xBB\xBF") + capture(), 10'000'000, kamataFilter()).ok());   // a byte-order mark
  return g_failures == 0 ? 0 : 1;
}

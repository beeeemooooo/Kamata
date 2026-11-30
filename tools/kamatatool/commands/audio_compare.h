#pragma once
// The measure of docs/behaviour/audio-compare.md: two stereo signals cut into windows of ticks, each window aligned by cross-correlation and compared by level, left and right apart,
// as a whole and in octave bands (the oracle's levels are taken on the window moved to the window's own lag). Pure functions over samples: no file, no clock. The tool's command reads the files and prints the report.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "audio/timing.h"

namespace kamata::tool {

constexpr std::size_t kOctaveBands = 10;   // 31.5 Hz to 16 kHz, centres at 31.5 x 2^i
constexpr std::size_t kR4OffsetRow = 2512;  // the row of the oracle's tick table that is Kamata's tick 0 in r4 (docs/behaviour/audio-compare.md 2.1)
constexpr std::size_t kBandsInBar = 9;     // the last (16 kHz, the top octave) is reported outside the bar

struct StereoSignal {
  std::vector<float> left, right;   // full scale 1.0
  std::size_t frames() const { return left.size(); }
};

struct CompareSettings {
  std::uint32_t sampleRate = audio::kSampleRate;
  std::uint32_t framesPerTick = audio::kFramesPerTick;   // Kamata's
  std::uint32_t windowTicks = 60;
  std::uint32_t searchFrames = 2400;      // the lag search, either way
  double floorDb = -50.0;
  double toleranceDb = 0.5;
  double passFraction = 0.95;
  double unreliablePeak = 0.3;            // a normalised correlation peak below this gives no lag
  std::size_t firstWindow = 0;
  std::size_t lastWindow = SIZE_MAX;      // inclusive
};

// The levels of one channel of one window in dBFS: the whole band, then the octave bands. Silence is `kSilenceDb`.
constexpr double kSilenceDb = -200.0;
struct ChannelLevels {
  double whole = kSilenceDb;
  std::array<double, kOctaveBands> bands{};
};

struct WindowResult {
  std::size_t index = 0;
  std::size_t firstTick = 0;              // Kamata's, within the replay
  bool lagKnown = false;
  int lag = 0;                            // frames, positive: Kamata's content is later than the oracle's
  double peak = 0.0;                      // the normalised correlation at the lag; the oracle's levels are those of the frames at the lag
  std::array<ChannelLevels, 2> kamata, oracle;   // left, right
};

// The quantities the bar is held on: for each channel the whole band and the bands.
struct QuantityResult {
  std::size_t channel = 0;                // 0 left, 1 right
  int band = -1;                          // -1 the whole band
  bool inBar = true;
  std::size_t counted = 0, passed = 0;
  std::vector<std::size_t> passing, failing;   // indices into `windows` of every counted window that passed, and that failed, in window order
  std::vector<std::size_t> worst;         // indices into `windows`, largest |delta| first, at most ten, of the counted windows that failed
  bool holds(double fraction) const { return counted != 0 && static_cast<double>(passed) >= fraction * static_cast<double>(counted); }
};

struct LagSummary {
  std::size_t reliable = 0;
  int first = 0, last = 0, smallest = 0, largest = 0, median = 0;
  double slope = 0.0;                     // least squares over the reliable windows, frames a window
};

struct Comparison {
  std::vector<WindowResult> windows;
  std::vector<QuantityResult> quantities;
  LagSummary lag;
  bool barHolds = false;                  // every quantity in the bar holds
};

// `oracleStart[k]` is the nominal oracle frame of Kamata's tick k, for k = 0 to the number of ticks (one more than the ticks: the end of the last). Windows are `windowTicks` long; only
// complete windows (in Kamata's signal and in the table) are made.
Comparison compareSignals(const StereoSignal& kamata, const StereoSignal& oracle, const std::vector<double>& oracleStart, const CompareSettings& settings);

// The pieces, exposed for the tests.
// The level in dBFS of the mean square `ms`.
double levelDb(double meanSquare);
// The levels of the frames [begin, end) of `signal`'s channel.
ChannelLevels measureLevels(const std::vector<float>& channel, std::size_t begin, std::size_t end, std::uint32_t sampleRate);
// The lag of `kamata`'s frames [kBegin, kBegin + length) against the oracle's mono around `oBegin`: found in `search` frames either way; false when either side is silent.
bool findLag(const std::vector<float>& kamataMono, std::size_t kBegin, const std::vector<float>& oracleMono, std::size_t oBegin, std::size_t length, std::uint32_t search, int& lag, double& peak);

// The nominal oracle frame of the start of each of Kamata's ticks 0 to `ticks` (the last is the end of the last tick), from the oracle's third column (the count of field starts at each row,
// docs/behaviour/audio-compare.md 2.3): row `offsetRow + k` (counted from 1) is Kamata's tick k; `starts[n - 1]` is row n's. A row past the table is the end of the file.
std::vector<double> mapByFieldStarts(const std::vector<std::uint64_t>& starts, std::size_t oracleFrames, std::size_t offsetRow, std::size_t ticks);
// The same when there is no table: the oracle's `rows` ticks are taken as equal.
std::vector<double> mapUniform(std::size_t rows, std::size_t oracleFrames, std::size_t offsetRow, std::size_t ticks);

}  // namespace kamata::tool

#include "commands/audio_compare.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>

namespace kamata::tool {
namespace {

using Cx = std::complex<double>;

constexpr double kPi = 3.14159265358979323846;
constexpr double kFirstCentre = 31.5;

std::size_t nextPowerOfTwo(std::size_t n) {
  std::size_t p = 1;
  while (p < n) p <<= 1;
  return p;
}

// In-place radix-2 transform of a power-of-two length; the inverse is not scaled.
void fft(std::vector<Cx>& a, bool inverse) {
  const std::size_t n = a.size();
  for (std::size_t i = 1, j = 0; i < n; ++i) {
    std::size_t bit = n >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(a[i], a[j]);
  }
  for (std::size_t len = 2; len <= n; len <<= 1) {
    const double angle = 2.0 * kPi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
    const Cx step(std::cos(angle), std::sin(angle));
    for (std::size_t i = 0; i < n; i += len) {
      Cx w(1.0, 0.0);
      for (std::size_t k = 0; k < len / 2; ++k) {
        const Cx u = a[i + k], v = a[i + k + len / 2] * w;
        a[i + k] = u + v;
        a[i + k + len / 2] = u - v;
        w *= step;
      }
    }
  }
}

double sampleAt(const std::vector<float>& v, long long at) { return at < 0 || at >= static_cast<long long>(v.size()) ? 0.0 : static_cast<double>(v[static_cast<std::size_t>(at)]); }

std::vector<float> monoOf(const StereoSignal& s) {
  std::vector<float> m(s.frames());
  for (std::size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (s.left[i] + s.right[i]);
  return m;
}

// The band's edges in Hz; the last reaches the Nyquist frequency.
void bandEdges(std::size_t band, double& lo, double& hi) {
  const double centre = kFirstCentre * std::pow(2.0, static_cast<double>(band));
  lo = centre / std::sqrt(2.0);
  hi = band + 1 == kOctaveBands ? 1e9 : centre * std::sqrt(2.0);
}

}  // namespace

double levelDb(double meanSquare) { return meanSquare <= 1e-20 ? kSilenceDb : 10.0 * std::log10(meanSquare); }

ChannelLevels measureLevels(const std::vector<float>& channel, std::size_t begin, std::size_t end, std::uint32_t sampleRate) {
  ChannelLevels out;
  out.bands.fill(kSilenceDb);
  if (end <= begin || end > channel.size()) return out;
  const std::size_t n = end - begin;
  double sum = 0.0;
  for (std::size_t i = begin; i < end; ++i) sum += static_cast<double>(channel[i]) * static_cast<double>(channel[i]);
  out.whole = levelDb(sum / static_cast<double>(n));

  const std::size_t size = nextPowerOfTwo(n);
  std::vector<Cx> a(size);
  double windowPower = 0.0;
  for (std::size_t i = 0; i < n; ++i) {
    const double w = 0.5 * (1.0 - std::cos(2.0 * kPi * static_cast<double>(i) / static_cast<double>(n)));
    a[i] = Cx(w * static_cast<double>(channel[begin + i]), 0.0);
    windowPower += w * w;
  }
  fft(a, false);
  std::array<double, kOctaveBands> power{};
  const double binHz = static_cast<double>(sampleRate) / static_cast<double>(size);
  for (std::size_t k = 1; k <= size / 2; ++k) {
    const double f = static_cast<double>(k) * binHz;
    const double weight = k == size / 2 ? 1.0 : 2.0;
    for (std::size_t b = 0; b < kOctaveBands; ++b) {
      double lo = 0.0, hi = 0.0;
      bandEdges(b, lo, hi);
      if (f >= lo && f < hi) {
        power[b] += weight * std::norm(a[k]);
        break;
      }
    }
  }
  for (std::size_t b = 0; b < kOctaveBands; ++b) out.bands[b] = levelDb(power[b] / (static_cast<double>(size) * windowPower));
  return out;
}

bool findLag(const std::vector<float>& kamataMono, std::size_t kBegin, const std::vector<float>& oracleMono, std::size_t oBegin, std::size_t length, std::uint32_t search, int& lag, double& peak) {
  const std::size_t xLen = length + 2 * static_cast<std::size_t>(search);
  const std::size_t size = nextPowerOfTwo(xLen + length);
  std::vector<Cx> x(size), y(size);
  std::vector<double> xx(xLen + 1, 0.0);
  const long long xStart = static_cast<long long>(oBegin) - static_cast<long long>(search);
  for (std::size_t i = 0; i < xLen; ++i) {
    const double v = sampleAt(oracleMono, xStart + static_cast<long long>(i));
    x[i] = Cx(v, 0.0);
    xx[i + 1] = xx[i] + v * v;
  }
  double yy = 0.0;
  for (std::size_t j = 0; j < length; ++j) {
    const double v = sampleAt(kamataMono, static_cast<long long>(kBegin + j));
    y[j] = Cx(v, 0.0);
    yy += v * v;
  }
  if (yy <= 0.0 || xx[xLen] <= 0.0) return false;
  fft(x, false);
  fft(y, false);
  for (std::size_t i = 0; i < size; ++i) x[i] *= std::conj(y[i]);
  fft(x, true);
  std::size_t best = 0;
  double bestValue = -1e300;
  for (std::size_t k = 0; k <= 2 * static_cast<std::size_t>(search); ++k) {
    if (x[k].real() > bestValue) {
      bestValue = x[k].real();
      best = k;
    }
  }
  const double ex = xx[best + length] - xx[best];
  if (ex <= 0.0) return false;
  lag = static_cast<int>(search) - static_cast<int>(best);
  peak = bestValue / static_cast<double>(size) / std::sqrt(ex * yy);
  return true;
}

Comparison compareSignals(const StereoSignal& kamata, const StereoSignal& oracle, const std::vector<double>& oracleStart, const CompareSettings& s) {
  Comparison out;
  const std::size_t ticks = oracleStart.empty() ? 0 : oracleStart.size() - 1;
  const std::vector<float> kamataMono = monoOf(kamata), oracleMono = monoOf(oracle);
  const std::size_t windowFrames = static_cast<std::size_t>(s.framesPerTick) * s.windowTicks;
  for (std::size_t w = s.firstWindow; w <= s.lastWindow; ++w) {
    const std::size_t firstTick = w * s.windowTicks;
    if (s.windowTicks == 0 || firstTick + s.windowTicks > ticks) break;
    const std::size_t kBegin = static_cast<std::size_t>(s.framesPerTick) * firstTick, kEnd = kBegin + windowFrames;
    const long long oBeginSigned = std::llround(oracleStart[firstTick]), oEndSigned = std::llround(oracleStart[firstTick + s.windowTicks]);
    if (kEnd > kamata.frames() || oBeginSigned < 0 || oEndSigned <= oBeginSigned || static_cast<std::size_t>(oEndSigned) > oracle.frames()) break;
    const std::size_t oBegin = static_cast<std::size_t>(oBeginSigned), oEnd = static_cast<std::size_t>(oEndSigned);

    WindowResult r;
    r.index = w;
    r.firstTick = firstTick;
    r.kamata[0] = measureLevels(kamata.left, kBegin, kEnd, s.sampleRate);
    r.kamata[1] = measureLevels(kamata.right, kBegin, kEnd, s.sampleRate);
    // The lag is searched on the nominal oracle window, then the oracle's levels are measured on the window moved to that lag (audio-compare.md 3.2): the oracle's frames that hold the
    // content of Kamata's window start at oBegin - lag. A window with no reliable lag keeps the nominal frames; a moved window that leaves the file keeps them too.
    const std::size_t oracleLength = oEnd - oBegin;
    std::size_t levelBegin = oBegin;
    if (std::max(measureLevels(oracle.left, oBegin, oEnd, s.sampleRate).whole, measureLevels(oracle.right, oBegin, oEnd, s.sampleRate).whole) >= s.floorDb) {
      int lag = 0;
      double peak = 0.0;
      if (findLag(kamataMono, kBegin, oracleMono, oBegin, std::min(windowFrames, oracleLength), s.searchFrames, lag, peak)) {
        r.peak = peak;
        r.lagKnown = peak >= s.unreliablePeak;
        r.lag = lag;
        const long long moved = static_cast<long long>(oBegin) - lag;
        if (r.lagKnown && moved >= 0 && static_cast<std::size_t>(moved) + oracleLength <= oracle.frames()) levelBegin = static_cast<std::size_t>(moved);
      }
    }
    r.oracle[0] = measureLevels(oracle.left, levelBegin, levelBegin + oracleLength, s.sampleRate);
    r.oracle[1] = measureLevels(oracle.right, levelBegin, levelBegin + oracleLength, s.sampleRate);
    out.windows.push_back(r);
  }

  for (std::size_t channel = 0; channel < 2; ++channel) {
    for (int band = -1; band < static_cast<int>(kOctaveBands); ++band) {
      QuantityResult q;
      q.channel = channel;
      q.band = band;
      q.inBar = band < static_cast<int>(kBandsInBar);
      std::vector<std::pair<double, std::size_t>> failing;
      const auto levelOf = [band](const ChannelLevels& c) { return band < 0 ? c.whole : c.bands[static_cast<std::size_t>(band)]; };
      for (std::size_t i = 0; i < out.windows.size(); ++i) {
        const double o = levelOf(out.windows[i].oracle[channel]), k = levelOf(out.windows[i].kamata[channel]);
        if (o < s.floorDb) continue;
        ++q.counted;
        const double delta = std::fabs(k - o);
        if (delta <= s.toleranceDb) {
          ++q.passed;
          q.passing.push_back(i);
        } else {
          failing.emplace_back(delta, i);
          q.failing.push_back(i);
        }
      }
      std::stable_sort(failing.begin(), failing.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
      for (std::size_t i = 0; i < failing.size() && i < 10; ++i) q.worst.push_back(failing[i].second);
      out.quantities.push_back(std::move(q));
    }
  }
  std::size_t anyCounted = 0;
  out.barHolds = true;
  for (const QuantityResult& q : out.quantities) {
    if (!q.inBar || q.counted == 0) continue;
    ++anyCounted;
    if (!q.holds(s.passFraction)) out.barHolds = false;
  }
  if (anyCounted == 0) out.barHolds = false;

  std::vector<int> lags;
  double sumX = 0.0, sumY = 0.0, sumXY = 0.0, sumXX = 0.0;
  for (const WindowResult& w : out.windows) {
    if (!w.lagKnown) continue;
    lags.push_back(w.lag);
    const double x = static_cast<double>(w.index);
    sumX += x;
    sumY += w.lag;
    sumXY += x * w.lag;
    sumXX += x * x;
    if (lags.size() == 1) out.lag.first = w.lag;
    out.lag.last = w.lag;
  }
  out.lag.reliable = lags.size();
  if (!lags.empty()) {
    const double n = static_cast<double>(lags.size());
    const double denominator = n * sumXX - sumX * sumX;
    out.lag.slope = denominator == 0.0 ? 0.0 : (n * sumXY - sumX * sumY) / denominator;
    std::sort(lags.begin(), lags.end());
    out.lag.smallest = lags.front();
    out.lag.largest = lags.back();
    out.lag.median = lags[lags.size() / 2];
  }
  return out;
}

std::vector<double> mapByFieldStarts(const std::vector<std::uint64_t>& starts, std::size_t oracleFrames, std::size_t offsetRow, std::size_t ticks) {
  std::vector<double> out(ticks + 1, static_cast<double>(oracleFrames));
  if (starts.empty() || starts.back() == 0) return out;
  const double perField = static_cast<double>(oracleFrames) / static_cast<double>(starts.back());
  for (std::size_t k = 0; k <= ticks; ++k) {
    const std::size_t row = offsetRow + k;
    if (row >= 1 && row <= starts.size()) out[k] = (static_cast<double>(starts[row - 1]) - 1.0) * perField;
  }
  return out;
}

std::vector<double> mapUniform(std::size_t rows, std::size_t oracleFrames, std::size_t offsetRow, std::size_t ticks) {
  std::vector<double> out(ticks + 1, static_cast<double>(oracleFrames));
  if (rows == 0) return out;
  for (std::size_t k = 0; k <= ticks; ++k) {
    const std::size_t row = offsetRow + k;
    if (row >= 1 && row <= rows) out[k] = static_cast<double>(row - 1) * static_cast<double>(oracleFrames) / static_cast<double>(rows);
  }
  return out;
}

}  // namespace kamata::tool

// The V6 measure of docs/behaviour/audio-compare.md (tools/kamatatool/commands/audio_compare.*) and the WAV reader (tools/kamatatool/wav_file.h) over made-up signals: a known lag, a
// known step in level, a tone confined to one band, the tick maps, the floor. No file, no disc, no device.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "commands/audio_compare.h"
#include "core/wav_bytes.h"
#include "wav_file.h"

using namespace kamata;
using namespace kamata::tool;

int g_failures = 0;

namespace {

constexpr std::size_t kTicks = 120;
constexpr std::size_t kFramesPerTick = 800;
constexpr double kPi = 3.14159265358979323846;

// A deterministic noise of amplitude 0.25 (a level near -21 dBFS).
std::vector<float> noise(std::size_t frames, std::uint32_t seed) {
  std::vector<float> v(frames);
  std::uint32_t state = seed;
  for (float& x : v) {
    state = state * 1664525u + 1013904223u;
    x = (static_cast<float>(state >> 8) / 16777216.0f - 0.5f) * 0.5f;
  }
  return v;
}

StereoSignal stereoOf(const std::vector<float>& l, const std::vector<float>& r) { return {l, r}; }

std::vector<double> evenMap() {
  std::vector<double> map(kTicks + 1);
  for (std::size_t k = 0; k <= kTicks; ++k) map[k] = static_cast<double>(k * kFramesPerTick);
  return map;
}

std::vector<float> scaled(const std::vector<float>& v, double gainDb) {
  std::vector<float> out(v.size());
  const double g = std::pow(10.0, gainDb / 20.0);
  for (std::size_t i = 0; i < v.size(); ++i) out[i] = static_cast<float>(g * static_cast<double>(v[i]));
  return out;
}

void aKnownLagIsFound() {
  const std::vector<float> l = noise(kTicks * kFramesPerTick, 1), r = noise(kTicks * kFramesPerTick, 2);
  const StereoSignal oracle = stereoOf(l, r);
  for (const int shift : {0, 100, -250}) {
    StereoSignal kamata = oracle;
    for (std::size_t i = 0; i < kamata.left.size(); ++i) {
      const long long from = static_cast<long long>(i) - shift;   // Kamata's content is `shift` frames later
      kamata.left[i] = from >= 0 && from < static_cast<long long>(l.size()) ? l[static_cast<std::size_t>(from)] : 0.0f;
      kamata.right[i] = from >= 0 && from < static_cast<long long>(r.size()) ? r[static_cast<std::size_t>(from)] : 0.0f;
    }
    const Comparison c = compareSignals(kamata, oracle, evenMap(), CompareSettings{});
    CHECK(c.windows.size() == 2);
    for (const WindowResult& w : c.windows) {
      CHECK(w.lagKnown);
      CHECK(w.lag == shift);
      CHECK(w.peak > 0.95);
    }
    CHECK(c.lag.reliable == 2 && c.lag.smallest == shift && c.lag.largest == shift);
  }
}

void aSlopeOfTheLagIsReported() {
  // Kamata's signal is the oracle's with the lag growing 30 frames a window: window w is shifted by 30 w.
  const std::vector<float> l = noise(kTicks * kFramesPerTick, 5);
  const StereoSignal oracle = stereoOf(l, l);
  StereoSignal kamata = oracle;
  const std::size_t windowFrames = 60 * kFramesPerTick;
  for (std::size_t i = 0; i < kamata.left.size(); ++i) {
    const long long shift = 30 * static_cast<long long>(i / windowFrames);
    const long long from = static_cast<long long>(i) - shift;
    kamata.left[i] = kamata.right[i] = from >= 0 ? l[static_cast<std::size_t>(from)] : 0.0f;
  }
  const Comparison c = compareSignals(kamata, oracle, evenMap(), CompareSettings{});
  CHECK(c.lag.reliable == 2 && c.lag.first == 0 && c.lag.last == 30);
  CHECK(std::fabs(c.lag.slope - 30.0) < 1e-6);
}

void aKnownStepInLevelIsMeasured() {
  const std::vector<float> l = noise(kTicks * kFramesPerTick, 3), r = noise(kTicks * kFramesPerTick, 4);
  const StereoSignal oracle = stereoOf(l, r);
  const StereoSignal quieter = stereoOf(scaled(l, -1.0), scaled(r, -1.0));
  const Comparison c = compareSignals(quieter, oracle, evenMap(), CompareSettings{});
  CHECK(c.windows.size() == 2);
  for (const WindowResult& w : c.windows) {
    CHECK(std::fabs(w.kamata[0].whole - w.oracle[0].whole + 1.0) < 1e-4);
    CHECK(std::fabs(w.kamata[1].whole - w.oracle[1].whole + 1.0) < 1e-4);
    CHECK(std::fabs(w.kamata[0].bands[4] - w.oracle[0].bands[4] + 1.0) < 1e-3);   // white noise: every band shifts by the same step
  }
  CHECK(!c.barHolds);
  for (const QuantityResult& q : c.quantities) {
    CHECK(q.passed == 0);
    if (q.band == -1) CHECK(q.counted == 2 && q.worst.size() == 2);
  }
  // 0.3 dB is inside the bar, and every counted quantity of the bar passes.
  const Comparison close = compareSignals(stereoOf(scaled(l, -0.3), scaled(r, -0.3)), oracle, evenMap(), CompareSettings{});
  CHECK(close.barHolds);
  CHECK(compareSignals(oracle, oracle, evenMap(), CompareSettings{}).barHolds);
  // The bar's edge: 0.5 dB passes, 0.6 does not.
  CHECK(compareSignals(stereoOf(scaled(l, -0.45), scaled(r, -0.45)), oracle, evenMap(), CompareSettings{}).barHolds);
  CHECK(!compareSignals(stereoOf(scaled(l, 0.6), scaled(r, 0.6)), oracle, evenMap(), CompareSettings{}).barHolds);
}

void aWindowIsMeasuredAtItsOwnLag() {
  // The oracle has a loud burst of 1,400 frames just before window 1; Kamata plays the oracle's signal 1,400 frames later and 0.3 dB quieter, so Kamata's window 1 holds the burst and the
  // oracle's nominal window 1 does not. At the window's own lag the delta is the true -0.3 dB; at the nominal frames it would be several dB.
  const std::size_t lag = 1400, windowFrames = 60 * kFramesPerTick;
  std::vector<float> l = noise(kTicks * kFramesPerTick, 7), r = noise(kTicks * kFramesPerTick, 8);
  for (std::size_t i = windowFrames - lag; i < windowFrames; ++i) {
    l[i] *= 10.0f;
    r[i] *= 10.0f;
  }
  const StereoSignal oracle = stereoOf(l, r);
  StereoSignal kamata = stereoOf(scaled(l, -0.3), scaled(r, -0.3));
  for (std::size_t i = kamata.left.size(); i-- > 0;) {
    kamata.left[i] = i >= lag ? kamata.left[i - lag] : 0.0f;
    kamata.right[i] = i >= lag ? kamata.right[i - lag] : 0.0f;
  }
  const Comparison c = compareSignals(kamata, oracle, evenMap(), CompareSettings{});
  CHECK(c.windows.size() == 2);
  const WindowResult& w = c.windows[1];
  CHECK(w.lagKnown && w.lag == static_cast<int>(lag));
  CHECK(std::fabs(w.kamata[0].whole - w.oracle[0].whole + 0.3) < 1e-3);
  CHECK(std::fabs(w.kamata[1].bands[4] - w.oracle[1].bands[4] + 0.3) < 1e-2);
  const std::size_t nominal = windowFrames;
  CHECK(std::fabs(measureLevels(oracle.left, nominal, nominal + windowFrames, 48000).whole - w.kamata[0].whole) > 2.0);   // the nominal frames would have missed the burst
}

void thePassAndFailListsAreKept() {
  const std::vector<float> l = noise(kTicks * kFramesPerTick, 9), r = noise(kTicks * kFramesPerTick, 10);
  const StereoSignal oracle = stereoOf(l, r);
  // Window 0 matches; window 1 is 1 dB quieter.
  StereoSignal kamata = oracle;
  for (std::size_t i = 60 * kFramesPerTick; i < kamata.left.size(); ++i) {
    kamata.left[i] = static_cast<float>(0.8912509 * static_cast<double>(kamata.left[i]));
    kamata.right[i] = static_cast<float>(0.8912509 * static_cast<double>(kamata.right[i]));
  }
  const Comparison c = compareSignals(kamata, oracle, evenMap(), CompareSettings{});
  CHECK(c.windows.size() == 2);
  for (const QuantityResult& q : c.quantities) {
    CHECK(q.passing.size() == q.passed && q.passing.size() + q.failing.size() == q.counted);
    if (q.counted == 2) CHECK(q.passing.size() == 1 && q.passing[0] == 0 && q.failing.size() == 1 && q.failing[0] == 1);
  }
}

void aToneIsInItsOwnBand() {
  std::vector<float> tone(kTicks * kFramesPerTick);
  for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = static_cast<float>(0.5 * std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / 48000.0));
  const ChannelLevels levels = measureLevels(tone, 0, 48000, 48000);
  const double expected = 20.0 * std::log10(0.5 / std::sqrt(2.0));   // -9.03 dBFS
  CHECK(std::fabs(levels.whole - expected) < 0.01);
  CHECK(std::fabs(levels.bands[5] - expected) < 0.05);   // the 1 kHz band
  for (std::size_t b = 0; b < kOctaveBands; ++b)
    if (b != 5) CHECK(levels.bands[b] < expected - 40.0);
  // A 12 kHz tone is in the 16 kHz band (11.3 kHz to the top), which is outside the bar.
  for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = static_cast<float>(0.5 * std::sin(2.0 * kPi * 12000.0 * static_cast<double>(i) / 48000.0));
  const ChannelLevels top = measureLevels(tone, 0, 48000, 48000);
  CHECK(std::fabs(top.bands[9] - expected) < 0.05);
  // A level step confined to the top band fails that quantity without failing the bar.
  const std::vector<float> body = noise(kTicks * kFramesPerTick, 7);
  std::vector<float> withTop = body;
  for (std::size_t i = 0; i < withTop.size(); ++i) withTop[i] += static_cast<float>(0.15 * std::sin(2.0 * kPi * 20000.0 * static_cast<double>(i) / 48000.0));
  const Comparison c = compareSignals(stereoOf(withTop, withTop), stereoOf(body, body), evenMap(), CompareSettings{});
  bool topSeen = false;
  for (const QuantityResult& q : c.quantities) {
    if (q.band == 9) {
      topSeen = true;
      CHECK(!q.inBar && !q.holds(0.95));
    }
  }
  CHECK(topSeen);
}

void theFloorSkipsQuietWindows() {
  const std::vector<float> quiet = scaled(noise(kTicks * kFramesPerTick, 9), -60.0);   // far below -50 dBFS
  const Comparison c = compareSignals(stereoOf(quiet, quiet), stereoOf(quiet, quiet), evenMap(), CompareSettings{});
  for (const QuantityResult& q : c.quantities) CHECK(q.counted == 0);
  CHECK(!c.barHolds);   // nothing counted: no verdict of "holds"
  for (const WindowResult& w : c.windows) CHECK(!w.lagKnown);
  const std::vector<float> silent(kTicks * kFramesPerTick, 0.0f);
  CHECK(measureLevels(silent, 0, 48000, 48000).whole == kSilenceDb);
}

void theTickMapsFollowTheFieldStarts() {
  // 10 rows; field starts 1, 2, 3, 6, 7, 8, 9, 10, 11, 12 (a tick of three fields at row 4); 1,200 frames: 100 a field.
  const std::vector<std::uint64_t> starts = {1, 2, 3, 6, 7, 8, 9, 10, 11, 12};
  const std::vector<double> map = mapByFieldStarts(starts, 1200, 3, 8);   // Kamata's tick 0 is row 3
  CHECK(map.size() == 9);
  CHECK(std::fabs(map[0] - 200.0) < 1e-9);    // row 3: (3 - 1) x 100
  CHECK(std::fabs(map[1] - 500.0) < 1e-9);    // row 4: 6 fields in
  CHECK(std::fabs(map[7] - 1100.0) < 1e-9);   // row 10
  CHECK(std::fabs(map[8] - 1200.0) < 1e-9);   // past the table: the end of the file
  const std::vector<double> even = mapUniform(10, 1000, 3, 8);
  CHECK(std::fabs(even[0] - 200.0) < 1e-9 && std::fabs(even[7] - 900.0) < 1e-9 && std::fabs(even[8] - 1000.0) < 1e-9);
}

// A WAV with the chunks the oracle writes or others: `format` 1 (16-bit) or 3 (32-bit float), with an extra chunk before the data.
std::vector<std::uint8_t> wavWith(std::uint32_t format, bool extraChunk, bool dataLengthWrong) {
  std::vector<std::uint8_t> out;
  const auto put = [&out](std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
  };
  const auto tag = [&out](const char* t) {
    for (int i = 0; i < 4; ++i) out.push_back(static_cast<std::uint8_t>(t[i]));
  };
  const std::uint32_t width = format == 3 ? 4 : 2;
  tag("RIFF");
  put(0, 4);
  tag("WAVE");
  tag("fmt ");
  put(16, 4);
  put(format, 2);
  put(2, 2);
  put(48000, 4);
  put(48000 * 2 * width, 4);
  put(2 * width, 2);
  put(width * 8, 2);
  if (extraChunk) {
    tag("LIST");
    put(3, 4);   // odd: padded to even
    put(0x414141, 3);
    put(0, 1);
  }
  tag("data");
  put(dataLengthWrong ? 0x7FFFFFF0u : 3 * 2 * width, 4);   // three frames
  for (int i = 0; i < 6; ++i) {
    if (format == 3) {
      const float v = 0.125f * static_cast<float>(i + 1);
      std::uint32_t bits = 0;
      std::memcpy(&bits, &v, 4);
      put(bits, 4);
    } else {
      put(static_cast<std::uint32_t>(static_cast<std::uint16_t>(static_cast<std::int16_t>(4096 * (i + 1)))), 2);
    }
  }
  return out;
}

void aWavIsReadWhateverItsFormAndChunks() {
  for (const std::uint32_t format : {1u, 3u}) {
    for (const bool extra : {false, true}) {
      for (const bool wrong : {false, true}) {
        const auto wav = parseWav(wavWith(format, extra, wrong));
        CHECK(wav.ok());
        if (!wav.ok()) continue;
        CHECK(wav.value.channels == 2 && wav.value.sampleRate == 48000 && wav.value.frames() == 3);
        CHECK(wav.value.samples.size() == 6 && wav.value.samples[0] == 0.125f && wav.value.samples[5] == 0.75f);
      }
    }
  }
  CHECK(!parseWav({}).ok());
  std::vector<std::uint8_t> bad = wavWith(1, false, false);
  bad[20] = 5;   // an unknown format
  CHECK(!parseWav(bad).ok());
  // What the tool writes, it reads back: the 16-bit form divided by 32,768.
  const std::vector<std::int16_t> samples = {0, 16384, -32768, 32767};
  const auto back = parseWav(core::wavBytes(samples, 2, 48000));
  CHECK(back.ok() && back.value.frames() == 2 && back.value.samples[1] == 0.5f && back.value.samples[2] == -1.0f);
  // The writer's own bytes (the deterministic run's --sound-out is the same function): a 44-byte header of 16-bit PCM stereo at 48 kHz, then the samples little endian.
  const std::vector<std::uint8_t> bytes = core::wavBytes(samples, 2, 48000);
  const std::vector<std::uint8_t> header = {'R', 'I', 'F', 'F', 44, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 2, 0, 0x80, 0xBB, 0, 0, 0x00, 0xEE, 0x02, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a', 8, 0, 0, 0};
  CHECK(bytes.size() == 44 + 8 && std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + 44) == header);
  CHECK(bytes[46] == 0x00 && bytes[47] == 0x40 && bytes[48] == 0x00 && bytes[49] == 0x80);   // 16384 (0x4000), then -32768 (0x8000)
}

}  // namespace

int main() {
  aKnownLagIsFound();
  aSlopeOfTheLagIsReported();
  aKnownStepInLevelIsMeasured();
  aWindowIsMeasuredAtItsOwnLag();
  thePassAndFailListsAreKept();
  aToneIsInItsOwnBand();
  theFloorSkipsQuietWindows();
  theTickMapsFollowTheFieldStarts();
  aWavIsReadWhateverItsFormAndChunks();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("tool_audio_compare: all checks passed\n");
  return 0;
}

#pragma once
// A point of an engine sound's curve (0x2A2A00; docs/behaviour/car-sound.md 4): the engine's revs looked up on one of a record's two 12-point curves, by linear interpolation
// between the two points the revs fall between (and by extension of the first or the last segment beyond them), with the original's integer division and wrapping. The
// pitch curve's value is then turned into a pitch word. The records are the format of `assets::EngineRecord`, which `load` converts at load; this is what the functions need.
#include <array>
#include <cstddef>
#include <cstdint>

#include "core/convert.h"

namespace kamata::sim {

// One curve of an engine sound (docs/formats/SOUND_BANK.md 4b): 12 points over the engine's revs, each a revs value and the curve's value there.
inline constexpr std::size_t kEngineCurvePoints = 12;
struct EngineCurve {
  std::array<std::int16_t, kEngineCurvePoints> revs{};
  std::array<std::int16_t, kEngineCurvePoints> values{};

  bool operator==(const EngineCurve&) const = default;
};

struct EngineCurves {
  std::int16_t pitchNote = 0, pitchSpan = 0;
  EngineCurve pitch, volume;
};

// 0x2A2A00, the interpolation: the segment is the first whose end lies above `amount`, searched from the second point on and ending at the last point; a segment with no
// width gives the value of its start.
inline std::int32_t curveValue(const EngineCurve& curve, std::int32_t amount) {
  std::size_t end = 1;
  if (curve.revs[1] <= amount) {
    for (end = 2; end < kEngineCurvePoints && curve.revs[end] <= amount && end != kEngineCurvePoints - 1; ++end) {
    }
  }
  const std::int32_t startRevs = curve.revs[end - 1];
  const std::int32_t width = core::subtractWrapped(curve.revs[end], startRevs);
  const std::int32_t startValue = curve.values[end - 1];
  if (width == 0) return startValue;
  const std::int32_t product = core::multiplyWrapped(core::subtractWrapped(curve.values[end], startValue), core::subtractWrapped(amount, startRevs));
  // The machine's division gives the lowest number for the lowest number over -1; the host's traps.
  return core::addWrapped(width == -1 ? core::subtractWrapped(0, product) : product / width, startValue);
}

// 0x2A2A00 for the volume curve (its first argument 1).
inline std::int32_t engineVolume(const EngineCurves& record, std::int32_t amount) { return curveValue(record.volume, amount); }

// 0x2A2A00 for the pitch curve (its first argument 0): the curve's value times the record's span, in 128ths of a note, added to the record's note, as a pitch word (the note
// in the bits above 8, the fraction of 128 below).
inline std::int32_t enginePitchWord(const EngineCurves& record, std::int32_t amount) {
  const std::int32_t value = curveValue(record.pitch, amount);
  const std::int32_t scaled = core::multiplyWrapped(record.pitchSpan, value);
  const std::int32_t trimmed = (scaled >= 0 ? scaled : core::addWrapped(scaled, 0x7F)) >> 7;
  const std::int32_t notes = (trimmed >= 0 ? trimmed : core::addWrapped(trimmed, 0x7F)) >> 7;
  return core::multiplyWrapped(core::addWrapped(notes, record.pitchNote), 0x100) | core::addWrapped(trimmed, core::multiplyWrapped(notes, -0x80));
}

}  // namespace kamata::sim

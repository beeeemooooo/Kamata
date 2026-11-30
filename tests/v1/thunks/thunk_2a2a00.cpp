#include "sim/engine_curve.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {

constexpr std::uint32_t kGroupBytes = 0x840, kRecordBytes = 0x84, kCurveOffset = 0x2A, kCurveBytes = 0x30, kValuesInCurve = 0x18;

sim::EngineCurve readCurve(Call& call, std::uint32_t at) {
  sim::EngineCurve curve;
  for (std::uint32_t i = 0; i < sim::kEngineCurvePoints; ++i) {
    curve.revs[i] = static_cast<std::int16_t>(call.readU16(at + 2 * i));
    curve.values[i] = static_cast<std::int16_t>(call.readU16(at + kValuesInCurve + 2 * i));
  }
  return curve;
}

}  // namespace

// sim::enginePitchWord (curve 0) and sim::engineVolume (curve 1) (engine_curve.h): a0 the curve, a1 the record in its group, a2 the revs, a3 the group, t0 the table (its first record at 0x10,
// the header's bytes counted: a group is 0x840 bytes, a record 0x84); the value in v0.
void thunk_2a2a00(Call& call) {
  const std::uint32_t record = call.argument(4) + call.argument(3) * kGroupBytes + call.argument(1) * kRecordBytes;
  const std::int32_t revs = static_cast<std::int32_t>(call.argument(2));
  sim::EngineCurves curves;
  if (call.argument(0) == 0) {
    curves.pitchNote = static_cast<std::int16_t>(call.readU16(record + 0x18));
    curves.pitchSpan = static_cast<std::int16_t>(call.readU16(record + 0x1A));
    curves.pitch = readCurve(call, record + kCurveOffset);
    call.setResult(sim::enginePitchWord(curves, revs));
  } else {
    curves.volume = readCurve(call, record + kCurveOffset + kCurveBytes);
    call.setResult(sim::engineVolume(curves, revs));
  }
}

}  // namespace kamata::v1

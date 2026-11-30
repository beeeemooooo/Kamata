#include "oracle_import/replay_from_oracle.h"

#include <cstdint>
#include <cstring>

#include "core/byte_io.h"
#include "core/maths_fingerprint.h"

namespace kamata::oracle_import {
namespace {

void putSample(core::ByteWriter& out, const PadSample& s) {
  out.u8(s.connected ? 1 : 0);
  out.u8(s.analog_sticks ? 1 : 0);
  out.u16(0);
  out.u32(s.buttons);
  for (const float axis : s.axes) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &axis, sizeof bits);
    out.u32(bits);
  }
}

}  // namespace

core::Replay makeReplay(const OracleTrace& trace, const PadMap& map, const std::string& source) {
  core::Replay replay;
  replay.header.maths_hash = core::mathsFingerprint();
  replay.header.port_count = 2;
  replay.header.record_size = static_cast<std::uint16_t>(kPadRecordBytes);
  replay.header.build_id = std::string(kImportBuildTag) + " " + source;
  core::ByteWriter inputs;
  for (std::size_t tick = 0; tick < trace.ticks.size(); ++tick) {
    putSample(inputs, map.samples[0][tick]);
    putSample(inputs, map.samples[1][tick]);
  }
  replay.inputs = inputs.release();
  return replay;
}

}  // namespace kamata::oracle_import

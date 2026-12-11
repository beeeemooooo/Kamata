#pragma once
// The bytes of a flow track (`flow_track.h`; docs/formats/FLOW_TRACK.md): "KFLW", u32 version, u64 FNV-1a of everything after it, then the track's fields. The controls are stored as changes only (a varint tick delta and
// the tick's controls in a fixed 14 bytes), so a run of minutes is a few hundred bytes. Pure bytes, no file access: the live run reads and writes them with `host/file_bytes`.
#include <cstdint>
#include <vector>

#include "core/outcome.h"
#include "host/flow_track.h"

namespace kamata::host {

inline constexpr std::uint32_t kFlowTrackVersion = 1;

std::vector<std::uint8_t> encodeFlowTrack(const FlowTrack& track);
// Refuses a wrong magic, a version it does not know, a wrong sum, a cut or over-long file and changes or checkpoints out of order.
core::Outcome<FlowTrack> decodeFlowTrack(const std::vector<std::uint8_t>& bytes);

}  // namespace kamata::host

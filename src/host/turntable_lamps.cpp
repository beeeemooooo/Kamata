#include "host/turntable_lamps.h"

#include "host/turntable_lamp_record.h"
#include "host/view_adapter.h"
#include "sim/lamp_table.h"
#include "sim/status_slot_stage.h"

namespace kamata::host {

namespace {

constexpr std::size_t kLampFields = 3;   // the record's flag bytes +1 to +3

void setField(sim::PlayerStatus& record, std::uint8_t field, std::uint8_t value) {
  switch (field) {
    case 0: record.following = static_cast<std::int8_t>(value); break;
    case 1: record.levelFlag = value; break;
    case 2: record.bitFlag = value; break;
    default: break;   // the driver's chain of compares ignores another field
  }
}

}  // namespace

sim::PlayerStatus turntableLampRecord(const assets::TurntablePath& path, std::int32_t frame, float ceiling) {
  sim::PlayerStatus record{};   // the record's index is 0 and the other words are 0: nothing else writes them in the status report
  for (std::uint8_t field = 0; field < kLampFields; ++field) setField(record, field, path.lampStart[field]);
  sim::resetStatusSlot(record, ceiling);   // frame 0: the reset, no step
  for (std::int32_t at = 1; at <= frame; ++at) {
    for (const assets::TurntableLampEvent& event : path.lampEvents)
      if (event.frame == at) setField(record, event.field, event.value);
    sim::stepStatusSlot(record, ceiling);
  }
  return record;
}

std::array<view::TableColour, view::kTableTypes> turntableLampColours(const assets::TurntablePath& path, std::int32_t frame, float ceiling) {
  return tableColoursOf(sim::lampTable(turntableLampRecord(path, frame, ceiling)));
}

}  // namespace kamata::host

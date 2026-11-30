#include "trail_table.h"
#include "sim/trail_fade.h"
#include "player_status_map.h"
#include "record_io.h"
#include "sim/status_slot.h"

namespace kamata::v1 {

namespace {

using trail_table::kViewStride;
using trail_table::kFirstFlag;
using trail_table::kFirstLevel;
using trail_table::kLevelStride;
using trail_table::kSlotStride;
constexpr std::uint32_t kTrailTable = trail_table::kBase;
constexpr std::uint32_t kViews = 2, kChannels = 3;

// The index byte of each record of the players' status table, read through its map (player_status_map.h): negative for the first record not in use.
std::array<std::int8_t, sim::kStatusSlotsMax> statusIndices(Call& call) {
  std::array<std::int8_t, sim::kStatusSlotsMax> indices{};
  for (std::uint32_t i = 0; i < indices.size(); ++i) indices[i] = readRecord<sim::PlayerStatus>(call, player_status::recordOf(i), kPlayerStatusMap).index;
  return indices;
}

// 0x229168: fades every slot of both views (trail_fade.h), up to the first slot whose status byte is negative, and counts the tick
// in the word at gp - 0x5820.
void fadeTrails(Call& call) {
  const std::uint32_t counter = call.globalPointer() - 0x5820;
  call.writeU32(counter, static_cast<std::uint32_t>(sim::nextTrailCounter(call.readS32(counter))));
  const std::uint32_t slots = static_cast<std::uint32_t>(sim::statusSlotsListed(statusIndices(call)));  // one record for each slot is assumed
  for (std::uint32_t view = 0; view < kViews; ++view) {
    for (std::uint32_t slot = 0; slot < slots; ++slot) {
      const std::uint32_t base = kTrailTable + slot * kSlotStride + view * kViewStride;
      for (std::uint32_t channel = 0; channel < kChannels; ++channel) {
        std::array<std::uint8_t, sim::kTrailEntries> levels{};
        for (std::uint32_t i = 0; i < sim::kTrailEntries; ++i) levels[i] = call.readU8(base + kFirstLevel + channel + i * kLevelStride);
        const sim::FadedChannel faded = sim::fadeChannel(levels);
        for (std::uint32_t i = 0; i < sim::kTrailEntries; ++i) call.writeU8(base + kFirstLevel + channel + i * kLevelStride, faded.levels[i]);
        call.writeU8(base + kFirstFlag + channel, faded.finished ? 1 : 0);
      }
    }
  }
}

}  // namespace

// Two functions in one generated symbol. Entered at 0x229138: sets one byte of a table of records of 0x280 bytes by 0x10 columns, byte
// 0x46 of the entry at 0x01DE1440 + a0 * 0x280 + a1 * 0x2800 (a plain store, no kernel). Entered at 0x229168: fadeTrails.
void thunk_229138(Call& call) {
  if (call.entry() == 0x229168) {
    fadeTrails(call);
    return;
  }
  if (call.entry() != 0 && call.entry() != 0x229138) {  // 0 is the first entry, as the caller reaches it
    call.trap("an entry of 0x229138 that is not one of its two functions");
    return;
  }
  call.writeU8(kTrailTable + call.argument(0) * kSlotStride + call.argument(1) * kViewStride + 0x46, 1);
}

}  // namespace kamata::v1

#include "pad_slot_record.h"
#include "race_in_flight.h"
#include "sim/pad_source_stage.h"
#include "thunk.h"

namespace kamata::v1 {

namespace {

// The pad slots in guest memory: the race's `padPointers` (pad_slot_record.h) and `recordingBuffers` (halfwords) for each player; the live pad words are
// halfwords at gp - 0x5914 + 2 * player (`GlobalWords::livePad` for the two players; the original indexes four, so the word is read here, not through the record).
class GuestPadSlots {
 public:
  explicit GuestPadSlots(Call& call) : call_(call) {}

  void pointAtLive(std::uint32_t player) { call_.writeU32(padSlotAddress(player), liveAddress(player)); }
  void pointAtRecording(std::uint32_t player, std::int32_t frame) { call_.writeU32(padSlotAddress(player), recordedAddress(player, frame)); }
  std::uint16_t liveWord(std::uint32_t player) { return call_.readU16(liveAddress(player)); }
  void setLiveWord(std::uint32_t player, std::uint16_t word) { call_.writeU16(liveAddress(player), word); }
  void setRecordedWord(std::uint32_t player, std::int32_t frame, std::uint16_t word) { call_.writeU16(recordedAddress(player, frame), word); }

 private:
  std::uint32_t raceAddress(std::uint32_t offsetInRace) { return kRaceAddress + offsetInRace; }
  std::uint32_t liveAddress(std::uint32_t player) { return call_.globalPointer() - 0x5914 + 2 * player; }
  std::uint32_t recordedAddress(std::uint32_t player, std::int32_t frame) {
    return call_.readU32(recordingBufferWord(player)) + 2 * static_cast<std::uint32_t>(frame);
  }

  Call& call_;
};

}  // namespace

// sim::stepPadSource for player a0. The race's input mode and the two frames are read as plain words by their names in the race map (not as the
// record: the V0 case has no race). The original ends by jumping to 0x2DC640 (the cache flush system call), which Kamata does not have: the thunk
// does not run it.
void thunk_2160a0(Call& call) {
  const auto word = [&](std::uint32_t offsetInRace) { return call.readS32(kRaceAddress + offsetInRace); };
  const sim::PadSourceWorld world{word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, inputMode)), word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, recordingFrame)),
                                  word(KAMATA_GAME_OFFSET(kRaceMap, sim::Race, playbackFrame))};
  sim::stepPadSource(call.argument(0), world, GuestPadSlots(call));
}

}  // namespace kamata::v1

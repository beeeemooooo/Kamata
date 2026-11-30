#pragma once
// The sound tables of the menus' sound: `sim::StateSoundTables` plus the two handle words the car select's voice pair keeps in the game (`0x334C48` and `0x334C50`, started by `0x2A0460`, stopped by `0x2A0558`). `sim` does not
// model them (nothing in a race uses them) and `SoundState`'s layout is hashed by the replay, so they are held here, behind two handle references that follow the cars' handles (register row, docs/status/k8/a1.md 4).
// Everything else is `StateSoundTables`' own. It satisfies `sim::SoundTables`, so the port's functions run over it unchanged.
#include <array>
#include <cstdint>

#include "sim/car_sound_handles.h"
#include "sim/sound_record.h"
#include "sim/state_sound_tables.h"

namespace kamata::host {

inline constexpr sim::HandleRef kMenuPairFirstHandle = sim::car_handle::kFirst + static_cast<sim::HandleRef>(sim::car_handle::kCount);
inline constexpr sim::HandleRef kMenuPairSecondHandle = kMenuPairFirstHandle + 1;

class MenuSoundTables {
 public:
  MenuSoundTables(sim::SoundState& sound, const sim::SoundData& data, std::array<sim::SoundHandle, 2>& pair) : base_(sound, data), pair_(pair) {}

  sim::SoundVoice& voice(std::int32_t n) { return base_.voice(n); }
  sim::VoiceStateWord& stateWord(std::int32_t n) { return base_.stateWord(n); }
  sim::SoundRamp& ramp(std::int32_t n) { return base_.ramp(n); }
  const sim::SoundGroup& group(std::int32_t n) { return base_.group(n); }
  sim::StreamState& streams() { return base_.streams(); }
  sim::RequestSlot& requestSlot(std::int32_t n) { return base_.requestSlot(n); }
  const sim::SoundEntry& entry(std::int32_t id) { return base_.entry(id); }
  sim::SoundHandle& handle(sim::HandleRef ref) {
    if (ref == kMenuPairFirstHandle) return pair_[0];
    if (ref == kMenuPairSecondHandle) return pair_[1];
    return base_.handle(ref);
  }
  sim::SoundGlobals& globals() { return base_.globals(); }
  auto panTable() const { return base_.panTable(); }
  sim::SoundReverb& reverb(std::int32_t half) { return base_.reverb(half); }
  sim::SoundCommon& common() { return base_.common(); }
  sim::HandleRef gameHandle() const { return base_.gameHandle(); }
  sim::SlotRef slotRef(std::int32_t n) const { return base_.slotRef(n); }
  sim::RequestSlot& slotAt(sim::SlotRef ref) { return base_.slotAt(ref); }

 private:
  sim::StateSoundTables base_;
  std::array<sim::SoundHandle, 2>& pair_;
};

static_assert(sim::SoundTables<MenuSoundTables>);

}  // namespace kamata::host

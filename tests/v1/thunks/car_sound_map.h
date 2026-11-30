#pragma once
// Where the cars' sound keeps its records in the original's memory (docs/behaviour/car-sound.md 5, slice Q3d-2), and the field maps of the records of `sim::SoundState` that
// belong to it: the sound's part of a car's record (0x90 bytes from 0x1E36820), a listener's (0x70 bytes from 0x1E37360: the player's second record's words are in
// player_second_map.h), and the handle words (`sim::car_handle`) with the address of each. The thunks and the image loader read the same numbers from here. Test tools: the only
// code that knows the game's addresses.
#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>

#include "field_map.h"
#include "sim/car_sound_handles.h"
#include "sim/car_sound_state.h"
#include "sim/sim_state.h"

namespace kamata::v1 {

namespace car_sound_memory {

inline constexpr std::uint32_t kGlobalPointer = 0x33A670;
constexpr std::uint32_t fromGpBelow(std::uint32_t below) { return kGlobalPointer - below; }

inline constexpr std::uint32_t kRecords = 0x1E36820, kRecordBytes = 0x90, kListeners = 0x1E37360, kListenerBytes = 0x70;
inline constexpr std::uint32_t kModeByte = 0x1E37440, kMarksEverywhereByte = 0x1E36811, kFade = 0x1D9C680;
// The engines' records: 0x98 bytes a car, 0xBE0 a listener; the handles from +0x18, 0x40 a set.
inline constexpr std::uint32_t kEngineSlots = 0x1D9A948, kEngineSlotBytes = 0x98, kEngineListenerBytes = 0xBE0, kEngineHandlesAt = 0x18, kEngineSetBytes = 0x40;
// The effects' tables of 20 cars.
inline constexpr std::uint32_t kPassingPool = 0x1D9C108, kPassingBytes = 8, kRideWords = 0x1D9C128, kRideWordBytes = 0xC, kBodyHandles = 0x1D9C218, kBodyHandleBytes = 0x20,
                               kWindHandles = 0x1D9C498, kSurfaceWords = 0x1D9C4E8, kSurfaceWordBytes = 8, kSurfaceHandles = 0x1D9C588, kMarkNodes = 0x1D9C690, kMarkDelays = 0x1D9C6E0;
inline constexpr std::uint32_t kTyreHandlesFromGp = 0x5A48, kRoadHandleFromGp = 0x62E8, kRainHandlesFromGp = 0x5A30, kBedHandlesFromGp = 0x5A38, kJingleHandleFromGp = 0x5A40,
                               kFadingHandlesFromGp = 0x5A00, kFadingHandleBytes = 8, kToggleFromGp = 0x62B0;
inline constexpr std::uint32_t kRunningFromGp = 0x62AC, kReverbFromGp = 0x5620, kStartCountdownFromGp = 0x6908;

constexpr std::uint32_t engineSlotsAt(std::uint32_t car, std::uint32_t listener) { return kEngineSlots + car * kEngineSlotBytes + listener * kEngineListenerBytes; }
constexpr std::uint32_t recordAt(std::uint32_t car) { return kRecords + car * kRecordBytes; }
constexpr std::uint32_t listenerAt(std::uint32_t view) { return kListeners + view * kListenerBytes; }
constexpr std::uint32_t rideAt(std::uint32_t car) { return kRideWords + kRideWordBytes * car; }
constexpr std::uint32_t surfaceWordsAt(std::uint32_t car) { return kSurfaceWords + kSurfaceWordBytes * car; }

// The address of the handle word of `car_handle` index `index`.
inline std::uint32_t handleAddress(std::size_t index) {
  using namespace sim::car_handle;
  const auto in = [&](std::size_t first, std::size_t count) { return index >= first && index < first + count; };
  if (in(kEnginesAt, kEngines)) {
    const std::size_t n = index - kEnginesAt;
    const std::size_t part = n % sim::kEngineParts, set = n / sim::kEngineParts % sim::kEngineSets, car = n / (sim::kEngineParts * sim::kEngineSets) % sim::kEngineCars,
                      listener = n / (sim::kEngineParts * sim::kEngineSets * sim::kEngineCars);
    return engineSlotsAt(static_cast<std::uint32_t>(car), static_cast<std::uint32_t>(listener)) + kEngineHandlesAt + static_cast<std::uint32_t>(set) * kEngineSetBytes + 4 * static_cast<std::uint32_t>(part);
  }
  if (in(kBodiesAt, kBodies)) return kBodyHandles + static_cast<std::uint32_t>(index - kBodiesAt) / sim::kCarBodyVoices * kBodyHandleBytes + 4 * static_cast<std::uint32_t>((index - kBodiesAt) % sim::kCarBodyVoices);
  if (in(kWindAt, sim::kEngineCars)) return kWindHandles + 4 * static_cast<std::uint32_t>(index - kWindAt);
  if (in(kTyreAt, kTyres)) return fromGpBelow(kTyreHandlesFromGp) + 4 * static_cast<std::uint32_t>(index - kTyreAt);
  if (in(kSurfaceAt, sim::kEngineCars)) return kSurfaceHandles + 4 * static_cast<std::uint32_t>(index - kSurfaceAt);
  if (in(kRideAt, sim::kEngineCars)) return rideAt(static_cast<std::uint32_t>(index - kRideAt)) + 8;
  if (in(kPassingAt, sim::kPassingVoices)) return kPassingPool + kPassingBytes * static_cast<std::uint32_t>(index - kPassingAt) + 4;
  if (index == kRoadAt) return fromGpBelow(kRoadHandleFromGp);
  if (in(kRainAt, kRain)) return fromGpBelow(kRainHandlesFromGp) + 4 * static_cast<std::uint32_t>(index - kRainAt);
  if (in(kBedsAt, kBeds)) return fromGpBelow(kBedHandlesFromGp) + 4 * static_cast<std::uint32_t>(index - kBedsAt);
  if (index == kJingleAt) return fromGpBelow(kJingleHandleFromGp);
  return fromGpBelow(kFadingHandlesFromGp) + kFadingHandleBytes * static_cast<std::uint32_t>(index - kFadingAt);
}

// The `HandleRef` of a handle word's address, or none when the cars' sound has no such word.
inline std::optional<sim::HandleRef> handleRefOfAddress(std::uint32_t address) {
  static const std::unordered_map<std::uint32_t, sim::HandleRef> byAddress = [] {
    std::unordered_map<std::uint32_t, sim::HandleRef> map;
    for (std::size_t i = 0; i < sim::car_handle::kCount; ++i) map.emplace(handleAddress(i), sim::car_handle::of(i));
    return map;
  }();
  const auto at = byAddress.find(address);
  if (at == byAddress.end()) return std::nullopt;
  return at->second;
}

}  // namespace car_sound_memory

// The sound's part of a car's record: whether it sounds, its model and class bytes, the car's motion a tick before and what the hearing wrote.
inline constexpr auto kCarSoundRecordMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::CarSoundRecord, active, 0x00, State),
    KAMATA_FIELD(sim::CarSoundRecord, model, 0x01, State),
    KAMATA_FIELD(sim::CarSoundRecord, carClass, 0x02, State),
    KAMATA_FIELD(sim::CarSoundRecord, motion, 0x60, State),
    KAMATA_FIELD(sim::CarSoundRecord, distance, 0x70, Output),
    KAMATA_FIELD(sim::CarSoundRecord, closing, 0x74, Output),
    KAMATA_FIELD(sim::CarSoundRecord, azimuth, 0x78, Output),
    KAMATA_FIELD(sim::CarSoundRecord, elevation, 0x7C, Output),
    KAMATA_FIELD(sim::CarSoundRecord, pan, 0x80, Output),
    KAMATA_FIELD(sim::CarSoundRecord, pitchOffset, 0x84, Output),
    KAMATA_FIELD(sim::CarSoundRecord, loudness, 0x88, Output),
    KAMATA_FIELD(sim::CarSoundRecord, markLoudness, 0x8C, Output),
});
static_assert(validMap<car_sound_memory::kRecordBytes>(kCarSoundRecordMap, sizeof(sim::CarSoundRecord), alignof(sim::CarSoundRecord)));

// A listener's own words (the entry's +0x10 and on).
inline constexpr auto kSoundListenerMap = std::to_array<FieldEntry>({
    KAMATA_FIELD(sim::SoundListener, position, 0x10, External),
    KAMATA_FIELD(sim::SoundListener, previous, 0x20, State),
    KAMATA_FIELD(sim::SoundListener, elevationAngle, 0x30, External),
    KAMATA_FIELD(sim::SoundListener, angle, 0x34, External),
    KAMATA_FIELD(sim::SoundListener, velocity, 0x40, State),
    KAMATA_FIELD(sim::SoundListener, flag, 0x59, External),
    KAMATA_FIELD(sim::SoundListener, jingle, 0x5A, External),
    KAMATA_FIELD(sim::SoundListener, halfWidthAngle, 0x5C, Output),
    KAMATA_FIELD(sim::SoundListener, halfHeightAngle, 0x60, Output),
});
static_assert(validMap<car_sound_memory::kListenerBytes>(kSoundListenerMap, sizeof(sim::SoundListener), alignof(sim::SoundListener)));

}  // namespace kamata::v1

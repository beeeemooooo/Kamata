#pragma once
// The two directions between the original's memory and `sim::SimState` (docs/behaviour/simstate.md 5.1): `loadState` makes the aggregate from a
// RAM and scratchpad image, `storeState` writes it back into one. Test tools: the only code that knows where each record of the aggregate lives in
// the game's memory (K2's loader replaces `loadState` for the disc; `storeState` stays a test tool). Both go through the field maps, so a byte
// that is in no map is neither read nor written: the rest of the image is whatever the caller keeps.
//
// Refs (simstate.md 3.4). A word the maps mark as a ref holds a guest pointer in the image. A pointer to a car of the pool becomes `index + 1` (0 stays 0) and
// goes back to the car's address; a car body's pointers into a specification become the specification's ref with the part (`specRefsOfAddresses`, in `loadData`); the pad slots, the
// request-slot links and the voices' handles have their own codecs (below). A pointer into the middle of a car is an error naming the field, and so is a ref
// field that is still a guest word after all of those (`loadState` checks the cars and the hub): the state holds no address of the game's memory. The pool refs
// and the specification's are told apart from an address by size when a field is stored (a ref is at most `kLargestRef`), the order of the conversions making
// that safe: debt row of ARCHITECTURE.md, ended by K2's loader.
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "thunks/car_body_map.h"
#include "thunks/car_map.h"
#include "thunks/car_spec_map.h"
#include "envelope_words.h"
#include "field_map.h"
#include "thunks/global_words_map.h"
#include "thunks/intro_clock_map.h"
#include "thunks/race_end_map.h"
#include "thunks/engine_data_map.h"
#include "thunks/trail_table.h"
#include "thunks/handling_map.h"
#include "thunks/pad_map.h"
#include "thunks/player_second_map.h"
#include "thunks/player_sound_map.h"
#include "thunks/player_status_map.h"
#include "thunks/race_map.h"
#include "thunks/spec_layout.h"
#include "sim/car_physics.h"
#include "sim/pad_slot.h"
#include "thunks/pad_slot_record.h"
#include "thunks/particle_map.h"
#include "sim/sim_data.h"
#include "sim/sim_state.h"
#include "thunks/car_sound_map.h"
#include "thunks/sound_map.h"

namespace kamata::v1 {

// Where the records of the aggregate are in the game's memory (observed in every snapshot of the nine windows; the thunks' headers have the same
// numbers for the records they use).
namespace image_layout {
inline constexpr std::uint32_t kGlobalPointer = 0x33A670;   // gp, constant for the game
inline constexpr std::uint32_t kRace = 0x1DBFCE0;           // the hub; the world record follows
inline constexpr std::uint32_t kCarPool = 0x1DB2AB0;        // 14 cars of 0xEE0 bytes
inline constexpr std::uint32_t kScratchpad = 0x70000000;    // the work record
inline constexpr std::uint32_t kRingSlots = particle_pool::kCursors;  // the next free slot of the small and of the large particle ring
inline constexpr std::uint32_t kLibraryPointer = 0x3182CC;  // the C library's record; its rand state is at +0x58
inline constexpr std::uint32_t kLibraryRandState = 0x58;
inline constexpr std::uint32_t kSpecTablePointer = spec_layout::kClassTablePointer;  // see thunks/spec_layout.h
inline constexpr std::uint32_t kSpecStride = spec_layout::kRecordStride, kSpecDataOffset = spec_layout::kDataOffset;
inline constexpr std::uint32_t kPlayerSpecWords = spec_layout::kPlayerList, kPlayerSpecStride = spec_layout::kPlayerEntryStride;
}  // namespace image_layout

// The memory of one call: RAM and scratchpad, as the oracle's snapshot has them.
struct ImageMemory {
  std::span<std::uint8_t> ram;
  std::span<std::uint8_t> scratchpad;
};

namespace image_detail {

inline constexpr std::uint32_t kPoolCars = static_cast<std::uint32_t>(sim::kMaxRaceCars);

inline bool inPool(std::uint32_t address) {
  return address >= image_layout::kCarPool && address < image_layout::kCarPool + kPoolCars * kCarBlockBytes;
}

// A guest word of a ref field to the aggregate's. `error` is set (with the field's name) for a pointer into the middle of a car.
inline std::uint32_t refOfWord(std::uint32_t word, const char* field, std::string& error) {
  if (!inPool(word)) return word;
  if ((word - image_layout::kCarPool) % kCarBlockBytes != 0) {
    error = std::string(field) + " points into the middle of a car";
    return word;
  }
  return (word - image_layout::kCarPool) / kCarBlockBytes + 1;
}
inline std::uint32_t wordOfRef(std::uint32_t ref) {
  return ref != 0 && ref <= kPoolCars ? image_layout::kCarPool + (ref - 1) * kCarBlockBytes : ref;
}

// The bytes of a block of the image, or null when it is not inside RAM or the scratchpad.
inline std::uint8_t* blockOf(const ImageMemory& memory, std::uint32_t address, std::uint32_t blockBytes) {
  if (address >= image_layout::kScratchpad)
    return address - image_layout::kScratchpad + blockBytes <= memory.scratchpad.size() ? memory.scratchpad.data() + (address - image_layout::kScratchpad) : nullptr;
  return address + blockBytes <= memory.ram.size() ? memory.ram.data() + address : nullptr;
}

// The places of the specifications in the image: the address of each one's data (0 for none), in the order of sim::SimData::specs.
struct SpecPlaces {
  std::array<std::uint32_t, sim::kSpecCount> data{};
};
inline std::uint32_t readWord(const ImageMemory& memory, std::uint32_t address);
inline SpecPlaces specPlaces(const ImageMemory& memory) {
  SpecPlaces places;
  const std::uint32_t table = readWord(memory, image_layout::kSpecTablePointer);
  if (table != 0)
    for (std::size_t s = 0; s < sim::kClassSpecCount; ++s)
      places.data[s] = table + static_cast<std::uint32_t>(s) * image_layout::kSpecStride + image_layout::kSpecDataOffset;
  for (std::size_t p = 0; p < sim::kPlayerSpecCount; ++p) {
    const std::uint32_t record = readWord(memory, image_layout::kPlayerSpecWords + static_cast<std::uint32_t>(p) * image_layout::kPlayerSpecStride);
    places.data[sim::kClassSpecCount + p] = record == 0 ? 0 : record + image_layout::kSpecDataOffset;
  }
  return places;
}

// The words of a car that point into a specification: the guest address is the specification's data plus `delta`, the ref is the specification's ref with
// the part (simstate.md 3.4). The player's word points at the record, 4 bytes before its data.
struct SpecField {
  std::uint32_t sim::CarBody::* member;
  std::int32_t delta;
  sim::SpecPart part;
};
inline constexpr std::array<SpecField, 5> kSpecFields = {{{&sim::CarBody::spec, 0, sim::SpecPart::Whole}, {&sim::CarBody::handling, spec_layout::kHandlingInData, sim::SpecPart::Handling},
                                                          {&sim::CarBody::engineData, spec_layout::kEngineInData, sim::SpecPart::Engine}, {&sim::CarBody::launchTuning, 0, sim::SpecPart::Whole},
                                                          {&sim::CarBody::corneringTuning, -4, sim::SpecPart::Whole}}};
inline constexpr std::uint32_t kLargestRef = 0xFFFFu;  // a word under this is a ref, not an address of the game's memory

inline void specRefsOfAddresses(sim::CarBody& body, const SpecPlaces& places) {
  for (const SpecField& field : kSpecFields) {
    const std::uint32_t word = body.*field.member;
    if (word == 0) continue;
    for (std::size_t s = 0; s < sim::kSpecCount; ++s)
      if (places.data[s] != 0 && places.data[s] + static_cast<std::uint32_t>(field.delta) == word) {
        body.*field.member = sim::specPartRef(sim::specRef(s), field.part);
        break;
      }
  }
}
// The record at `address`: every field of the map copied, the refs translated. A missing block leaves the record zero and says so.
template <class Record, std::size_t N>
Record loadRecord(const ImageMemory& memory, std::uint32_t address, const FieldMap<N>& map, std::uint32_t blockBytes, const char* what,
                  std::vector<std::string>& errors) {
  Record record{};
  const std::uint8_t* block = blockOf(memory, address, blockBytes);
  if (block == nullptr) {
    errors.push_back(std::string(what) + " is outside the image");
    return record;
  }
  auto* out = reinterpret_cast<std::uint8_t*>(&record);
  for (const FieldEntry& f : map) {
    if (f.convert == FieldConvert::EnvelopeWords) {
      std::uint16_t first, second;
      std::memcpy(&first, block + f.gameOffset, 2);
      std::memcpy(&second, block + f.gameOffset + 2, 2);
      const core::SoundEnvelope envelope = assets::decodeEnvelopeWords(first, second);
      std::memcpy(out + f.memberOffset, &envelope, sizeof envelope);
      continue;
    }
    std::memcpy(out + f.memberOffset, block + f.gameOffset, f.bytes);
    if (!f.isRef) continue;
    std::uint32_t word;
    std::memcpy(&word, out + f.memberOffset, 4);
    std::string error;
    word = refOfWord(word, f.name, error);
    if (!error.empty()) errors.push_back(std::string(what) + ": " + error);
    std::memcpy(out + f.memberOffset, &word, 4);
  }
  return record;
}

template <class Record, std::size_t N>
void storeRecord(const ImageMemory& memory, std::uint32_t address, const Record& record, const FieldMap<N>& map, std::uint32_t blockBytes) {
  std::uint8_t* block = blockOf(memory, address, blockBytes);
  if (block == nullptr) return;
  const auto* in = reinterpret_cast<const std::uint8_t*>(&record);
  for (const FieldEntry& f : map) {
    if (f.convert == FieldConvert::EnvelopeWords) {
      core::SoundEnvelope envelope;
      std::memcpy(&envelope, in + f.memberOffset, sizeof envelope);
      const EnvelopeWords words = encodeEnvelopeWords(envelope);
      const std::uint16_t second = words.second;
      std::memcpy(block + f.gameOffset, &words.first, 2);
      std::memcpy(block + f.gameOffset + 2, &second, 2);
      continue;
    }
    if (f.isRef) {
      std::uint32_t word;
      std::memcpy(&word, in + f.memberOffset, 4);
      word = wordOfRef(word);
      std::memcpy(block + f.gameOffset, &word, 4);
    } else {
      std::memcpy(block + f.gameOffset, in + f.memberOffset, f.bytes);
    }
  }
}

inline std::uint32_t readWord(const ImageMemory& memory, std::uint32_t address) {
  std::uint32_t word = 0;
  const std::uint8_t* at = blockOf(memory, address, 4);
  if (at != nullptr) std::memcpy(&word, at, 4);
  return word;
}

// Whether the original's race has been left: the flow's handler word (0x334E04) is neither the race's (0x20001) nor the demo's (0x20005) [measured: k5-finish-a, fs-demo-stock]. The word is the
// flow layer's; the simulation keeps `SimState::raceLeft` for it, and this is the test layer's reading of the oracle's.
inline std::uint32_t raceLeftIn(const ImageMemory& memory) {
  constexpr std::uint32_t kFlowHandlerWord = 0x334E04, kRaceHandler = 0x20001, kDemoHandler = 0x20005;
  const std::uint32_t handler = readWord(memory, kFlowHandlerWord);
  return handler != kRaceHandler && handler != kDemoHandler ? 1u : 0u;
}

// How long the flyover is, from the camera path section the game keeps for it: the end frame of the section's last record (0 when no section is set up: a state before the loader ran).
inline std::int32_t introLengthOf(const ImageMemory& memory) {
  const std::uint32_t section = readWord(memory, intro::kSection), records = readWord(memory, intro::kRecords);
  if (section == 0 || records == 0) return 0;
  const std::uint32_t count = readWord(memory, section + intro::kSectionCountOffset);
  if (count == 0 || count > intro::kLargestSectionCount) return 0;
  const std::uint32_t at = records + (count - 1) * intro::kRecordBytes + intro::kEndFrameInRecord;
  return static_cast<std::int32_t>((readWord(memory, at & ~3u) >> ((at & 2u) * 8)) & 0xFFFFu);
}

// Where the C library's rand state is: the record the library's pointer names, +0x58 (0 when the pointer is not set).
inline std::uint32_t libraryRandAddress(const ImageMemory& memory) {
  const std::uint32_t record = readWord(memory, image_layout::kLibraryPointer);
  return record == 0 ? 0 : record + image_layout::kLibraryRandState;
}

}  // namespace image_detail

// The pad slots of the race record (pad_slot.h): the guest pointer the original keeps for each player becomes the slot the state keeps. A pointer that names none of
// the three places is an error naming the slot, and the slot is then none.
inline constexpr std::uint32_t kLivePadWords = image_layout::kGlobalPointer - kGlobalWordsBelowGp + KAMATA_GAME_OFFSET(kGlobalWordsMap, sim::GlobalWords, livePad[0]);  // a halfword for each player
static_assert(kLivePadWords == image_layout::kGlobalPointer - 0x5914, "the live pad words are at gp - 0x5914 (thunk_2160a0.cpp)");
inline constexpr std::uint32_t kPadWordInCar = KAMATA_GAME_OFFSET(kCarMap, sim::Car, pulsePlanned) + 2;  // the high half: the car's own pad word
inline void padSlotsToSlots(sim::Race& race, const ImageMemory& memory, std::string& error) {
  for (std::size_t p = 0; p < std::size(race.padPointers); ++p) {
    const std::uint32_t word = race.padPointers[p], buffer = image_detail::readWord(memory, recordingBufferWord(static_cast<std::uint32_t>(p)));
    sim::PadSlot slot;
    if (word == 0) {
    } else if (word >= kLivePadWords && word < kLivePadWords + 2 * sim::kPadCount && (word - kLivePadWords) % 2 == 0) {
      slot = {sim::PadTarget::Live, (word - kLivePadWords) / 2};
    } else if (image_detail::inPool(word) && (word - image_layout::kCarPool) % kCarBlockBytes == kPadWordInCar) {
      slot = {sim::PadTarget::Car, (word - image_layout::kCarPool) / kCarBlockBytes + 1};
    } else if (buffer != 0 && word >= buffer && (word - buffer) % 2 == 0 && (word - buffer) / 2 <= sim::kMaxRecordingFrame) {
      slot = {sim::PadTarget::Recording, (word - buffer) / 2};
    } else {
      error = "padPointers[" + std::to_string(p) + "] points at no pad word";
    }
    race.padPointers[p] = sim::encodePadSlot(slot);
  }
}
inline void padSlotsToWords(sim::Race& race, const ImageMemory& memory) {
  for (std::size_t p = 0; p < std::size(race.padPointers); ++p) {
    const sim::PadSlot slot = sim::decodePadSlot(race.padPointers[p]);
    switch (slot.target) {
      case sim::PadTarget::None: race.padPointers[p] = 0; break;
      case sim::PadTarget::Live: race.padPointers[p] = kLivePadWords + 2 * slot.payload; break;
      case sim::PadTarget::Recording: race.padPointers[p] = image_detail::readWord(memory, recordingBufferWord(static_cast<std::uint32_t>(p))) + 2 * slot.payload; break;
      case sim::PadTarget::Car: race.padPointers[p] = slot.payload == 0 ? 0 : image_layout::kCarPool + (slot.payload - 1) * kCarBlockBytes + kPadWordInCar; break;
    }
  }
}

// The sound's references (sim/sound_record.h, simstate.md 9.9). A request slot is named by its number plus one (0: none). A voice's owner is the address of a handle
// word: the game's own (gp - 0x5A10) becomes `kGameHandleRef`; any other becomes the voice's number plus one and the word goes to the voice's `handles` entry. The
// original keeps the two directions of that link in agreement (fields-sound.md 2): a handle word that two voices name is a loader error. The addresses come
// back from the image the state is stored over (the reference image), as the specifications' do.
inline constexpr std::uint32_t kGameHandleAddress = image_layout::kGlobalPointer - sound_memory::kCurrentHandle;
inline sim::SlotRef slotRefOfAddress(std::uint32_t address, std::string& error) {
  if (address == 0) return 0;
  const std::uint32_t at = address - sound_memory::kRequestSlots;
  if (address < sound_memory::kRequestSlots || at % sound_memory::kRequestSlotStride != 0 || at / sound_memory::kRequestSlotStride >= sim::kRequestSlotCount) {
    error = "a request slot link names no request slot";
    return 0;
  }
  return at / sound_memory::kRequestSlotStride + 1;
}
inline std::uint32_t addressOfSlotRef(sim::SlotRef ref) {
  return ref == 0 ? 0 : sound_memory::kRequestSlots + (ref - 1) * sound_memory::kRequestSlotStride;
}
inline std::uint32_t ownerAddressInImage(const ImageMemory& memory, std::uint32_t voice) {
  return image_detail::readWord(memory, sound_memory::voiceAddress(static_cast<std::int32_t>(voice)) + sound_memory::kVoiceOwner);
}
inline void soundRefsToRefs(sim::SoundState& sound, const ImageMemory& memory, std::vector<std::string>& errors) {
  std::string error;
  for (sim::RequestSlot& slot : sound.requestSlots) {
    slot.previous = slotRefOfAddress(slot.previous, error);
    slot.next = slotRefOfAddress(slot.next, error);
  }
  sound.globals.queueStart = slotRefOfAddress(sound.globals.queueStart, error);
  sound.globals.queueEnd = slotRefOfAddress(sound.globals.queueEnd, error);
  if (!error.empty()) errors.push_back("the sound records: " + error);
  std::array<std::uint32_t, sim::kVoiceCount> owners{};
  for (std::uint32_t v = 0; v < sound.voices.size(); ++v) {
    const std::uint32_t address = sound.voices[v].owner;
    owners[v] = address;
    sound.handles[v].word = 0;
    if (address == 0) continue;
    if (address == kGameHandleAddress) {
      sound.voices[v].owner = sim::kGameHandleRef;
      continue;
    }
    for (std::uint32_t w = 0; w < v; ++w)
      if (owners[w] == address) errors.push_back("two voices name the handle word at one address");
    if (const auto car = car_sound_memory::handleRefOfAddress(address)) {  // a handle of the cars' sound: its word is in `carHandles`
      sound.voices[v].owner = *car;
      continue;
    }
    sound.voices[v].owner = v + 1;
    sound.handles[v].word = image_detail::readWord(memory, address);
    if ((sound.handles[v].word & 1) == 0 || ((sound.handles[v].word >> 2) & 63) != v) errors.push_back("a voice's owner is a handle word that does not name the voice back");
  }
  sound.handles[sound.voices.size()].word = image_detail::readWord(memory, kGameHandleAddress);
}

// The cars' sound (car_sound_map.h): the sound's part of the 20 cars' records and the two listeners', the words of the main loop's sound call, the engines' and effects' records and
// the handle words. A handle of a car's voice is a `HandleRef` into `carHandles`, bound by `sim::bindCarHandles` (the refs are a function of the place).
inline void carSoundFromImage(sim::SoundState& sound, const ImageMemory& memory, std::vector<std::string>& errors) {
  using namespace car_sound_memory;
  const auto word = [&](std::uint32_t address) { return image_detail::readWord(memory, address); };
  const auto byteAt = [&](std::uint32_t address) -> std::uint8_t {
    const std::uint8_t* at = image_detail::blockOf(memory, address, 1);
    if (at == nullptr) {
      errors.push_back("a word of the cars' sound is outside the image");
      return 0;
    }
    return *at;
  };
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car)
    sound.carRecords[car] = image_detail::loadRecord<sim::CarSoundRecord>(memory, recordAt(car), kCarSoundRecordMap, kRecordBytes, "a car's sound record", errors);
  for (std::uint32_t view = 0; view < 2; ++view)
    sound.listeners[view] = image_detail::loadRecord<sim::SoundListener>(memory, listenerAt(view), kSoundListenerMap, kListenerBytes, "a listener's record", errors);
  sound.carSound.fade = {static_cast<std::int8_t>(byteAt(kFade)), static_cast<std::int32_t>(word(kFade + 4)), static_cast<std::int32_t>(word(kFade + 8))};
  sound.carSound.running = static_cast<std::int32_t>(word(fromGpBelow(kRunningFromGp)));
  sound.startCountdown.asked = static_cast<std::int32_t>(word(fromGpBelow(kStartCountdownFromGp)));
  sound.carSound.marksEverywhere = byteAt(kMarksEverywhereByte);
  sound.carSound.reverb = {word(fromGpBelow(kReverbFromGp)), word(fromGpBelow(kReverbFromGp) + 4)};
  for (std::uint32_t listener = 0; listener < sim::kEngineListeners; ++listener)
    for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) {
      const std::uint32_t at = engineSlotsAt(car, listener);
      sim::EngineVoiceSlots& slots = sound.engineVoices[listener][car];
      slots.set = static_cast<std::int32_t>(word(at));
      for (std::uint32_t s = 0; s < sim::kEngineSets; ++s) slots.held[s] = byteAt(at + 4 + s);
      for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) slots.state[part] = byteAt(at + 6 + part);
      for (std::uint32_t i = 0; i < slots.tailPadding.size(); ++i) slots.tailPadding[i] = byteAt(at + 6 + sim::kEngineParts + i);
    }
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) {
    sim::CarEffectVoices& v = sound.carEffects.cars[car];
    v.surfaceTimer = static_cast<std::int32_t>(word(surfaceWordsAt(car)));
    v.surfaceKind = static_cast<std::int32_t>(word(surfaceWordsAt(car) + 4));
    v.rideTimer = static_cast<std::int32_t>(word(rideAt(car)));
    v.rideActive = static_cast<std::int32_t>(word(rideAt(car) + 4));
    v.markNode = static_cast<std::int32_t>(word(kMarkNodes + 4 * car));
    v.markDelay = static_cast<std::int32_t>(word(kMarkDelays + 4 * car));
  }
  for (std::uint32_t place = 0; place < sim::kPassingVoices; ++place) sound.carEffects.passing[place].car = static_cast<std::int32_t>(word(kPassingPool + kPassingBytes * place));
  sound.carEffects.toggle = static_cast<std::int32_t>(word(fromGpBelow(kToggleFromGp)));
  for (std::size_t i = 0; i < sim::car_handle::kCount; ++i) sound.carHandles[i].word = word(handleAddress(i));
  sim::bindCarHandles(sound.engineVoices, sound.carEffects);
}

// The cars' sound into an image: the words `carSoundFromImage` reads.
inline void carSoundToImage(const sim::SoundState& sound, const ImageMemory& memory) {
  using namespace car_sound_memory;
  const auto put = [&](std::uint32_t address, std::uint32_t value) {
    if (std::uint8_t* at = image_detail::blockOf(memory, address, 4)) std::memcpy(at, &value, 4);
  };
  const auto putByte = [&](std::uint32_t address, std::uint8_t value) {
    if (std::uint8_t* at = image_detail::blockOf(memory, address, 1)) *at = value;
  };
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) image_detail::storeRecord(memory, recordAt(car), sound.carRecords[car], kCarSoundRecordMap, kRecordBytes);
  for (std::uint32_t view = 0; view < 2; ++view) image_detail::storeRecord(memory, listenerAt(view), sound.listeners[view], kSoundListenerMap, kListenerBytes);
  putByte(kFade, static_cast<std::uint8_t>(sound.carSound.fade.direction));
  put(kFade + 4, static_cast<std::uint32_t>(sound.carSound.fade.count));
  put(kFade + 8, static_cast<std::uint32_t>(sound.carSound.fade.step));
  put(fromGpBelow(kRunningFromGp), static_cast<std::uint32_t>(sound.carSound.running));
  put(fromGpBelow(kStartCountdownFromGp), static_cast<std::uint32_t>(sound.startCountdown.asked));
  putByte(kMarksEverywhereByte, static_cast<std::uint8_t>(sound.carSound.marksEverywhere));
  put(fromGpBelow(kReverbFromGp), sound.carSound.reverb.first);
  put(fromGpBelow(kReverbFromGp) + 4, sound.carSound.reverb.second);
  for (std::uint32_t listener = 0; listener < sim::kEngineListeners; ++listener)
    for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) {
      const std::uint32_t at = engineSlotsAt(car, listener);
      const sim::EngineVoiceSlots& slots = sound.engineVoices[listener][car];
      put(at, static_cast<std::uint32_t>(slots.set));
      for (std::uint32_t s = 0; s < sim::kEngineSets; ++s) putByte(at + 4 + s, slots.held[s]);
      for (std::uint32_t part = 0; part < sim::kEngineParts; ++part) putByte(at + 6 + part, slots.state[part]);
      for (std::uint32_t i = 0; i < slots.tailPadding.size(); ++i) putByte(at + 6 + sim::kEngineParts + i, slots.tailPadding[i]);
    }
  for (std::uint32_t car = 0; car < sim::kEngineCars; ++car) {
    const sim::CarEffectVoices& v = sound.carEffects.cars[car];
    put(surfaceWordsAt(car), static_cast<std::uint32_t>(v.surfaceTimer));
    put(surfaceWordsAt(car) + 4, static_cast<std::uint32_t>(v.surfaceKind));
    put(rideAt(car), static_cast<std::uint32_t>(v.rideTimer));
    put(rideAt(car) + 4, static_cast<std::uint32_t>(v.rideActive));
    put(kMarkNodes + 4 * car, static_cast<std::uint32_t>(v.markNode));
    put(kMarkDelays + 4 * car, static_cast<std::uint32_t>(v.markDelay));
  }
  for (std::uint32_t place = 0; place < sim::kPassingVoices; ++place) put(kPassingPool + kPassingBytes * place, static_cast<std::uint32_t>(sound.carEffects.passing[place].car));
  put(fromGpBelow(kToggleFromGp), static_cast<std::uint32_t>(sound.carEffects.toggle));
  for (std::size_t i = 0; i < sim::car_handle::kCount; ++i) put(handleAddress(i), sound.carHandles[i].word);
}

// The three streamed slots with what the callbacks keep beside them, and the course words of the sound code. A slot whose voice number is not the one its place gives (47 less the slot) is refused:
// the port takes the voice from the place.
inline void soundExternalsFromImage(sim::SoundState& sound, const ImageMemory& memory, std::vector<std::string>& errors) {
  for (std::uint32_t slot = 0; slot < sim::kStreamSlotCount; ++slot) {
    const std::uint32_t address = sound_memory::channelAddress(static_cast<std::int32_t>(slot));
    if (image_detail::blockOf(memory, address, sound_memory::kChannelStride) == nullptr) {
      errors.push_back("a streamed slot is outside the image");
      continue;
    }
    sound.streams.slots[slot] = image_detail::loadRecord<sim::StreamSlot>(memory, address, kSoundChannelMap, sound_memory::kChannelStride, "a streamed slot", errors);
    if (sound.streams.slots[slot].open != 0 && *image_detail::blockOf(memory, address + 1, 1) != sim::kStreamFirstVoice - static_cast<std::int32_t>(slot))
      errors.push_back("a streamed slot names a voice other than 47 less its number");
    sound.streams.sent[slot] = image_detail::readWord(memory, sound_memory::streamSentAddress(slot));
    sound.streams.previousSent[slot] = image_detail::readWord(memory, sound_memory::kStreamPreviousSent + 4 * slot);
  }
  for (std::uint32_t half = 0; half < sound.streams.discRead.size(); ++half)
    sound.streams.discRead[half] = static_cast<std::int32_t>(image_detail::readWord(memory, sound_memory::kStreamDiscRead + 4 * half));
  const std::uint32_t gp = image_layout::kGlobalPointer;
  sound.streams.streamId = static_cast<std::int32_t>(image_detail::readWord(memory, sound_memory::kStreamId));
  sound.streams.archiveBase = image_detail::readWord(memory, gp - sound_memory::kStreamArchiveBase);
  sound.streams.bufferBase = image_detail::readWord(memory, sound_memory::kStreamBufferBase);
  sound.streams.bufferSize = static_cast<std::int32_t>(image_detail::readWord(memory, sound_memory::kStreamBufferSize));
  for (std::size_t i = 0; i < sound.streams.trackLevels.size(); ++i) sound.streams.trackLevels[i] = static_cast<std::int32_t>(image_detail::readWord(memory, sound_memory::kStreamTrackLevels + 4 * static_cast<std::uint32_t>(i)));
  sound.streams.musicLevel = static_cast<std::int32_t>(image_detail::readWord(memory, gp - sound_memory::kStreamMusicLevel));
  sound.streams.cueLevel = static_cast<std::int32_t>(image_detail::readWord(memory, gp - sound_memory::kStreamCueLevel));
  const auto byteAt = [&](std::uint32_t address) -> std::uint8_t {
    const std::uint8_t* at = image_detail::blockOf(memory, address, 1);
    if (at == nullptr) errors.push_back("a course word of the sound code is outside the image");
    return at == nullptr ? 0 : *at;
  };
  sound.course = {};
  sound.course.soundMode = static_cast<std::int8_t>(byteAt(sound_memory::kBusySignedByte));
  sound.course.positionNode = static_cast<std::uint16_t>(byteAt(sound_memory::kPositionNode) | (byteAt(sound_memory::kPositionNode + 1) << 8));
  sound.course.rangeSelector = byteAt(sound_memory::kRangeSelector);
}

// The ranked pairs of the race record (car, list index) are interleaved words, so the map cannot mark the cars as refs: the codec turns the even words.
inline void rankedPairsToRefs(sim::Race& race, std::string& error) {
  for (std::size_t k = 0; k < std::size(race.rankedPairs); k += 2) race.rankedPairs[k] = image_detail::refOfWord(race.rankedPairs[k], "rankedPairs", error);
}
inline void rankedPairsToWords(sim::Race& race) {
  for (std::size_t k = 0; k < std::size(race.rankedPairs); k += 2) race.rankedPairs[k] = image_detail::wordOfRef(race.rankedPairs[k]);
}

// A ref field that holds a word above any ref is a guest address no codec turned into a ref: the state would keep an address of the original's memory.
inline void refuseGuestWords(const sim::SimState& state, std::vector<std::string>& errors) {
  const auto scan = [&](const auto& record, const auto& map, const std::string& what) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(&record);
    for (const FieldEntry& f : map) {
      if (!f.isRef) continue;
      for (std::uint32_t k = 0; k * 4 < f.bytes; ++k) {
        std::uint32_t word;
        std::memcpy(&word, bytes + f.memberOffset + 4 * k, 4);
        if (word > image_detail::kLargestRef) errors.push_back(what + " " + f.name + " is a guest address that no codec turned into a ref");
      }
    }
  };
  for (std::size_t i = 0; i < state.cars.size(); ++i) scan(state.cars[i], kCarMap, "car " + std::to_string(i));
  scan(state.race, kRaceMap, "the race record");
}

// The aggregate from an image. Anything the image cannot give (a block outside it, a pointer into the middle of a car) is a line in `errors`; the
// state is returned either way, so that a caller can still look at the rest.
inline std::unique_ptr<sim::SimState> loadState(const ImageMemory& memory, std::vector<std::string>& errors) {
  using namespace image_detail;
  auto state = std::make_unique<sim::SimState>();
  std::memset(state.get(), 0, sizeof(sim::SimState));
  state->race = loadRecord<sim::Race>(memory, image_layout::kRace, kRaceMap, kRaceBlockBytes, "the hub and the world record", errors);
  if (std::string error; (rankedPairsToRefs(state->race, error), !error.empty())) errors.push_back("the race record: " + error);
  if (std::string error; (padSlotsToSlots(state->race, memory, error), !error.empty())) errors.push_back("the race record: " + error);
  state->words = loadRecord<sim::GlobalWords>(memory, image_layout::kGlobalPointer - kGlobalWordsBelowGp, kGlobalWordsMap, kGlobalWordsBlockBytes,
                                              "the data-section words", errors);
  for (std::uint32_t i = 0; i < kPoolCars; ++i)
    state->cars[i] = loadRecord<sim::Car>(memory, image_layout::kCarPool + i * kCarBlockBytes, kCarMap, kCarBlockBytes, "a car", errors);
  refuseGuestWords(*state, errors);
  for (std::uint32_t i = 0; i < sim::kPlayerTable; ++i) {
    state->status[i] = loadRecord<sim::PlayerStatus>(memory, player_status::recordOf(i), kPlayerStatusMap, player_status::kStride, "a player's status", errors);
    state->playerSounds[i] = loadRecord<sim::PlayerSoundRecord>(memory, player_sound::recordOf(i), kPlayerSoundMap, player_sound::kStride, "a player's sound record", errors);
  }
  for (std::uint32_t i = 0; i < sim::kPlayerSecondRecords; ++i)
    state->playerSeconds[i] = loadRecord<sim::PlayerSecondRecord>(memory, player_second::recordOf(i), kPlayerSecondMap, player_second::kStride, "a player's second record", errors);
  for (std::uint32_t i = 0; i < sim::kPadCount; ++i)
    state->pads[i] = loadRecord<sim::Pad>(memory, pad::recordOf(i), kPadMap, pad::kStride, "a pad record", errors);
  sim::SoundState& sound = state->sound;
  for (std::uint32_t i = 0; i < sound.voices.size(); ++i) {
    sound.voices[i] = loadRecord<sim::SoundVoice>(memory, sound_memory::voiceAddress(static_cast<std::int32_t>(i)), kSoundVoiceMap,
                                                 sound_memory::kVoiceStride, "a sound voice", errors);
    sound.voiceStates[i] = loadRecord<sim::VoiceStateWord>(memory, sound_memory::stateWordAddress(static_cast<std::int32_t>(i)), kVoiceStateWordMap,
                                                          sound_memory::kStateStride, "a voice state word", errors);
  }
  for (std::uint32_t i = 0; i < sound.ramps.size(); ++i)
    sound.ramps[i] = loadRecord<sim::SoundRamp>(memory, sound_memory::rampAddress(static_cast<std::int32_t>(i)), kSoundRampMap,
                                               sound_memory::kRampStride, "a sound ramp", errors);
  for (std::uint32_t i = 0; i < sound.requestSlots.size(); ++i)
    sound.requestSlots[i] = loadRecord<sim::RequestSlot>(memory, sound_memory::requestSlotAddress(static_cast<std::int32_t>(i)), kRequestSlotMap,
                                                        sound_memory::kRequestSlotStride, "a request slot", errors);
  sound.globals = loadRecord<sim::SoundGlobals>(memory, image_layout::kGlobalPointer - kSoundGlobalsBelowGp, kSoundGlobalsMap, kSoundGlobalsBlockBytes,
                                               "the sound globals", errors);
  for (std::uint32_t half = 0; half < sound.reverbs.size(); ++half)
    sound.reverbs[half] = loadRecord<sim::SoundReverb>(memory, sound_memory::reverbAddress(static_cast<std::int32_t>(half)), kSoundReverbMap, sound_memory::kReverbStride,
                                                      "a sound reverb", errors);
  sound.common = loadRecord<sim::SoundCommon>(memory, sound_memory::kCommon, kSoundCommonMap, 8, "the sound's master volume", errors);
  for (std::uint32_t view = 0; view < sim::kTrailViews; ++view)
    for (std::uint32_t slot = 0; slot < sim::kTrailSlots; ++slot) {
      const std::uint32_t base = trail_table::kBase + view * trail_table::kViewStride + slot * trail_table::kSlotStride;
      const std::uint8_t* record = blockOf(memory, base, trail_table::kSlotStride);
      if (record == nullptr) {
        errors.push_back("the trail table is outside the image");
        continue;
      }
      sim::TrailLevels& trail = state->facts.trailLevels[view][slot];
      for (std::uint32_t channel = 0; channel < sim::kTrailChannels; ++channel) {
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(sim::kTrailEntries); ++i) trail.levels[channel][i] = record[trail_table::kFirstLevel + channel + i * trail_table::kLevelStride];
        trail.finished[channel] = record[trail_table::kFirstFlag + channel];
      }
    }
  for (std::uint32_t g = 0; g < sound.groups.size(); ++g)
    sound.groups[g] = loadRecord<sim::SoundGroup>(memory, sound_memory::groupAddress(static_cast<std::int32_t>(g)), kSoundGroupMap, sound_memory::kGroupStride, "a sound group", errors);
  soundRefsToRefs(sound, memory, errors);
  soundExternalsFromImage(sound, memory, errors);
  carSoundFromImage(sound, memory, errors);
  state->libraryRandom = readWord(memory, libraryRandAddress(memory));
  state->end = loadRecord<sim::RaceEnd>(memory, race_end::kExitWord, kRaceEndMap, race_end::kBytes, "the race's exit word", errors);
  state->raceLeft = raceLeftIn(memory);
  state->intro = loadRecord<sim::IntroClock>(memory, intro::kClock, kIntroClockMap, intro::kClockBytes, "the flyover's clock", errors);
  state->particles.cursors = {static_cast<std::int32_t>(readWord(memory, image_layout::kRingSlots)), static_cast<std::int32_t>(readWord(memory, image_layout::kRingSlots + 4))};
  for (std::uint32_t i = 0; i < particle_pool::kSmallCount; ++i)
    state->particles.small[i] = loadRecord<sim::ParticleRecord>(memory, particle_pool::kSmallRing + i * particle_pool::kRecordBytes, kParticleMap, particle_pool::kRecordBytes, "a small-ring particle", errors);
  for (std::uint32_t i = 0; i < particle_pool::kLargeCount; ++i)
    state->particles.large[i] = loadRecord<sim::ParticleRecord>(memory, particle_pool::kLargeRing + i * particle_pool::kRecordBytes, kParticleMap, particle_pool::kRecordBytes, "a large-ring particle", errors);
  return state;
}

// The data the stages only read, from an image: the specifications of the cars, the class table and the players' (simstate.md 3), and the body of every car of
// the pool (the words the set-up wrote into its record and no function of the tree writes, D18: a slot nothing was built in holds what the image has there).
// A missing table is an error naming it.
inline std::unique_ptr<sim::SimData> loadData(const ImageMemory& memory, std::vector<std::string>& errors) {
  using namespace image_detail;
  auto data = std::make_unique<sim::SimData>();
  data->introLength = introLengthOf(memory);
  for (std::uint32_t i = 0; i < data->carBodies.size(); ++i)
    data->carBodies[i] = loadRecord<sim::CarBody>(memory, image_layout::kCarPool + i * kCarBlockBytes, kCarBodyMap, kCarBodyBlockBytes, "a car's body", errors);
  const SpecPlaces places = specPlaces(memory);
  for (std::uint32_t i = 0; i < data->carBodies.size(); ++i) {  // a body's pointers into a specification become refs (the pool's own pointers are none)
    specRefsOfAddresses(data->carBodies[i], places);
    for (const SpecField& field : kSpecFields)
      if (data->carBodies[i].*field.member > kLargestRef) errors.push_back("car body " + std::to_string(i) + " names a guest address that no codec turned into a ref");
  }
  // No table of class specifications is an error for a race that has computer cars (hub +0xB0); the modes that load none (the time attack, free run and the two-player race without
  // computers: the loader's entry is -1) have only the players' specifications.
  if (readWord(memory, image_layout::kSpecTablePointer) == 0 && readWord(memory, image_layout::kRace + 0xB0) != 0) {
    errors.push_back("the hub has no table of specifications");
    return data;
  }
  for (std::size_t i = 0; i < sim::kSpecCount; ++i) {
    if (places.data[i] == 0) continue;  // a player that is not in the race
    data->specs[i] = loadRecord<sim::CarSpec>(memory, places.data[i], kCarSpecMap, kCarSpecBlockBytes, "a car specification", errors);
    data->handlings[i] = loadRecord<sim::Handling>(memory, places.data[i] + spec_layout::kHandlingInData, kHandlingMap, handling::kBlockBytes,
                                                  "a handling record", errors);
    data->engines[i] = loadRecord<sim::EngineData>(memory, places.data[i] + spec_layout::kEngineInData, kEngineDataMap, engine_data::kBlockBytes, "an engine data record", errors);
    // The original scales a specification's handling record at the first car built from it: every specification is taken in that form.
    sim::scaleHandling(data->handlings[i], data->specs[i].handlingScaled, sim::kGameCarPhysicsConstants);
  }
  return data;
}

// The aggregate into an image: every field of every map is written, the bytes of the image that no map covers are left as they are. The refs to the
// specifications become addresses by the places of the specifications in `placesFrom` (the image itself, unless it is a blank one).
inline void storeState(const sim::SimState& state, const ImageMemory& memory, const ImageMemory& placesFrom) {
  using namespace image_detail;
  {
    sim::Race race = state.race;
    rankedPairsToWords(race);
    padSlotsToWords(race, placesFrom);
    storeRecord(memory, image_layout::kRace, race, kRaceMap, kRaceBlockBytes);
  }
  storeRecord(memory, image_layout::kGlobalPointer - kGlobalWordsBelowGp, state.words, kGlobalWordsMap, kGlobalWordsBlockBytes);
  for (std::uint32_t i = 0; i < kPoolCars; ++i) storeRecord(memory, image_layout::kCarPool + i * kCarBlockBytes, state.cars[i], kCarMap, kCarBlockBytes);
  for (std::uint32_t i = 0; i < sim::kPlayerTable; ++i) {
    storeRecord(memory, player_status::recordOf(i), state.status[i], kPlayerStatusMap, player_status::kStride);
    storeRecord(memory, player_sound::recordOf(i), state.playerSounds[i], kPlayerSoundMap, player_sound::kStride);
  }
  for (std::uint32_t i = 0; i < sim::kPlayerSecondRecords; ++i)
    storeRecord(memory, player_second::recordOf(i), state.playerSeconds[i], kPlayerSecondMap, player_second::kStride);
  for (std::uint32_t i = 0; i < sim::kPadCount; ++i) storeRecord(memory, pad::recordOf(i), state.pads[i], kPadMap, pad::kStride);
  const sim::SoundState& sound = state.sound;
  for (std::uint32_t i = 0; i < sound.voices.size(); ++i) {
    sim::SoundVoice voice = sound.voices[i];
    const bool carHandle = sim::car_handle::names(voice.owner);
    const std::uint32_t own = ownerAddressInImage(placesFrom, voice.owner == 0 || voice.owner == sim::kGameHandleRef || carHandle ? 0 : voice.owner - 1);
    voice.owner = voice.owner == 0 ? 0 : voice.owner == sim::kGameHandleRef ? kGameHandleAddress : carHandle ? car_sound_memory::handleAddress(sim::car_handle::indexOf(voice.owner)) : own;
    storeRecord(memory, sound_memory::voiceAddress(static_cast<std::int32_t>(i)), voice, kSoundVoiceMap, sound_memory::kVoiceStride);
    storeRecord(memory, sound_memory::stateWordAddress(static_cast<std::int32_t>(i)), sound.voiceStates[i], kVoiceStateWordMap, sound_memory::kStateStride);
    if (voice.owner != 0 && voice.owner != kGameHandleAddress && !carHandle)  // the word of the handle the voice owns: its owner's address is the reference image's
      if (std::uint8_t* word = blockOf(memory, voice.owner, 4)) std::memcpy(word, &sound.handles[i].word, 4);
  }
  if (std::uint8_t* word = blockOf(memory, kGameHandleAddress, 4)) std::memcpy(word, &sound.handles[sound.voices.size()].word, 4);
  carSoundToImage(sound, memory);
  for (std::uint32_t g = 0; g < sound.groups.size(); ++g)
    storeRecord(memory, sound_memory::groupAddress(static_cast<std::int32_t>(g)), sound.groups[g], kSoundGroupMap, sound_memory::kGroupStride);
  for (std::uint32_t half = 0; half < sound.reverbs.size(); ++half)
    storeRecord(memory, sound_memory::reverbAddress(static_cast<std::int32_t>(half)), sound.reverbs[half], kSoundReverbMap, sound_memory::kReverbStride);
  storeRecord(memory, sound_memory::kCommon, sound.common, kSoundCommonMap, 8);
  for (std::uint32_t slot = 0; slot < sim::kStreamSlotCount; ++slot) {
    storeRecord(memory, sound_memory::channelAddress(static_cast<std::int32_t>(slot)), sound.streams.slots[slot], kSoundChannelMap, sound_memory::kChannelStride);
    if (std::uint8_t* word = blockOf(memory, sound_memory::streamSentAddress(slot), 4)) std::memcpy(word, &sound.streams.sent[slot], 4);
    if (std::uint8_t* word = blockOf(memory, sound_memory::kStreamPreviousSent + 4 * slot, 4)) std::memcpy(word, &sound.streams.previousSent[slot], 4);
  }
  for (std::uint32_t half = 0; half < sound.streams.discRead.size(); ++half)
    if (std::uint8_t* word = blockOf(memory, sound_memory::kStreamDiscRead + 4 * half, 4)) std::memcpy(word, &sound.streams.discRead[half], 4);
  const auto putWord = [&](std::uint32_t address, const auto& value) {
    if (std::uint8_t* word = blockOf(memory, address, 4)) std::memcpy(word, &value, 4);
  };
  putWord(sound_memory::kStreamId, sound.streams.streamId);
  putWord(image_layout::kGlobalPointer - sound_memory::kStreamArchiveBase, sound.streams.archiveBase);
  putWord(sound_memory::kStreamBufferBase, sound.streams.bufferBase);
  putWord(sound_memory::kStreamBufferSize, sound.streams.bufferSize);
  for (std::size_t i = 0; i < sound.streams.trackLevels.size(); ++i) putWord(sound_memory::kStreamTrackLevels + 4 * static_cast<std::uint32_t>(i), sound.streams.trackLevels[i]);
  putWord(image_layout::kGlobalPointer - sound_memory::kStreamMusicLevel, sound.streams.musicLevel);
  putWord(image_layout::kGlobalPointer - sound_memory::kStreamCueLevel, sound.streams.cueLevel);
  for (std::uint32_t i = 0; i < sound.ramps.size(); ++i)
    storeRecord(memory, sound_memory::rampAddress(static_cast<std::int32_t>(i)), sound.ramps[i], kSoundRampMap, sound_memory::kRampStride);
  for (std::uint32_t i = 0; i < sound.requestSlots.size(); ++i) {
    sim::RequestSlot slot = sound.requestSlots[i];
    slot.previous = addressOfSlotRef(slot.previous);
    slot.next = addressOfSlotRef(slot.next);
    storeRecord(memory, sound_memory::requestSlotAddress(static_cast<std::int32_t>(i)), slot, kRequestSlotMap, sound_memory::kRequestSlotStride);
  }
  {
    sim::SoundGlobals globals = sound.globals;
    globals.queueStart = addressOfSlotRef(globals.queueStart);
    globals.queueEnd = addressOfSlotRef(globals.queueEnd);
    storeRecord(memory, image_layout::kGlobalPointer - kSoundGlobalsBelowGp, globals, kSoundGlobalsMap, kSoundGlobalsBlockBytes);
  }
  for (std::uint32_t view = 0; view < sim::kTrailViews; ++view)
    for (std::uint32_t slot = 0; slot < sim::kTrailSlots; ++slot) {
      std::uint8_t* record = blockOf(memory, trail_table::kBase + view * trail_table::kViewStride + slot * trail_table::kSlotStride, trail_table::kSlotStride);
      if (record == nullptr) continue;
      const sim::TrailLevels& trail = state.facts.trailLevels[view][slot];
      for (std::uint32_t channel = 0; channel < sim::kTrailChannels; ++channel) {
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(sim::kTrailEntries); ++i) record[trail_table::kFirstLevel + channel + i * trail_table::kLevelStride] = trail.levels[channel][i];
        record[trail_table::kFirstFlag + channel] = trail.finished[channel];
      }
    }
  if (std::uint8_t* slots = blockOf(memory, image_layout::kRingSlots, 8)) std::memcpy(slots, &state.particles.cursors, 8);
  for (std::uint32_t i = 0; i < particle_pool::kSmallCount; ++i) storeRecord(memory, particle_pool::kSmallRing + i * particle_pool::kRecordBytes, state.particles.small[i], kParticleMap, particle_pool::kRecordBytes);
  for (std::uint32_t i = 0; i < particle_pool::kLargeCount; ++i) storeRecord(memory, particle_pool::kLargeRing + i * particle_pool::kRecordBytes, state.particles.large[i], kParticleMap, particle_pool::kRecordBytes);
  storeRecord(memory, race_end::kExitWord, state.end, kRaceEndMap, race_end::kBytes);
  storeRecord(memory, intro::kClock, state.intro, kIntroClockMap, intro::kClockBytes);
  if (const std::uint32_t at = libraryRandAddress(memory); at != 0)
    if (std::uint8_t* word = blockOf(memory, at, 4)) std::memcpy(word, &state.libraryRandom, 4);
}

inline void storeState(const sim::SimState& state, const ImageMemory& memory) { storeState(state, memory, memory); }

// The image with the bit that no envelope field holds (bit 13 of the second envelope word, of every voice and of every group) cleared: what a state made from it stores back, so that the round trip of an
// image through the state is the identity on the cleared one.
inline void clearUnreadEnvelopeBits(const ImageMemory& memory) {
  const auto clear = [&](std::uint32_t address) {
    if (std::uint8_t* word = image_detail::blockOf(memory, address + 2, 2)) word[1] = static_cast<std::uint8_t>(word[1] & ~(kSecondWordUnreadBits >> 8));
  };
  for (std::int32_t v = 0; v < sim::kVoiceCount; ++v) clear(sound_memory::voiceAddress(v) + sound_memory::kVoiceEnvelope);
  for (std::uint32_t g = 0; g < sim::kSoundGroupCount; ++g) clear(sound_memory::groupAddress(static_cast<std::int32_t>(g)) + sound_memory::kGroupEnvelope);
}

}  // namespace kamata::v1

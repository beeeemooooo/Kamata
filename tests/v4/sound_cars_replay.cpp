#include "v4/sound_cars_replay.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <type_traits>
#include <variant>

#include "load/car_sound_load.h"
#include "v4/captured_image.h"
#include "v4/car_sound_entry_step.h"

namespace kamata::v4 {
namespace {

constexpr std::uint32_t kCarsSound = 0x29F990, kFlush = 0x294F08, kTree = 0x2045E8;
constexpr std::uint32_t kGp = v1::image_layout::kGlobalPointer;
constexpr std::uint8_t kFillA = 0xA5, kFillB = 0x5A;
constexpr std::size_t kMaxDifferences = 12, kMaxNotes = 5;

std::string hex(std::uint32_t value) {
  char text[16];
  std::snprintf(text, sizeof text, "0x%X", value);
  return text;
}

// The place of the game's memory an address belongs to, for the report.
std::string placeOf(std::uint32_t a) {
  namespace m = v1::car_sound_memory;
  const auto within = [&](std::uint32_t first, std::uint32_t bytes) { return a >= first && a < first + bytes; };
  if (within(m::kRecords, sim::kEngineCars * m::kRecordBytes)) return "car record " + std::to_string((a - m::kRecords) / m::kRecordBytes) + " +" + hex((a - m::kRecords) % m::kRecordBytes);
  if (within(m::kListeners, 2 * m::kListenerBytes)) return "listener " + std::to_string((a - m::kListeners) / m::kListenerBytes) + " +" + hex((a - m::kListeners) % m::kListenerBytes);
  if (within(m::kEngineSlots, 2 * m::kEngineListenerBytes)) return "engine record car " + std::to_string((a - m::kEngineSlots) % m::kEngineListenerBytes / m::kEngineSlotBytes) + " listener " + std::to_string((a - m::kEngineSlots) / m::kEngineListenerBytes) + " +" + hex((a - m::kEngineSlots) % m::kEngineListenerBytes % m::kEngineSlotBytes);
  if (within(m::kPassingPool, 0x630)) return "effect tables +" + hex(a - m::kPassingPool);
  if (within(v1::sound_memory::kVoices, 48 * v1::sound_memory::kVoiceStride)) return "voice " + std::to_string((a - v1::sound_memory::kVoices) / v1::sound_memory::kVoiceStride) + " +" + hex((a - v1::sound_memory::kVoices) % v1::sound_memory::kVoiceStride);
  if (within(v1::sound_memory::kStateTable, 48 * v1::sound_memory::kStateStride)) return "voice state word " + std::to_string((a - v1::sound_memory::kStateTable) / v1::sound_memory::kStateStride);
  if (within(0x1D72300, 0x1870)) return "sound block +" + hex(a - 0x1D72300);
  if (a >= kGp - 0x8000 && a < kGp + 0x8000) return a < kGp ? "gp - " + hex(kGp - a) : "gp + " + hex(a - kGp);
  return "other " + hex(a & ~0xFFFu) + "...";
}

// What readCarSoundData reads the words of: an image of the oracle's captured memory.
struct ImageWords {
  const CapturedImage& image;
  float f32(std::uint32_t address) const { return image.real(address); }
  std::int32_t s32(std::uint32_t address) const { return static_cast<std::int32_t>(image.word(address)); }
};

std::vector<std::uint32_t> wordsOf(const sim::CarSoundData& data) {
  static_assert(sizeof(sim::CarSoundData) % 4 == 0);
  std::vector<std::uint32_t> words(sizeof(sim::CarSoundData) / 4);
  std::memcpy(words.data(), &data, sizeof data);
  return words;
}

void noteOnce(CarsReplayResult& result, std::string text) {
  if (result.notes.size() < kMaxNotes) result.notes.push_back(std::move(text));
}

struct Windows {
  const oracle_import::OracleSoundEntryState* entry = nullptr;
  const oracle_import::OracleSoundExitState* exit = nullptr;
};

}  // namespace

CarsReplayResult replayCarsOnTrace(const oracle_import::OracleSoundTrace& trace, const sim::SoundData& real, bool mutate) {
  CarsReplayResult result;
  CapturedImage unionA(kFillA), unionB(kFillB);
  CarsEntryStep stepper(real);
  bool mutated = false;

  const auto replayWindow = [&](const oracle_import::OracleSoundEntryState& entry, const oracle_import::OracleSoundExitState& exit, const oracle_import::OracleSoundEntryState& flush,
                                std::uint32_t tick) {
    const CarsEntryStep::Outcome outcome = stepper.step(entry, mutate && !mutated);
    if (outcome.status == CarsEntryStep::Status::OutsideMemory) {
      result.error = "tick " + std::to_string(tick) + ": a region of the entry state lies outside the memory";
      return;
    }
    ++result.windows;
    if (!outcome.loaderNote.empty()) {
      ++result.loaderNotes;
      noteOnce(result, "tick " + std::to_string(tick) + ": the loader says: " + outcome.loaderNote);
    }
    result.windowsWithCars += outcome.anyCar;
    mutated = mutated || outcome.mutated;
    if (outcome.status == CarsEntryStep::Status::Refused) {
      ++result.refusedByPort;
      noteOnce(result, "tick " + std::to_string(tick) + ": the port refused: " + outcome.refusal);
      return;
    }
    bool differs = false;
    const auto compare = [&](const std::vector<oracle_import::OracleSoundRegion>& regions, const char* which) {
      for (const oracle_import::OracleSoundRegion& region : regions) {
        for (std::size_t i = 0; i < region.bytes.size(); ++i) {
          const std::uint32_t address = region.address + static_cast<std::uint32_t>(i);
          const std::uint8_t a = stepper.portByteA(address), b = stepper.portByteB(address), expected = region.bytes[i];
          // A byte is the port's to answer for when the entry held it (the loader read it) or the step changed it; any other is a word the loader read as zero because the entry did
          // not hold it, and which the step did not touch: nothing is known of it.
          const bool covered = stepper.covered(address);
          const bool changed = stepper.changed(address);
          if (!covered && !changed) {
            ++result.bytesNotCompared;
            const bool inExit = &regions == &exit.regions;
            (inExit ? result.uncomparedExit : result.uncomparedFlush).insert(address);
            (inExit ? result.valuesExit : result.valuesFlush)[address].insert(expected);
            continue;
          }
          if (changed) ++result.bytesChangedByPort;
          ++result.bytesCompared;
          if (expected != stepper.entryByte(address)) ++result.bytesChangedByGame;
          if (a == expected && b == expected) continue;
          differs = true;
          const std::string place = placeOf(address);
          ++result.differencesByPlace[place];
          result.firstTickByPlace.emplace(place, tick);
          if (result.differences.size() < kMaxDifferences)
            result.differences.push_back("tick " + std::to_string(tick) + " (" + which + ") " + hex(address) + " (" + place + "): the oracle " + hex(expected) + ", the port " + hex(a) + (a != b ? " / " + hex(b) : ""));
        }
      }
    };
    compare(exit.regions, "the cars' sound's exit");
    compare(flush.regions, "the flush's entry");
    result.differingWindows += differs;
  };

  Windows window;
  for (const oracle_import::OracleSoundTick& tick : trace.ticks) {
    // The simulation runs the cars' sound in the race, where the game calls the update tree: the other ticks are the game's own loading and menus.
    bool inRace = false;
    for (const oracle_import::OracleSoundRecord& record : tick.records)
      if (const auto* mark = std::get_if<oracle_import::OracleSoundMark>(&record)) inRace = inRace || mark->address == kTree;
    if (!inRace) {
      ++result.windowsOutsideRace;
      continue;
    }
    for (const oracle_import::OracleSoundRecord& record : tick.records) {
      if (!result.error.empty()) return result;
      if (const auto* entry = std::get_if<oracle_import::OracleSoundEntryState>(&record)) {
        if (entry->function == kCarsSound) {
          window = {entry, nullptr};
          unionA.add(entry->regions);
          unionB.add(entry->regions);
        } else if (entry->function == kFlush && window.entry != nullptr && window.exit != nullptr) {
          replayWindow(*window.entry, *window.exit, *entry, tick.counter);
          window = {};
        }
      } else if (const auto* exit = std::get_if<oracle_import::OracleSoundExitState>(&record)) {
        if (exit->function == kCarsSound && window.entry != nullptr) window.exit = exit;
      }
    }
    window = {};
  }

  // The constants the loader read from the executable against the words the trace captured (a word that both fills read alike was captured).
  if (result.windows != 0) {
    ImageWords wordsA{unionA}, wordsB{unionB};
    const std::vector<std::uint32_t> a = wordsOf(load::readCarSoundData(wordsA)), b = wordsOf(load::readCarSoundData(wordsB));
    sim::CarSoundData loaded = real.cars;
    loaded.loaded = 0;
    loaded.enginePercents = {};
    loaded.engineCeilings = {};
    const std::vector<std::uint32_t> l = wordsOf(loaded);
    for (std::size_t i = 0; i < a.size(); ++i) {
      if (a[i] != b[i]) continue;
      ++result.constantsCaptured;
      if (a[i] != l[i]) {
        ++result.constantsDiffering;
        if (result.constantDifferences.size() < kMaxNotes) result.constantDifferences.push_back("word " + std::to_string(i) + " of the constants: the loader " + hex(l[i]) + ", the trace " + hex(a[i]));
      }
    }
  }
  return result;
}

}  // namespace kamata::v4

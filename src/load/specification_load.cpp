#include "load/specification_load.h"

#include <array>
#include <climits>
#include <string>

#include "core/float_bits.h"
#include "sim/car_physics.h"

namespace kamata::load {
namespace {

// The tables of the executable the entry numbers come from: the first entries of the class tables (the Grand Prix and the demo) and the players' (from index 4).
constexpr std::uint32_t kEntryTable = 0x2F2828, kEntryTableLength = 19, kFirstPlayerIndex = 4;

// A record of the class table is 0x114 bytes and its data starts 4 bytes in (the record's first word is not read); a player's entry is one record, 0x10C bytes.
constexpr std::size_t kClassRecordBytes = 0x114, kDataOffset = 4, kClassTableBytes = kClassRecordBytes * sim::kClassSpecCount + 4, kPlayerEntryBytes = 0x10C;
// What the game reads of a specification: the data (0x118 bytes with the two words after it) and, in it, the engine data and the handling record.
constexpr std::size_t kReadBytes = kClassRecordBytes + 4;
constexpr std::size_t kEngineInData = 0x1C, kHandlingInData = 0xD0;
// The two words of a class record (from its start) that the installer adds to the mass and to the twenty values of the torque curve. The first is the same
// word as `CarSpec::steerResponse` (data +0x104): the game adds a steering value to the mass.
constexpr std::size_t kMassTuning = 0x108, kTorqueTuning = 0x10C;

// The numbers of state 2 of the loader: seven groups to a class, the first entries of the modes' ranges (the duel and Pac-Man share one, the two-player race has one entry).
constexpr std::int64_t kGroupsPerClass = 7, kOpponentEntry = 0xD1, kTrialEntry = 0xBC, kTwoPlayerEntry = 0xD7, kDemoEntry = 0x23;

// The bytes of an entry, with the words after its end read as zero up to `limit` (the rest of the entry's last sector: the disc fills it with zeros, verified
// for the entries 62 to 242). A read past `limit` is a failure that `ok` reports; the offsets are from the start of the entry.
class EntryBytes {
 public:
  EntryBytes(std::span<const std::uint8_t> entry, std::size_t limit) : entry_(entry), limit_(limit) {}

  std::uint32_t u32(std::size_t offset) {
    if (offset + 4 > limit_) {
      ok_ = false;
      return 0;
    }
    std::uint32_t word = 0;
    for (std::size_t i = 0; i < 4; ++i) word |= static_cast<std::uint32_t>(offset + i < entry_.size() ? entry_[offset + i] : 0) << (8 * i);
    return word;
  }
  std::int32_t s32(std::size_t offset) { return static_cast<std::int32_t>(u32(offset)); }
  float f32(std::size_t offset) { return core::bitsToFloat(u32(offset)); }
  bool ok() const { return ok_; }

 private:
  std::span<const std::uint8_t> entry_;
  std::size_t limit_;
  bool ok_ = true;
};

sim::CarSpec readSpec(EntryBytes& e, std::size_t data) {
  sim::CarSpec spec{};
  spec.steeringMode = e.s32(data + 0x4);
  spec.lookAhead = e.f32(data + 0x8);
  spec.mass = e.f32(data + 0xC);
  spec.wheelSize = e.f32(data + 0x10);
  spec.damperRisingBase = e.f32(data + 0x14);
  spec.damperFallingBase = e.f32(data + 0x18);
  spec.handlingScaled = e.u32(data + 0xEC);
  spec.corneringPush = e.f32(data + 0xF0);
  spec.corneringLimit = e.f32(data + 0xF4);
  spec.corneringSlide = e.f32(data + 0xF8);
  spec.steerBlend = e.f32(data + 0xFC);
  spec.steerMix = e.f32(data + 0x100);
  spec.steerResponse = e.f32(data + 0x104);
  spec.aiFactor = e.f32(data + 0x10C);
  spec.launchShare = e.f32(data + 0x110);
  return spec;
}

sim::Handling readHandling(EntryBytes& e, std::size_t data) {
  const std::size_t at = data + kHandlingInData;
  return {e.f32(at + 0x04), e.f32(at + 0x08), e.f32(at + 0x0C), e.f32(at + 0x10), e.f32(at + 0x14), e.f32(at + 0x18)};
}

sim::EngineData readEngine(EntryBytes& e, std::size_t data) {
  const std::size_t at = data + kEngineInData;
  sim::EngineData engine{};
  for (std::size_t i = 0; i < engine.torqueCurve.size(); ++i) engine.torqueCurve[i] = e.f32(at + 0x04 + 4 * i);
  for (std::size_t i = 0; i < engine.gearRatios.size(); ++i) engine.gearRatios[i] = e.f32(at + 0x54 + 4 * i);
  engine.driveScale = e.f32(at + 0x74);
  engine.gearCount = e.s32(at + 0x78);
  engine.redline = e.f32(at + 0x7C);
  engine.idle = e.f32(at + 0x80);
  engine.outputScale = e.f32(at + 0x84);
  engine.inertia = e.f32(at + 0x88);
  engine.drag = e.f32(at + 0x8C);
  for (std::size_t i = 0; i < engine.shiftRevs.size(); ++i) engine.shiftRevs[i] = e.f32(at + 0x90 + 4 * i);
  engine.brakeGain = e.f32(at + 0xB0);
  return engine;
}

// The specification of the record whose data starts at `data`. Fails for a gear count the engine data cannot hold.
core::Outcome<Specification> readSpecification(EntryBytes& e, std::size_t data) {
  Specification out;
  out.spec = readSpec(e, data);
  out.engine = readEngine(e, data);
  out.handling = readHandling(e, data);
  if (out.engine.gearCount < 1 || out.engine.gearCount > static_cast<std::int32_t>(sim::kMaxGears)) {
    return core::Outcome<Specification>::failure("a specification has " + std::to_string(out.engine.gearCount) + " gears, the engine data holds 1 to " +
                                                 std::to_string(sim::kMaxGears));
  }
  return core::Outcome<Specification>::success(out);
}

// The one-time scaling of a handling record that the original does at the first car built from its specification, applied to every specification.
void scale(Specification& specification) { sim::scaleHandling(specification.handling, specification.spec.handlingScaled, sim::kGameCarPhysicsConstants); }

// An entry number from the game's arithmetic: the original adds 32-bit words, this checks that the sum fits.
core::Outcome<std::optional<std::uint32_t>> entryNumber(std::int64_t number) {
  using Result = core::Outcome<std::optional<std::uint32_t>>;
  if (number < 0) return Result::success(std::nullopt);
  if (number > INT32_MAX) return Result::failure("the class table choice makes the entry number " + std::to_string(number));
  return Result::success(static_cast<std::uint32_t>(number));
}

}  // namespace

core::Outcome<std::optional<std::uint32_t>> classTableEntry(const assets::ExecutableImage& image, const ClassTableChoice& choice) {
  using Result = core::Outcome<std::optional<std::uint32_t>>;
  assets::ImageReader reader(image);
  bool indexed = true;  // false when the choice is not an index of the executable's table
  const auto first = [&](std::int32_t index) -> std::int64_t {
    if (index < 0 || index >= static_cast<std::int32_t>(kEntryTableLength)) {
      indexed = false;
      return 0;
    }
    return reader.s32(kEntryTable + 4 * static_cast<std::uint32_t>(index));
  };
  const std::int64_t selection = choice.difficulty, classWord = choice.classWord, group = choice.group;
  std::int64_t entry = -1;
  switch (choice.mode) {
    case core::RaceMode::GrandPrix: entry = first(choice.difficulty) + classWord * kGroupsPerClass + group; break;
    case core::RaceMode::Duel:
    case core::RaceMode::PacMan: entry = selection + kOpponentEntry; break;
    case core::RaceMode::NinetyNineTrial: entry = selection * kGroupsPerClass + group + kTrialEntry; break;
    case core::RaceMode::TwoPlayers: entry = classWord == 0 ? -1 : kTwoPlayerEntry; break;
    case core::RaceMode::Demo: entry = first(classWord == 0 ? 0 : 1) + group + kDemoEntry; break;
    case core::RaceMode::TimeAttack:
    case core::RaceMode::FreeRun: break;  // no class table (the word is -1)
  }
  if (!indexed) {
    return Result::failure("the class table choice (mode " + std::to_string(core::word(choice.mode)) + ") indexes the executable's table out of its " + std::to_string(kEntryTableLength) +
                           " entries");
  }
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  return entryNumber(entry);
}

core::Outcome<std::uint32_t> playerSpecEntry(const assets::ExecutableImage& image, const PlayerChoice& choice) {
  using Result = core::Outcome<std::uint32_t>;
  if (choice.carClass < 0 || kFirstPlayerIndex + static_cast<std::uint32_t>(choice.carClass) >= kEntryTableLength) {
    return Result::failure("the player's car class " + std::to_string(choice.carClass) + " is not one of the executable's table");
  }
  assets::ImageReader reader(image);
  const std::int64_t entry = std::int64_t{reader.s32(kEntryTable + 4 * (kFirstPlayerIndex + static_cast<std::uint32_t>(choice.carClass)))} + choice.variant;
  if (const core::Status status = reader.status(); !status.ok()) return Result::failure(status.error);
  if (entry < 0 || entry > INT32_MAX) return Result::failure("the player's variant " + std::to_string(choice.variant) + " makes the entry number " + std::to_string(entry));
  return Result::success(static_cast<std::uint32_t>(entry));
}

core::Outcome<std::array<Specification, sim::kClassSpecCount>> loadClassSpecifications(std::span<const std::uint8_t> entry) {
  using Result = core::Outcome<std::array<Specification, sim::kClassSpecCount>>;
  if (entry.size() != kClassTableBytes) return Result::failure("the class table is " + std::to_string(entry.size()) + " bytes, not " + std::to_string(kClassTableBytes));
  EntryBytes bytes(entry, entry.size());
  std::array<Specification, sim::kClassSpecCount> classes;
  for (std::size_t c = 0; c < classes.size(); ++c) {
    const std::size_t record = c * kClassRecordBytes;
    auto made = readSpecification(bytes, record + kDataOffset);
    if (!made.ok()) return Result::failure("class " + std::to_string(c) + ": " + made.error);
    Specification& specification = made.value;
    // The installer (0x215D28) adds the tuning to the values it follows and holds the twenty torque values at zero or above.
    specification.spec.mass = specification.spec.mass + bytes.f32(record + kMassTuning);
    const float torqueTuning = bytes.f32(record + kTorqueTuning);
    for (float& torque : specification.engine.torqueCurve) {
      torque = torque + torqueTuning;
      if (torque < 0.0f) torque = 0.0f;
    }
    scale(specification);
    classes[c] = specification;
  }
  if (!bytes.ok()) return Result::failure("a class record reads past the table");
  return Result::success(classes);
}

core::Outcome<Specification> loadPlayerSpecification(std::span<const std::uint8_t> entry) {
  using Result = core::Outcome<Specification>;
  if (entry.size() != kPlayerEntryBytes) return Result::failure("a player's specification is " + std::to_string(entry.size()) + " bytes, not " + std::to_string(kPlayerEntryBytes));
  EntryBytes bytes(entry, kReadBytes);
  auto made = readSpecification(bytes, kDataOffset);
  if (!made.ok()) return made;
  if (!bytes.ok()) return Result::failure("a player's specification reads past its entry");
  scale(made.value);
  return made;
}

void placeSpecification(sim::SimData& data, std::size_t slot, const Specification& specification) {
  data.specs[slot] = specification.spec;
  data.handlings[slot] = specification.handling;
  data.engines[slot] = specification.engine;
}

}  // namespace kamata::load

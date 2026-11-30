// The field maps of the records of src/sim (tests/v1/thunks/*_map.h) against guest memory. The shape of a map (inside its block, no shared byte,
// the whole record) is a static_assert in the map's header (`validMap`); here, for every record kind: a record read and written to a zeroed block
// gives the mapped bytes and nothing else (docs/behaviour/simstate.md 5.2), and `writeChanges` stores exactly the piece of the field that
// changed, field by field.
#include <cstdio>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#include "check.h"
#include "envelope_words.h"
#include "moved_fields.h"
#include "thunks/car_list_view.h"
#include "thunks/car_neighbour_view.h"
#include "thunks/car_body_map.h"
#include "thunks/car_map.h"
#include "thunks/contact_car_view.h"
#include "thunks/driver_globals.h"
#include "thunks/engine_data_map.h"
#include "thunks/frame_map.h"
#include "thunks/handling_map.h"
#include "thunks/pad_map.h"
#include "thunks/player_second_map.h"
#include "thunks/player_sound_map.h"
#include "thunks/player_status_map.h"
#include "thunks/global_words_map.h"
#include "thunks/race_map.h"
#include "thunks/road_map.h"
#include "thunks/search_map.h"
#include "thunks/particle_map.h"
#include "thunks/spark_map.h"
#include "thunks/sound_map.h"
#include "thunks/wheel_body_map.h"
#include "thunks/wheel_map.h"
#include "thunks/world_globals.h"
#include "v0_case.h"

using namespace kamata::v1;

int g_failures = 0;

namespace {

// the helper that gives a member's place from the map (field_map.h): the offsets the adapters used to hard-code
static_assert(KAMATA_GAME_OFFSET(kCarMap, kamata::sim::Car, angles) == 0x20);
static_assert(KAMATA_GAME_OFFSET(kCarMap, kamata::sim::Car, carPosition) == 0x10);

constexpr std::uint32_t kSource = v0case::kWindow + 0x100u, kTarget = v0case::kWindow + 0x2100u;  // 0x2000 apart: a block of up to 8 KiB

// Two places in guest memory hold the words of the same envelope (the second word's bit 13 aside).
bool wordsSay(const std::uint8_t* first, const std::uint8_t* second) {
  std::uint16_t a[2], b[2];
  std::memcpy(a, first, 4);
  std::memcpy(b, second, 4);
  return kamata::assets::decodeEnvelopeWords(a[0], a[1]) == kamata::assets::decodeEnvelopeWords(b[0], b[1]);
}

// writeChanges of an envelope field: a changed member stores its two words (the second word's bit 13 clear), and nothing else.
template <class Record, std::size_t N>
void checkEnvelopeStore(Call& call, std::uint8_t* ram, const Record& record, const FieldEntry& f, const FieldMap<N>& map, std::uint32_t blockBytes, const char* name) {
  Record changed = record;
  auto* bytes = reinterpret_cast<std::uint8_t*>(&changed);
  kamata::core::SoundEnvelope envelope;
  std::memcpy(&envelope, bytes + f.memberOffset, sizeof envelope);
  envelope.attackRate = static_cast<std::uint8_t>(envelope.attackRate ^ 0x15);
  envelope.sustainDirection = envelope.sustainDirection == kamata::core::EnvelopeDirection::Fall ? kamata::core::EnvelopeDirection::Rise : kamata::core::EnvelopeDirection::Fall;
  envelope.releaseRate = static_cast<std::uint8_t>(envelope.releaseRate ^ 0x0A);
  std::memcpy(bytes + f.memberOffset, &envelope, sizeof envelope);
  std::memset(ram + kTarget, 0xA5, blockBytes);
  writeChanges(call, kTarget, record, changed, map);
  std::vector<std::uint8_t> expected(blockBytes, 0xA5);
  const EnvelopeWords words = encodeEnvelopeWords(envelope);
  std::memcpy(expected.data() + f.gameOffset, &words.first, 2);
  std::memcpy(expected.data() + f.gameOffset + 2, &words.second, 2);
  const bool exact = std::memcmp(ram + kTarget, expected.data(), blockBytes) == 0;
  if (!exact) std::printf("FAIL %s: writeChanges of the envelope %s stored something else\n", name, f.name);
  CHECK(exact);
}

template <class Record, std::size_t N>
void checkRecordKind(const FieldMap<N>& map, std::uint32_t blockBytes, const char* name) {
  v0case::Side side;
  kamata::v0::Rng rng(12345);
  side.mem.fill_noise(kSource, blockBytes, rng);
  Call call(side.mem.base(), &side.ctx, &side.runtime);
  std::uint8_t* ram = side.mem.base();

  // writeRecord into a zeroed block: the mapped bytes equal the source's, every other byte stays zero
  const Record record = readRecord<Record>(call, kSource, map);
  std::memset(ram + kTarget, 0, blockBytes);
  writeRecord(call, kTarget, record, map);
  std::vector<bool> mapped(blockBytes, false), converted(blockBytes, false);
  for (const FieldEntry& f : map)
    for (std::uint32_t i = 0; i < gameBytesOf(f); ++i) (f.convert == FieldConvert::None ? mapped : converted)[f.gameOffset + i] = true;
  bool roundTrip = true;
  for (std::uint32_t i = 0; i < blockBytes; ++i) roundTrip = roundTrip && (converted[i] || ram[kTarget + i] == (mapped[i] ? ram[kSource + i] : 0));
  for (const FieldEntry& f : map)  // an envelope's words come back as the same envelope (the second word's bit 13 is the one thing they do not say)
    if (f.convert == FieldConvert::EnvelopeWords) roundTrip = roundTrip && wordsSay(ram + kSource + f.gameOffset, ram + kTarget + f.gameOffset);
  if (!roundTrip) std::printf("FAIL %s: the round trip changed a byte\n", name);
  CHECK(roundTrip);

  // writeChanges, one field at a time, for a change in its first piece and in its last: that piece is the only thing stored
  CHECK(blockBytes <= kTarget - kSource);  // the two blocks do not overlap
  for (const FieldEntry& f : map) {
    if (f.convert == FieldConvert::EnvelopeWords) {
      checkEnvelopeStore(call, ram, record, f, map, blockBytes, name);
      continue;
    }
    for (const std::uint32_t changedByte : {0u, f.bytes - 1}) {
      std::memset(ram + kTarget, 0xA5, blockBytes);
      Record changed = record;
      auto* bytes = reinterpret_cast<std::uint8_t*>(&changed);
      bytes[f.memberOffset + changedByte] ^= 0x5C;
      writeChanges(call, kTarget, record, changed, map);
      std::vector<std::uint8_t> expected(blockBytes, 0xA5);
      std::uint32_t pieceAt = 0, piece = 0;  // fields move in words, then a halfword, then a byte (a field of three bytes, the particle's colour, is a halfword and a byte)
      record_io_detail::eachPiece(f, [&](std::uint32_t at, std::uint32_t n) {
        if (changedByte >= at && changedByte < at + n) {
          pieceAt = at;
          piece = n;
        }
      });
      for (std::uint32_t i = 0; i < piece; ++i) expected[f.gameOffset + pieceAt + i] = bytes[f.memberOffset + pieceAt + i];
      const bool exact = std::memcmp(ram + kTarget, expected.data(), blockBytes) == 0;
      if (!exact) std::printf("FAIL %s: writeChanges of %s%s%s (byte %u) stored something else\n", name, f.group ? f.group : "", f.group ? ("[" + std::to_string(f.element) + "].").c_str() : "", f.name, changedByte);
      CHECK(exact);
    }
  }
}

// The envelope's words and the envelope say the same (the map's conversion): every first word and every second word, each with the other word zero, comes back as it was, less the second word's unread bit 13.
void checkEnvelopeWords() {
  bool exact = true;
  for (std::uint32_t w = 0; w < 0x10000; ++w) {
    const auto word = static_cast<std::uint16_t>(w);
    const EnvelopeWords fromFirst = encodeEnvelopeWords(kamata::assets::decodeEnvelopeWords(word, 0));
    const EnvelopeWords fromSecond = encodeEnvelopeWords(kamata::assets::decodeEnvelopeWords(0, word));
    exact = exact && fromFirst.first == word && fromFirst.second == 0 && fromSecond.first == 0 && fromSecond.second == (word & ~kSecondWordUnreadBits);
  }
  if (!exact) std::printf("FAIL the envelope's words do not come back\n");
  CHECK(exact);
}

// A view of a car (a record of the few words a function touches, with the names and types of `Car`'s members) lies inside the car's map: each of its fields
// is the car's field of the same name, at the same place and of the same size.
template <std::size_t N>
void coincideWithCar(const FieldMap<N>& view, const char* name) {
  for (const FieldEntry& f : view) {
    bool coincides = false;
    for (const FieldEntry& g : kCarMap) coincides = coincides || (g.group == nullptr && std::strcmp(g.name, f.name) == 0 && g.gameOffset == f.gameOffset && g.bytes == f.bytes);
    if (!coincides) std::printf("FAIL %s: %s is not the car's field of that name, place and size\n", name, f.name);
    CHECK(coincides);
  }
}

// Every entry of a map has its own key (the group and element, then the name): the trail and the loader address a field by it (simstate.md 7.9).
template <std::size_t N>
void checkUniqueKeys(const FieldMap<N>& map, const char* name) {
  bool unique = true;
  for (std::size_t i = 0; i < N; ++i)
    for (std::size_t j = i + 1; j < N; ++j) {
      const bool sameGroup = (map[i].group == nullptr && map[j].group == nullptr) ||
                             (map[i].group != nullptr && map[j].group != nullptr && std::strcmp(map[i].group, map[j].group) == 0 && map[i].element == map[j].element);
      if (sameGroup && std::strcmp(map[i].name, map[j].name) == 0) {
        std::printf("FAIL %s: two entries are named %s\n", name, map[i].name);
        unique = false;
      }
    }
  CHECK(unique);
}

// Two maps over the same block (a record the original passes by address, seen by two kinds) share no byte: no member belongs to both, so a stage that holds
// both has no stale copy (simstate.md 7.1, 7.5).
template <std::size_t N, std::size_t M>
void checkMapsDisjoint(const FieldMap<N>& a, const FieldMap<M>& b, const char* name) {
  for (const FieldEntry& f : a)
    for (const FieldEntry& g : b) {
      const bool apart = !rangesOverlap(f.gameOffset, f.bytes, g.gameOffset, g.bytes);
      if (!apart) std::printf("FAIL %s: %s and %s share bytes\n", name, f.name, g.name);
      CHECK(apart);
    }
}

// The map covers every byte of the record: a hand-written record has no padding, so that the aggregate is compared and hashed by its bytes
// (sim_state.h; the generated records assert it themselves).
template <class Record, std::size_t N>
void checkNoPadding(const FieldMap<N>& map, const char* name, std::size_t namedTail = 0) {  // `namedTail`: the bytes of a `tailPadding` member, which no field covers
  std::size_t covered = namedTail;
  for (const FieldEntry& f : map) covered += f.bytes;
  if (covered != sizeof(Record)) std::printf("FAIL %s: the map covers %zu bytes of a record of %zu\n", name, covered, sizeof(Record));
  CHECK(covered == sizeof(Record));
}

// Two maps over blocks that start at different places of the game's memory (`shift` is where the second block starts, counted in the first's bytes)
// share no byte: the data-section words of the race and the sound globals both lie in the words below the global pointer (simstate.md 7.1).
template <std::size_t N, std::size_t M>
void checkMapsDisjointShifted(const FieldMap<N>& a, const FieldMap<M>& b, std::uint32_t shift, const char* name) {
  for (const FieldEntry& f : a)
    for (const FieldEntry& g : b) {
      const bool apart = !rangesOverlap(f.gameOffset + shift, f.bytes, g.gameOffset, g.bytes);
      if (!apart) std::printf("FAIL %s: %s and %s share bytes\n", name, f.name, g.name);
      CHECK(apart);
    }
}


}  // namespace

// The words of GlobalWords lie inside the block of the sound globals (both below the global pointer), so that their fields must be proved apart.
static_assert(kGlobalWordsBelowGp < kSoundGlobalsBelowGp && kGlobalWordsBelowGp - kGlobalWordsBlockBytes >= kSoundGlobalsBelowGp - kSoundGlobalsBlockBytes);

// The hash without the moved fields (moved_fields.h) sees every field the car's map holds: a car's state, the wheel's travel limit (roughened in play) and the
// rest of the aggregate. The moved fields (the car's body, the wheels' constants) are not in `Car` at all.
void theHashWithoutTheMovedFieldsSeesTheStateAndNothingElse() {
  auto state = std::make_unique<kamata::sim::SimState>();
  const std::uint64_t base = kamata::v1::stateHashWithout(*state);
  state->cars[3].speed = 1.0f;
  const std::uint64_t moving = kamata::v1::stateHashWithout(*state);
  CHECK(moving != base);  // a car's state is
  state->cars[3].wheels[2].suspension.travelLimit = 0.5f;
  CHECK(kamata::v1::stateHashWithout(*state) != moving);  // so is the wheel's travel limit
  state->cars[3].speed = 0.0f;
  state->cars[3].wheels[2].suspension.travelLimit = 0.0f;
  state->words.randomFirst = 9;
  CHECK(kamata::v1::stateHashWithout(*state) != base);  // and the rest of the aggregate
}

// A field is the car's state or its body, never both and never a constant in the state record: the car's map holds no field of class Data (the generator puts the
// table's Data rows in the body's map; the wheel's constants are `kWheelBodyMap`'s), and the body's map holds nothing else.
void everyDataFieldIsInABodyMapAndNothingElseIs() {
  const auto count = [](const auto& map, FieldClass kind) {
    std::size_t n = 0;
    for (const FieldEntry& f : map) n += f.kind == kind ? 1 : 0;
    return n;
  };
  CHECK(count(kCarMap, FieldClass::Data) == 0);
  CHECK(count(kWheelMap, FieldClass::Data) == 0);
  CHECK(count(kCarBodyMap, FieldClass::Data) == std::size(kCarBodyMap));
  CHECK(count(kWheelBodyMap, FieldClass::Data) == std::size(kWheelBodyMap));
  // the wheel's body sits in the car's body four times, and every wheel entry of the car's body map is one of its entries
  std::size_t wheelEntries = 0;
  for (const FieldEntry& f : kCarBodyMap) wheelEntries += f.group != nullptr ? 1 : 0;
  CHECK(wheelEntries == 4 * std::size(kWheelBodyMap));
}

int main() {
  theHashWithoutTheMovedFieldsSeesTheStateAndNothingElse();
  everyDataFieldIsInABodyMapAndNothingElseIs();
  checkRecordKind<kamata::sim::Wheel>(kWheelMap, wheel::kWheelStride, "wheel");
  checkRecordKind<kamata::sim::Car>(kCarMap, kCarBlockBytes, "car");
  // The car's body is a record of its own over the same block (D18, simstate.md 7.14): the maps share no byte, so no member is in two copies.
  checkRecordKind<kamata::sim::CarBody>(kCarBodyMap, kCarBodyBlockBytes, "car body");
  checkMapsDisjoint(kCarMap, kCarBodyMap, "car and car body");
  checkUniqueKeys(kCarBodyMap, "car body");
  checkRecordKind<kamata::sim::EngineData>(kEngineDataMap, engine_data::kBlockBytes, "engine data");
  checkRecordKind<kamata::sim::Handling>(kHandlingMap, handling::kBlockBytes, "handling");
  checkRecordKind<kamata::sim::Pad>(kPadMap, pad::kStride, "pad");
  checkRecordKind<kamata::sim::PlayerStatus>(kPlayerStatusMap, player_status::kStride, "player status");
  checkRecordKind<kamata::sim::PlayerSecondRecord>(kPlayerSecondMap, player_second::kStride, "player second record");
  checkRecordKind<kamata::sim::PlayerSoundRecord>(kPlayerSoundMap, player_sound::kStride, "player sound record");
  checkRecordKind<kamata::sim::SearchRecord>(kSearchMap, search::kBlockBytes, "segment search");
  checkRecordKind<kamata::sim::RoomRecord>(kRoomMap, road::kRoomBytes, "room");
  checkRecordKind<kamata::sim::RoadRecord>(kRoadMap, road::kRoadBytes, "road");
  // The road record and the search record lie over the same block at the work record's start and at +0x280 and share no byte.
  checkMapsDisjoint(kRoadMap, kSearchMap, "road and search");
  checkUniqueKeys(kRoadMap, "road");
  checkUniqueKeys(kSearchMap, "segment search");
  checkRecordKind<kamata::sim::SegmentFrameRecord>(kFrameMap, frame::kBlockBytes, "segment frame");
  checkRecordKind<kamata::sim::CarWheelCounts>(kCarWheelCountsMap, wheel::kCarWheelsDown + 4, "car wheel counts");
  checkRecordKind<SparkSlot>(kSparkSlotMap, spark::kSlotStride, "spark slot");
  checkRecordKind<kamata::sim::ParticleRecord>(kParticleMap, particle_pool::kRecordBytes, "particle");
  checkRecordKind<kamata::sim::SoundVoice>(kSoundVoiceMap, sound_memory::kVoiceStride, "sound voice");
  checkRecordKind<kamata::sim::VoiceStateWord>(kVoiceStateWordMap, sound_memory::kStateStride, "voice state word");
  checkRecordKind<kamata::sim::SoundRamp>(kSoundRampMap, sound_memory::kRampStride, "sound ramp");
  checkRecordKind<kamata::sim::SoundReverb>(kSoundReverbMap, sound_memory::kReverbStride, "sound reverb");
  checkRecordKind<kamata::sim::SoundCommon>(kSoundCommonMap, 8, "sound common");
  checkRecordKind<kamata::sim::SoundGroup>(kSoundGroupMap, sound_memory::kGroupStride, "sound group");
  checkRecordKind<kamata::sim::StreamSlot>(kSoundChannelMap, sound_memory::kChannelStride, "sound channel");
  checkRecordKind<kamata::sim::RequestSlot>(kRequestSlotMap, sound_memory::kRequestSlotStride, "request slot");
  checkRecordKind<kamata::sim::SoundEntry>(kSoundEntryMap, sound_memory::kSoundEntryStride, "sound entry");
  checkRecordKind<kamata::sim::SoundHandle>(kSoundHandleMap, 4, "sound handle");
  checkRecordKind<kamata::sim::SoundGlobals>(kSoundGlobalsMap, kSoundGlobalsBlockBytes, "sound globals");
  // The race: the hub and the world record, and the data-section words (blocks from gp - 0x5BF0 and gp - 0x6330 overlap; their fields do not).
  checkRecordKind<kamata::sim::Race>(kRaceMap, kRaceBlockBytes, "race");
  checkRecordKind<kamata::sim::GlobalWords>(kGlobalWordsMap, kGlobalWordsBlockBytes, "global words");
  checkUniqueKeys(kRaceMap, "race");
  checkRecordKind<CarListView>(kCarListViewMap, kCarListViewBlockBytes, "car list view");
  coincideWithCar(kCarListViewMap, "car list view");
  checkRecordKind<CarNeighbourView>(kCarNeighbourViewMap, kCarNeighbourViewBlockBytes, "car neighbour view");
  coincideWithCar(kCarNeighbourViewMap, "car neighbour view");
  checkRecordKind<ContactCarView>(kContactCarViewMap, kContactCarViewBlockBytes, "contact car view");
  coincideWithCar(kContactCarViewMap, "contact car view");
  checkUniqueKeys(kGlobalWordsMap, "global words");
  checkMapsDisjointShifted(kGlobalWordsMap, kSoundGlobalsMap, kSoundGlobalsBelowGp - kGlobalWordsBelowGp, "global words and sound globals");
  // The hand-written records of the aggregate are their fields and nothing else.
  checkNoPadding<kamata::sim::SoundVoice>(kSoundVoiceMap, "sound voice", sizeof(kamata::sim::SoundVoice::tailPadding));
  checkNoPadding<kamata::sim::VoiceStateWord>(kVoiceStateWordMap, "voice state word");
  checkNoPadding<kamata::sim::SoundRamp>(kSoundRampMap, "sound ramp");
  checkNoPadding<kamata::sim::RequestSlot>(kRequestSlotMap, "request slot");
  checkNoPadding<kamata::sim::SoundGlobals>(kSoundGlobalsMap, "sound globals");
  checkNoPadding<SparkSlot>(kSparkSlotMap, "spark slot");
  checkNoPadding<kamata::sim::ParticleRecord>(kParticleMap, "particle");
  checkEnvelopeWords();
  // the published total shares the kept force's y lane (the same bytes in the game's record)
  CHECK(wheel::kPublishedTotal == wheel::kSpreadKept + 4);
  if (g_failures) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("record map tests passed\n");
  return 0;
}

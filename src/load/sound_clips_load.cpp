#include "load/sound_clips_load.h"

#include <array>
#include <cstddef>

namespace kamata::load {
namespace {

// The US release's facts (D620): the executable's table of archive entries (16 bytes an entry, the second word its sector count: 0x293030) and of clip rows (four words for each clip
// entry from kFirstClipRow: 0x299820), and the archive entries the loader names.
constexpr std::uint32_t kEntryTable = 0x30C258;
constexpr std::uint32_t kClipRows = 0x312080;
constexpr std::uint32_t kFirstClipRow = 0x449;
constexpr std::uint32_t kSectorBytes = 2048, kPageBytes = 256;
constexpr std::uint32_t kClipPack = 0x448;  // a pack of four clips: the sections are the clips of ids 8001, 8002, 8007 and 8008

// The clips chosen by a draw, by draw (the order of `sim::kClipDrawResults`) and result. A draw of three that serves a pair leaves one of its triple out.
constexpr std::array<std::array<std::uint32_t, 5>, sim::kClipDrawCount> kDrawEntries = {{{0x449, 0x44A},
                                                                                       {0x44D, 0x44E, 0x44F},
                                                                                       {0x450, 0x451},
                                                                                       {0x452, 0x453, 0x454},
                                                                                       {0x455, 0x456},
                                                                                       {0x459, 0x45A, 0x45B},
                                                                                       {0x45C, 0x45D, 0x45E},
                                                                                       {0x45F, 0x460, 0x461, 0x462, 0x463}}};
constexpr std::array<std::uint32_t, sim::kClipDrawCount> kDrawEntryCounts = {2, 3, 2, 3, 2, 3, 3, 5};
constexpr std::uint32_t kPairTripleSize = 3;
constexpr std::uint32_t kFinalWhenRamp = 0x466, kFinalWhenSecondSub = 0x465, kFinalOtherwise = 0x464;

// The number of results of every draw is the number of clips it chooses among (one place for the sizes: the rule's, checked against the table's).
constexpr bool drawsAgree() {
  for (std::size_t i = 0; i < sim::kClipDrawCount; ++i)
    if (sim::kClipDrawResults[i] != kDrawEntryCounts[i]) return false;
  return true;
}
static_assert(drawsAgree(), "the loader's draws and the clips they choose among must have the same number of results");
static_assert(kDrawEntryCounts[5] == kPairTripleSize && kDrawEntryCounts[6] == kPairTripleSize, "a pair of clips is drawn from a triple");

// The clips of the table in the order of its ids (8000 to 8014), as state 7 chooses them.
struct Slot {
  enum class From { PackSection, Draw, DrawOfThree, Final };
  From from;
  std::uint32_t value;  // the section (PackSection) or the draw (Draw and DrawOfThree)
  std::uint32_t entry;  // PackSection: the entry that describes the clip
  std::uint32_t which;  // DrawOfThree: which of the pair (0 or 1)
};
constexpr std::array<Slot, 15> kSlots = {{
    {Slot::From::Draw, 0, 0, 0},             // 8000
    {Slot::From::PackSection, 0, 0x44B, 0},  // 8001
    {Slot::From::PackSection, 1, 0x44C, 0},  // 8002
    {Slot::From::Draw, 1, 0, 0},             // 8003
    {Slot::From::Draw, 2, 0, 0},             // 8004
    {Slot::From::Draw, 3, 0, 0},             // 8005
    {Slot::From::Draw, 4, 0, 0},             // 8006
    {Slot::From::PackSection, 2, 0x457, 0},  // 8007
    {Slot::From::PackSection, 3, 0x458, 0},  // 8008
    {Slot::From::DrawOfThree, 5, 0, 0},      // 8009
    {Slot::From::DrawOfThree, 5, 0, 1},      // 8010
    {Slot::From::DrawOfThree, 6, 0, 0},      // 8011
    {Slot::From::DrawOfThree, 6, 0, 1},      // 8012
    {Slot::From::Draw, 7, 0, 0},             // 8013
    {Slot::From::Final, 0, 0, 0},            // 8014
}};
static_assert(kSlots.size() <= sim::kSoundEntryCount);

// The pair a draw of three leaves of its triple: result 0 leaves the first out, 1 the second, 2 the third.
constexpr std::uint32_t pairMember(const std::array<std::uint32_t, 5>& triple, std::uint32_t result, std::uint32_t which) {
  std::uint32_t kept[kPairTripleSize - 1] = {0, 0}, n = 0;
  for (std::uint32_t i = 0; i < kPairTripleSize; ++i)
    if (i != result) kept[n++] = triple[i];
  return kept[which];
}

std::uint32_t entryOfSlot(const Slot& slot, const SoundLoadRequest& request, const sim::SoundClipPicks& picks) {
  switch (slot.from) {
    case Slot::From::PackSection: return slot.entry;
    case Slot::From::Draw: return kDrawEntries[slot.value][picks.choice[slot.value]];
    case Slot::From::DrawOfThree: return pairMember(kDrawEntries[slot.value], picks.choice[slot.value], slot.which);
    case Slot::From::Final: break;
  }
  return request.rampWord == 1 ? kFinalWhenRamp : (request.courseSub == 2 ? kFinalWhenSecondSub : kFinalOtherwise);
}

}  // namespace

core::Status makeClipTable(const assets::ExecutableImage& image, const SoundLoadRequest& request, const sim::SoundClipPicks& picks, sim::SoundData& data) {
  assets::ImageReader reader(image);
  for (std::size_t s = 0; s < kSlots.size(); ++s) {
    const Slot& slot = kSlots[s];
    const std::uint32_t entry = entryOfSlot(slot, request, picks);
    const bool packed = slot.from == Slot::From::PackSection;
    const auto clip = static_cast<std::uint32_t>(data.clips.size());
    data.clips.push_back({packed ? kClipPack : entry, packed ? slot.value : sim::kWholeEntry});
    const std::uint32_t row = kClipRows + 16 * (entry - kFirstClipRow);
    const std::uint32_t pages = reader.u32(kEntryTable + 16 * entry + 4) * kSectorBytes / kPageBytes;
    data.entries[s] = {.firstWord = clip, .secondWord = pages, .uncuttable = reader.u32(row), .ageLimit = reader.s32(row + 4), .waitLimit = reader.s32(row + 8)};
  }
  return reader.status();
}

}  // namespace kamata::load

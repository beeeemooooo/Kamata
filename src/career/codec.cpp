#include "career/codec.h"

#include <algorithm>
#include <string>
#include <type_traits>

#include "career/record_layout.h"

namespace kamata::career {
namespace {

constexpr std::size_t kHeaderSize = 0x10;        // checksum (8) and the spare (8)
constexpr std::size_t kSparePos = 0x08;
constexpr std::size_t kSlotsPos = 0x10;
constexpr std::size_t kIconFlagPos = 0x69D0;
constexpr std::size_t kTailPos = 0x69D1;

template <class T>
using Raw = std::conditional_t<sizeof(T) == 1, std::uint8_t,
            std::conditional_t<sizeof(T) == 2, std::uint16_t, std::uint32_t>>;

// Reads scalars, little-endian, from a slot's bytes.
struct Reader {
  const std::uint8_t* data;
  std::size_t pos = 0;
  void expect(std::size_t) {}
  template <class T>
  void scalar(T& v) {
    Raw<T> acc = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) acc = static_cast<Raw<T>>(acc | (Raw<T>(data[pos + i]) << (8 * i)));
    pos += sizeof(T);
    v = static_cast<T>(acc);
  }
};

// Writes scalars, little-endian, into a slot's bytes.
struct Writer {
  std::uint8_t* data;
  std::size_t pos = 0;
  void expect(std::size_t) {}
  template <class T>
  void scalar(T& v) {
    const Raw<T> acc = static_cast<Raw<T>>(v);
    for (std::size_t i = 0; i < sizeof(T); ++i) data[pos + i] = static_cast<std::uint8_t>(acc >> (8 * i));
    pos += sizeof(T);
  }
};

// Walks the layout at compile time: every member starts at the offset SAVE.md gives it and the slot ends at 0x2340.
struct Counter {
  std::size_t pos = 0;
  bool in_order = true;
  constexpr void expect(std::size_t offset) { in_order = in_order && pos == offset; }
  template <class T>
  constexpr void scalar(T&) { pos += sizeof(T); }
};
constexpr bool layout_matches_save_md() {
  Counter c;
  Record r;
  walk_slot(c, r);
  return c.in_order && c.pos == kSlotSize;
}
static_assert(layout_matches_save_md(), "record_layout.h: a member is out of order or of the wrong size against SAVE.md 4 (offsets in the walk, 0x2340 in all)");
static_assert(kSlotsPos + kSlotCount * kSlotSize == kIconFlagPos);
static_assert(kTailPos + sizeof(SaveFile::tail_spare) == kFileSize);

bool all_zero(std::span<const std::uint8_t> b) {
  return std::all_of(b.begin(), b.end(), [](std::uint8_t x) { return x == 0; });
}

std::uint64_t read_u64(const std::uint8_t* p) {
  std::uint64_t v = 0;
  for (int i = 7; i >= 0; --i) v = (v << 8) | p[i];
  return v;
}

}  // namespace

std::array<std::uint8_t, kSlotSize> encode_record(const Record& record) {
  std::array<std::uint8_t, kSlotSize> bytes{};
  Record copy = record;
  Writer io{bytes.data()};
  walk_slot(io, copy);
  return bytes;
}

Record decode_record(std::span<const std::uint8_t> slot_bytes) {
  Record r;
  Reader io{slot_bytes.data()};
  walk_slot(io, r);
  return r;
}

std::uint64_t checksum(std::span<const std::uint8_t> file) {
  std::uint64_t sum = 0;
  for (std::size_t i = kHeaderSize; i < file.size(); ++i) sum += file[i];
  return sum;
}

core::Outcome<SaveFile> decode(std::span<const std::uint8_t> bytes) {
  using Result = core::Outcome<SaveFile>;
  if (bytes.size() != kFileSize) return Result::failure("save file is " + std::to_string(bytes.size()) + " bytes, not " + std::to_string(kFileSize));
  const std::uint64_t stored = read_u64(bytes.data());
  const std::uint64_t computed = checksum(bytes);
  if (stored != computed) return Result::failure("save file checksum " + std::to_string(stored) + " differs from the bytes' sum " + std::to_string(computed));

  SaveFile out;
  std::copy_n(bytes.begin() + kSparePos, out.header_spare.size(), out.header_spare.begin());
  out.icon_set_flag = bytes[kIconFlagPos];
  std::copy_n(bytes.begin() + kTailPos, out.tail_spare.size(), out.tail_spare.begin());
  for (std::size_t n = 0; n < kSlotCount; ++n) {
    const auto slot = bytes.subspan(kSlotsPos + n * kSlotSize, kSlotSize);
    if (slot[0] != 0) {
      out.slots[n].record = decode_record(slot);
    } else if (!all_zero(slot)) {
      std::array<std::uint8_t, kSlotSize> residue;
      std::copy(slot.begin(), slot.end(), residue.begin());
      out.slots[n].residue = residue;
    }
  }
  return Result::success(std::move(out));
}

core::Outcome<std::vector<std::uint8_t>> encode(const SaveFile& file) {
  using Result = core::Outcome<std::vector<std::uint8_t>>;
  std::vector<std::uint8_t> bytes(kFileSize, 0);
  std::copy(file.header_spare.begin(), file.header_spare.end(), bytes.begin() + kSparePos);
  bytes[kIconFlagPos] = file.icon_set_flag;
  std::copy(file.tail_spare.begin(), file.tail_spare.end(), bytes.begin() + kTailPos);
  for (std::size_t n = 0; n < kSlotCount; ++n) {
    const Slot& s = file.slots[n];
    const std::string where = " (slot " + std::to_string(n) + ")";
    std::uint8_t* dst = bytes.data() + kSlotsPos + n * kSlotSize;
    if (s.record) {
      if (s.record->name_long[0] == 0) return Result::failure("a used slot's first name byte is zero" + where);
      if (s.residue) return Result::failure("a used slot carries residue" + where);
      const auto slot_bytes = encode_record(*s.record);
      std::copy(slot_bytes.begin(), slot_bytes.end(), dst);
    } else if (s.residue) {
      if ((*s.residue)[0] != 0) return Result::failure("an empty slot's residue starts with a non-zero byte" + where);
      std::copy(s.residue->begin(), s.residue->end(), dst);
    }
  }
  const std::uint64_t sum = checksum(bytes);
  for (std::size_t i = 0; i < 8; ++i) bytes[i] = static_cast<std::uint8_t>(sum >> (8 * i));
  return Result::success(std::move(bytes));
}

}  // namespace kamata::career

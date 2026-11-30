// The save codec over made-up files (docs/formats/SAVE.md): offsets of the fields, the round trip, the refusals, the checksum's edges.
#include <array>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "career/codec.h"
#include "career/icon_set.h"
#include "career/recording_save_store.h"
#include "check.h"

using namespace kamata::career;

int g_failures = 0;

namespace {

// Makes the file's sum right after bytes were set.
void fix_sum(std::vector<std::uint8_t>& f) {
  const std::uint64_t s = checksum(f);
  for (int i = 0; i < 8; ++i) f[i] = static_cast<std::uint8_t>(s >> (8 * i));
}

// A file whose every byte is a function of its position, so a field read from the wrong place shows. Slots 0 and 2 are used; slot 1 is empty.
std::vector<std::uint8_t> patterned_file() {
  std::vector<std::uint8_t> f(kFileSize, 0);
  std::uint32_t x = 12345;
  for (std::size_t i = 8; i < kFileSize; ++i) {
    x = x * 1664525u + 1013904223u;
    f[i] = static_cast<std::uint8_t>(x >> 24);
  }
  f[0x10] = 'A';                              // slot 0 used
  for (std::size_t i = 0; i < kSlotSize; ++i) f[0x10 + kSlotSize + i] = 0;  // slot 1 empty
  f[0x10 + 2 * kSlotSize] = 'B';              // slot 2 used
  fix_sum(f);
  return f;
}

void round_trip_and_fields() {
  auto f = patterned_file();
  auto d = decode(f);
  CHECK(d.ok());
  if (!d.ok()) return;
  CHECK(d.value.slots[0].record.has_value());
  CHECK(!d.value.slots[1].record.has_value());
  CHECK(!d.value.slots[1].residue);
  CHECK(d.value.slots[2].record.has_value());
  auto e = encode(d.value);
  CHECK(e.ok());
  CHECK(e.value == f);

  // Fields come from the offsets SAVE.md names (slot 0 starts at file 0x10).
  const Record& r = *d.value.slots[0].record;
  const std::size_t s = 0x10;
  CHECK(r.name_long[0] == 'A');
  CHECK(r.name_short[3] == f[s + 0x14 + 3]);
  CHECK(r.difficulty == static_cast<std::int8_t>(f[s + 0x1D]));
  CHECK(r.career_distance == (std::uint32_t(f[s + 0x20]) | f[s + 0x21] << 8 | f[s + 0x22] << 16 | std::uint32_t(f[s + 0x23]) << 24));
  CHECK(r.race_count == (f[s + 0x24] | f[s + 0x25] << 8));
  CHECK(r.gp_perfect[5] == f[s + 0x2E + 5]);
  CHECK(r.special_wins == f[s + 0x3F]);
  CHECK(r.course_unlocked[13] == f[s + 0x48 + 13]);
  CHECK(static_cast<std::uint8_t>(r.challenge_state[4]) == f[s + 0x58 + 4]);
  CHECK(r.rival_course[7] == f[s + 0x60 + 7]);
  CHECK(static_cast<std::uint8_t>(r.car_state[26]) == f[s + 0x68 + 26]);
  CHECK(r.selected_car == static_cast<std::int16_t>(f[s + 0x8C] | f[s + 0x8D] << 8));
  CHECK(r.team_colours[2][3].b == f[s + 0x90 + 35]);
  CHECK(r.history[29].mode_kind() == (f[s + 0xB4 + 29 * 12] & 0x0F));
  CHECK(r.history[1].time == (std::uint32_t(f[s + 0xB4 + 16]) | f[s + 0xB4 + 17] << 8 | f[s + 0xB4 + 18] << 16 | std::uint32_t(f[s + 0xB4 + 19]) << 24));
  CHECK(r.gp_round_best[3].best_total == (std::uint32_t(f[s + 0x21C + 28]) | f[s + 0x21C + 29] << 8 | f[s + 0x21C + 30] << 16 | std::uint32_t(f[s + 0x21C + 31]) << 24));
  CHECK(r.gp_course_best[13].best_lap == (std::uint32_t(f[s + 0x23C + 13 * 8]) | f[s + 0x23C + 13 * 8 + 1] << 8 | f[s + 0x23C + 13 * 8 + 2] << 16 | std::uint32_t(f[s + 0x23C + 13 * 8 + 3]) << 24));
  const std::size_t ta2 = s + 0x2AC + 2 * 0x96C;
  CHECK(r.time_attack[2].class_tag[0] == f[ta2]);
  CHECK(r.time_attack[2].best_lap[0][0].name[0] == f[ta2 + 4 + 4]);
  CHECK(r.time_attack[2].best_total[13][4].name[11] == f[ta2 + 0x464 + (13 * 5 + 4) * 16 + 4 + 11]);
  CHECK(r.time_attack[2].lap_sectors[13][2] == (std::uint32_t(f[ta2 + 0x8C4 + 13 * 12 + 8]) | f[ta2 + 0x8C4 + 13 * 12 + 9] << 8 | f[ta2 + 0x8C4 + 13 * 12 + 10] << 16 | std::uint32_t(f[ta2 + 0x8C4 + 13 * 12 + 11]) << 24));
  CHECK(r.ta_total_beaten[2][13] == f[s + 0x1EF0 + 41]);
  CHECK(r.mode1_best[4].best_total == (std::uint32_t(f[s + 0x1F1C + 36]) | f[s + 0x1F1C + 37] << 8 | f[s + 0x1F1C + 38] << 16 | std::uint32_t(f[s + 0x1F1C + 39]) << 24));
  CHECK(r.unread_tables.aux_total_table[2][4].name[11] == f[s + 0x2034 + 14 * 16 + 4 + 11]);
  CHECK(r.unread_tables.aux_sectors[2][2] == (std::uint32_t(f[s + 0x2124 + 32]) | f[s + 0x2124 + 33] << 8 | f[s + 0x2124 + 34] << 16 | std::uint32_t(f[s + 0x2124 + 35]) << 24));
  CHECK(r.trial_rank[4].name[11] == f[s + 0x2148 + 4 * 16 + 15]);
  CHECK(r.trial_rank_ext[4].distance == (std::uint32_t(f[s + 0x2198 + 36]) | f[s + 0x2198 + 37] << 8 | f[s + 0x2198 + 38] << 16 | std::uint32_t(f[s + 0x2198 + 39]) << 24));
  CHECK(r.mode5_best_total == (std::uint32_t(f[s + 0x21C4]) | f[s + 0x21C5] << 8 | f[s + 0x21C6] << 16 | std::uint32_t(f[s + 0x21C7]) << 24));
  CHECK(r.done_flags_b[7] == f[s + 0x21D0 + 7]);
  CHECK(r.pad_config[1][0x5B] == f[s + 0x2234 + 0x5B]);
  CHECK(r.sound_output_mode == f[s + 0x2298]);
  CHECK(r.volume_1 == f[s + 0x229B]);
  CHECK(r.event_log[29].type == f[s + 0x22A0 + 29 * 4 + 3]);
  CHECK(r.event_log_count == (std::uint32_t(f[s + 0x2318]) | f[s + 0x2319] << 8 | f[s + 0x231A] << 16 | std::uint32_t(f[s + 0x231B]) << 24));
  CHECK(r.list_unlock_level == (std::uint32_t(f[s + 0x231C]) | f[s + 0x231D] << 8 | f[s + 0x231E] << 16 | std::uint32_t(f[s + 0x231F]) << 24));
  CHECK(r.reserved.tail[0x1F] == f[s + 0x233F]);
  CHECK(d.value.slots[2].record->name_long[0] == 'B');
}

void size_and_sum_refused() {
  const auto f = patterned_file();
  for (std::size_t n : {std::size_t(0), kFileSize - 1, kFileSize + 1}) {
    std::vector<std::uint8_t> g(f.begin(), f.end());
    g.resize(n);
    CHECK(!decode(g).ok());
  }
  auto g = f;
  g[0x10 + 0x2000] ^= 1;  // a slot byte changed, the sum not
  CHECK(!decode(g).ok());
  g = f;
  g[0] ^= 1;  // the sum itself changed
  CHECK(!decode(g).ok());
}

void checksum_edges() {
  auto f = patterned_file();
  // The first summed byte is 0x10; the last is 0x69DF (the game's 8 further bytes past the file are zero and add nothing).
  auto g = f;
  g[kFileSize - 1] ^= 0x80;
  CHECK(!decode(g).ok());
  fix_sum(g);
  CHECK(decode(g).ok());
  g = f;
  g[0x69D0] = 1;  // the icon flag is in the sum and kept
  fix_sum(g);
  auto d = decode(g);
  CHECK(d.ok() && d.value.icon_set_flag == 1);
  g = f;
  g[0x0F] ^= 0xFF;  // the spare's last byte lies before 0x10: outside the sum, kept
  auto d2 = decode(g);
  CHECK(d2.ok());
  if (d2.ok()) CHECK(encode(d2.value).value == g);
  // The stored sum is a u64 compared whole: a set bit in its high half (which a sum of 27,000 bytes never reaches) is a mismatch.
  g = f;
  g[4] = 1;
  CHECK(!decode(g).ok());
}

void all_zero_and_empty_slots() {
  const std::vector<std::uint8_t> zero(kFileSize, 0);
  auto d = decode(zero);
  CHECK(d.ok());
  if (d.ok()) {
    for (const Slot& s : d.value.slots) CHECK(!s.record && !s.residue);
    CHECK(encode(d.value).value == zero);
  }
  // An empty slot (first byte zero) that holds residue keeps it; the slot is still empty.
  auto f = patterned_file();
  f[0x10 + kSlotSize + 5] = 7;
  fix_sum(f);
  auto d2 = decode(f);
  CHECK(d2.ok());
  if (d2.ok()) {
    CHECK(!d2.value.slots[1].record);
    CHECK(d2.value.slots[1].residue && (*d2.value.slots[1].residue)[5] == 7);
    CHECK(encode(d2.value).value == f);
  }
}

void name_bytes_kept() {
  auto f = patterned_file();
  // A name, its terminator, then bytes the game would never clear: a record table's name field of the first Time Attack class.
  const std::size_t name = 0x10 + 0x2AC + 4 + 4;
  const std::uint8_t pattern[12] = {'A', 'B', 0, 9, 8, 7, 6, 5, 4, 3, 2, 1};
  for (int i = 0; i < 12; ++i) f[name + i] = pattern[i];
  fix_sum(f);
  auto d = decode(f);
  CHECK(d.ok());
  if (!d.ok()) return;
  const NameBytes& n = d.value.slots[0].record->time_attack[0].best_lap[0][0].name;
  CHECK(n[3] == 9 && n[11] == 1);
  CHECK(encode(d.value).value == f);
}

void encode_refusals() {
  auto d = decode(patterned_file());
  CHECK(d.ok());
  SaveFile s = d.value;
  s.slots[0].record->name_long[0] = 0;
  CHECK(!encode(s).ok());
  s = d.value;
  std::array<std::uint8_t, kSlotSize> ones;
  ones.fill(1);
  s.slots[1].residue = ones;  // first byte not zero: it would read back as used
  CHECK(!encode(s).ok());
  s = d.value;
  s.slots[0].residue = std::array<std::uint8_t, kSlotSize>{};  // a used slot with residue
  CHECK(!encode(s).ok());
}

// The icon set's rule (`0x2ABC18` state 2, SAVE.md 6): the set changes below class 5 on flag 1 and from class 5 on flag 0; any other flag value is left alone.
void icon_set_rule() {
  CHECK(!iconSetChanges(0, 0) && !iconSetChanges(4, 0));   // a low career on the first set
  CHECK(iconSetChanges(0, 1) && iconSetChanges(4, 1));     // a low career on the second set: back to the first
  CHECK(iconSetChanges(5, 0) && iconSetChanges(6, 0));     // a finished career on the first set: to the second
  CHECK(!iconSetChanges(5, 1) && !iconSetChanges(6, 1));
  CHECK(!iconSetChanges(0, 2) && !iconSetChanges(5, 2));   // the game compares with 0 and 1 only
  CHECK(iconFlagAfterSave(5, 0) == 1 && iconFlagAfterSave(4, 1) == 0);
  CHECK(iconFlagAfterSave(5, 1) == 1 && iconFlagAfterSave(4, 0) == 0 && iconFlagAfterSave(5, 2) == 2 && iconFlagAfterSave(0, 2) == 2);
}

// The store moves the flag by that rule when a career is saved (the memory card screen reads it at its step 2, the store writes it at step 6); no trace needed.
void store_moves_icon_flag() {
  RecordingSaveStore store;
  Record finished;
  finished.name_long[0] = 'A';   // a name: an entry without one is refused
  finished.gp_progress = 5;
  Record low = finished;
  low.gp_progress = 0;
  CHECK(store.iconSetFlag() == 0);
  CHECK(store.save(0, finished).ok() && store.iconSetFlag() == 1);   // a finished career on the first set: the second
  CHECK(store.save(0, finished).ok() && store.iconSetFlag() == 1);   // already on it: kept
  CHECK(store.save(1, low).ok() && store.iconSetFlag() == 0);        // a low career on the second set: back to the first
  store.set_icon_flag(2);
  CHECK(store.save(0, low).ok() && store.iconSetFlag() == 2);        // a value the game does not compare with: left alone
  CHECK(store.save(0, finished).ok() && store.iconSetFlag() == 2);
}

}  // namespace

int main() {
  icon_set_rule();
  store_moves_icon_flag();
  round_trip_and_fields();
  size_and_sum_refused();
  checksum_edges();
  all_zero_and_empty_slots();
  name_bytes_kept();
  encode_refusals();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("career codec: all checks passed\n");
  return 0;
}

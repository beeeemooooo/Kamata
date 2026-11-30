// The staff roll's late picture fill (host/ending_picture_fill.h; docs/status/k8/ending.md 5) over a made-up pack of three packed pictures: a slot's sheet is the section's picture cut or padded to the slots'
// size, a frame writes the sheet of each slot whose section changed and nothing for a slot that keeps its section, a call with no alpha or past the three slots writes nothing, and a section the pack cannot give
// is counted and written transparent. No byte of the game is in it; the fill over the disc's entry 900 is host_game_ending.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "check.h"
#include "host/ending_picture_fill.h"
#include "packed_picture_builder.h"
#include "view/ending_helpers.h"
#include "view/menu_calls.h"

using namespace kamata;
using namespace kamata::assets::test;

int g_failures = 0;

namespace {

constexpr std::uint32_t kPictureWidth = 16, kPictureHeight = 8;   // every made-up picture
constexpr std::uint32_t kSlotWidth = 12, kSlotHeight = 10;        // narrower (the picture is cut) and taller (it is padded)
constexpr std::int32_t kFirstSheet = 40;
constexpr std::uint32_t kSections = 3;

// Section n: a 16 by 8 picture of the 4-bit mode whose texel (x, y) is index (x + y) & 15, its palette's colours from 0x10 * (n + 1).
std::uint32_t seedOf(std::uint32_t section) { return 0x10 * (section + 1); }

std::vector<std::uint8_t> pictureSection(std::uint32_t section) {
  GifBuilder gif;
  gif.upload(0x2000, 1, 20, kPictureWidth, kPictureHeight, texelImage(kPictureWidth, kPictureHeight, [](std::uint32_t x, std::uint32_t y) { return (x + y) & 15; }));
  gif.upload(0x3800, 1, 0, 8, 2, paletteImage(seedOf(section)));
  return packedLiterals(dmaChain(gif.bytes));
}

// The pack: the section count, the sections' offsets, then the sections.
std::vector<std::uint8_t> pack() {
  std::vector<std::vector<std::uint8_t>> sections;
  for (std::uint32_t n = 0; n < kSections; ++n) sections.push_back(pictureSection(n));
  std::vector<std::uint8_t> out;
  put32(out, kSections);
  std::uint32_t offset = 4 + 4 * kSections;
  for (const auto& s : sections) {
    put32(out, offset);
    offset += static_cast<std::uint32_t>(s.size());
  }
  for (const auto& s : sections) out.insert(out.end(), s.begin(), s.end());
  return out;
}

std::uint8_t channel(const assets::RgbaSheet& sheet, std::uint32_t x, std::uint32_t y, std::uint32_t c) { return sheet.rgba[(std::size_t{y} * sheet.width + x) * 4 + c]; }

// The picture helper's call as `ending_credits` makes it.
view::MenuCall pictureCall(std::uint32_t section, std::uint32_t slot, std::uint32_t alpha = 0x7FFFFFFF) {
  view::MenuCall c;
  c.primitive = view::MenuPrimitive::DirectPacket;
  c.intCount = 2;
  c.ints[0] = view::ending_helpers::kEndingPictureHelper;
  c.ints[1] = alpha;
  c.extra[view::ending_helpers::kSectionExtra] = section;
  c.extra[view::ending_helpers::kSlotExtra] = slot;
  return c;
}

view::MenuCallFrame frameOf(std::vector<view::MenuCall> calls) {
  view::MenuCallFrame frame;
  frame.calls = std::move(calls);
  return frame;
}

void testSlotPicture(const host::EndingPictureFill& fill) {
  const assets::RgbaSheet blank = fill.blank();
  CHECK(blank.width == kSlotWidth && blank.height == kSlotHeight && blank.rgba.size() == std::size_t{kSlotWidth} * kSlotHeight * 4);
  bool allZero = true;
  for (const std::uint8_t b : blank.rgba) allZero = allZero && b == 0;
  CHECK(allZero);

  const auto picture = fill.slotPicture(1);
  CHECK(picture.ok());
  if (!picture.ok()) return;
  CHECK(picture.value.width == kSlotWidth && picture.value.height == kSlotHeight);
  CHECK(channel(picture.value, 0, 0, 0) == seedOf(1));                                   // index 0
  CHECK(channel(picture.value, kSlotWidth - 1, 2, 0) == seedOf(1) + ((kSlotWidth - 1 + 2) & 15));   // the last column kept of a wider picture
  CHECK(channel(picture.value, 3, kPictureHeight, 3) == 0 && channel(picture.value, 3, kSlotHeight - 1, 3) == 0);   // below the picture: transparent
  CHECK(channel(picture.value, 3, kPictureHeight - 1, 3) != 0);

  CHECK(!fill.slotPicture(kSections).ok());   // a section the pack lacks
}

void testSync(const host::EndingPictureFill& fill) {
  host::EndingSlots slots(fill);
  CHECK(slots.writes() == 0 && !slots.shown()[0] && !slots.shown()[1] && !slots.shown()[2]);

  // Two slots get their first pictures: both sheets are written, each with its section's picture.
  auto writes = slots.sync(frameOf({pictureCall(1, 0), pictureCall(2, 2)}));
  CHECK(writes.size() == 2);
  if (writes.size() == 2) {
    CHECK(writes[0].sheet == kFirstSheet && writes[1].sheet == kFirstSheet + 2);
    CHECK(writes[0].picture.rgba == fill.slotPicture(1).value.rgba && writes[1].picture.rgba == fill.slotPicture(2).value.rgba);
  }
  CHECK(slots.shown()[0] == 1u && !slots.shown()[1] && slots.shown()[2] == 2u && slots.writes() == 2);

  // The next frame draws the same sections from the same slots: nothing is written.
  CHECK(slots.sync(frameOf({pictureCall(1, 0), pictureCall(2, 2)})).empty());
  CHECK(slots.writes() == 2);

  // Slot 0 changes its section, slot 2 keeps its own: only slot 0's sheet is written.
  writes = slots.sync(frameOf({pictureCall(0, 0), pictureCall(2, 2)}));
  CHECK(writes.size() == 1 && writes[0].sheet == kFirstSheet && writes[0].picture.rgba == fill.slotPicture(0).value.rgba);
  CHECK(slots.shown()[0] == 0u && slots.writes() == 3);

  // A call with no alpha draws nothing (no write, the slot keeps what it shows), nor does one past the three slots, nor another helper.
  view::MenuCall other = pictureCall(1, 1);
  other.ints[0] = view::ending_helpers::kEndingBarsHelper;
  CHECK(slots.sync(frameOf({pictureCall(1, 1, 0x80000000u), pictureCall(1, static_cast<std::uint32_t>(host::EndingSlots::kSlots)), other})).empty());
  CHECK(!slots.shown()[1] && slots.writes() == 3);

  // A section the pack cannot give: counted, the slot written transparent.
  writes = slots.sync(frameOf({pictureCall(kSections, 1)}));
  CHECK(writes.size() == 1 && writes[0].sheet == kFirstSheet + 1 && writes[0].picture.rgba == fill.blank().rgba);
  CHECK(slots.failures() == 1 && slots.shown()[1] == kSections);

  // A second recorder's slots start blank: it writes what the first one already shows.
  host::EndingSlots second(fill);
  CHECK(second.sync(frameOf({pictureCall(0, 0)})).size() == 1);
}

}  // namespace

int main() {
  const host::EndingPictureFill fill(pack(), kSlotWidth, kSlotHeight, kFirstSheet);
  testSlotPicture(fill);
  testSync(fill);
  if (g_failures != 0) return 1;
  std::printf("host ending picture fill: all checks passed\n");
  return 0;
}

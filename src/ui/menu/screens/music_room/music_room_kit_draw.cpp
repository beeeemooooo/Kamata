#include "ui/menu/screens/music_room/music_room_kit_draw.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::music_room {

namespace {

namespace u1b = kit::ext::u1b;
constexpr std::uint32_t kPacketWriter = 0x258350;   // `0x258350(kind)`: a packet written through the unlogged `0x21F980`

}  // namespace

std::uint32_t KitRoomPainter::plainRef(RoomText::Kind kind, std::uint32_t address, std::uint32_t value) {
  view::MenuCallFrame& frame = kit_.context().frame;
  switch (kind) {
    case RoomText::Kind::Copy: return stackCopyOfExeText(address);
    case RoomText::Kind::Number: return u1b::bufferText(frame, address, {u1b::FormatArg::number(static_cast<std::int32_t>(value))});
    case RoomText::Kind::Quoted: return u1b::bufferText(frame, address, {u1b::FormatArg::text(exeText(value))});
    case RoomText::Kind::Inline: return inlineLabel(address, value);
    case RoomText::Kind::Exe:
    case RoomText::Kind::Cut: break;
  }
  return exeText(address);
}

std::uint32_t KitRoomPainter::textRef(const RoomText& text) {
  if (text.kind != RoomText::Kind::Cut) return plainRef(text.kind, text.address, text.value);
  return cutText(kit_.context().frame, plainRef(text.inner, text.address, text.value), text.length);
}

std::uint32_t KitRoomPainter::colour(std::uint32_t site, std::int32_t id) { return kit_.colour(site, id); }

std::int32_t KitRoomPainter::textWidth(std::uint32_t site, std::int32_t font, const RoomText& text) { return kit_.textWidth(site, font, textRef(text)); }

void KitRoomPainter::textShadow(std::uint32_t site, std::int32_t font, std::int32_t x, std::int32_t y, const RoomText& text, std::uint32_t shadow, std::uint32_t colour) {
  kit_.textShadow(site, font, x, y, textRef(text), shadow, colour);
}

void KitRoomPainter::gradientLine(std::uint32_t site, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint) {
  menu::gradientLine(kit_, site, x0, y0, x1, y1, colour0, colour1, tint);
}

void KitRoomPainter::arrow(std::uint32_t site, std::int32_t x, std::int32_t y, std::int32_t size, std::int32_t direction, std::uint32_t colour) { menu::arrow(kit_, site, x, y, size, direction, colour); }

float KitRoomPainter::gauge(std::uint32_t site, std::int32_t value, std::int32_t maximum, std::int32_t scale) { return kit_.gauge(site, value, maximum, scale); }

void KitRoomPainter::fill(std::uint32_t site, std::uint32_t rect, std::uint32_t colour, std::uint32_t tint, std::int32_t flag) {
  const auto word = [&](std::uint32_t offset) { return static_cast<int>(kit_.exeWord(rect + offset)); };
  kit_.fill(site, rect, word(0), word(4), word(8), word(12), colour, tint, flag);
}

void KitRoomPainter::packet(std::uint32_t site, std::int32_t kind) { kit_.directPacket(site, kPacketWriter, {static_cast<std::uint32_t>(kind), 0, 0, 0}); }

void KitRoomPainter::helper(std::uint32_t site, std::uint32_t address, std::initializer_list<std::uint32_t> ints) { kit::ext::race::helper(kit_, site, address, ints); }

std::uint32_t KitRoomPainter::exeWord(std::uint32_t address) { return kit_.exeWord(address); }

}  // namespace kamata::ui::menu::music_room

#pragma once
// The overlay's calls (music_room_draw.h, `MusicRoomPainter`) as the kit's: each primitive the kit has at the game's site, the inline-packet helpers as the race-side helper calls (kit/ext/race_helpers.h), the
// texts as the kit's tagged words (kit/text_ref.h: executable, stack copy, formatted, inline and cut texts).
#include <cstdint>

#include "ui/menu/kit/menu_kit.h"
#include "ui/menu/screens/music_room/music_room_draw.h"

namespace kamata::ui::menu::music_room {

class KitRoomPainter final : public MusicRoomPainter {
 public:
  explicit KitRoomPainter(MenuKit& kit) : kit_(kit) {}

  std::uint32_t colour(std::uint32_t site, std::int32_t id) override;
  std::int32_t textWidth(std::uint32_t site, std::int32_t font, const RoomText& text) override;
  void textShadow(std::uint32_t site, std::int32_t font, std::int32_t x, std::int32_t y, const RoomText& text, std::uint32_t shadow, std::uint32_t colour) override;
  void gradientLine(std::uint32_t site, std::int32_t x0, std::int32_t y0, std::int32_t x1, std::int32_t y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint) override;
  void arrow(std::uint32_t site, std::int32_t x, std::int32_t y, std::int32_t size, std::int32_t direction, std::uint32_t colour) override;
  float gauge(std::uint32_t site, std::int32_t value, std::int32_t maximum, std::int32_t scale) override;
  void fill(std::uint32_t site, std::uint32_t rect, std::uint32_t colour, std::uint32_t tint, std::int32_t flag) override;
  void packet(std::uint32_t site, std::int32_t kind) override;
  void helper(std::uint32_t site, std::uint32_t address, std::initializer_list<std::uint32_t> ints) override;
  std::uint32_t exeWord(std::uint32_t address) override;

 private:
  std::uint32_t textRef(const RoomText& text);
  std::uint32_t plainRef(RoomText::Kind kind, std::uint32_t address, std::uint32_t value);
  MenuKit& kit_;
};

}  // namespace kamata::ui::menu::music_room

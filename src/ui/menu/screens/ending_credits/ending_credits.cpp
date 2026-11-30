#include "ui/menu/screens/ending_credits/ending_credits.h"

#include <bit>
#include <cstdint>

#include "core/convert.h"
#include "ui/menu/kit/ext/ending_state.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/text_ref.h"
#include "view/ending_helpers.h"
#include "view/ending_roll.h"

namespace kamata::ui::menu {

namespace {

namespace ending = kit::ext::ending;
namespace race = kit::ext::race;
namespace sw = kit::ext::ending::slot_word;
namespace helpers = view::ending_helpers;   // the helpers' addresses (one owner: the layer builder and the host read them too)

constexpr std::uint32_t kMusicRamp = 0x299438;   // the sound library's level ramp, raised on the way out (a helper call of the race side, not compared by the walks)

// ---- Sites (0x237ED8, from the disassembly; the drawn ones proved by the walk of run k8-end-c) ---------------------------------------------------------------------------------------------------------------------
constexpr Site kSkipRamp = 0x237F2C, kSkipMusicStop = 0x237F34, kSkipStreamExit = 0x237F3C;   // Start
constexpr Site kMusicEnd = 0x237F64;                                                          // the music stops at tick 0x3714
constexpr Site kWideBars = 0x237F7C, kBars = 0x237F84, kTitleCards = 0x237FA8, kRoll = 0x237FCC;
constexpr Site kEndRamp = 0x23800C, kEndMusicStop = 0x238014, kEndStreamExit = 0x23801C;      // the picture table's end record
constexpr Site kPictureExpand = 0x238044, kPictureSend = 0x238050, kPictureDraw = 0x238510;
// 0x247100, the title cards.
constexpr Site kTicker = 0x24713C, kFirstCard = 0x247154, kSecondCard = 0x24716C, kTableCard = 0x2471A4;
constexpr Site kCardFade = 0x246EC0, kFirstCardDraw = 0x246ECC;                                  // 0x246E70
constexpr Site kSecondFadeIn = 0x246F60, kSecondFadeOut = 0x246F7C, kSecondCardDraw = 0x246F88, kSecondLetters = 0x246FA8, kSecondGlow = 0x246FB8;   // 0x246F08
constexpr Site kTableFadeIn = 0x247058, kTableFadeOut = 0x247094, kTableLetters = 0x2470B0, kTableGlow = 0x2470C0;   // 0x246FF0
// 0x247690, the staff roll.
constexpr Site kRollText = 0x2476E8, kRollBeams = 0x2476F4;
constexpr auto kRollLine = view::ending_roll::kLineSites;   // the four copies of a name (view/ending_roll.h: the builder draws them adding)

// ---- The game's numbers -----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kStartButton = 0x800;
constexpr std::uint32_t kMenusHandler = outside_word::kHandlerMenus;
constexpr std::uint32_t kMusicEndTick = 0x3714, kWideBarsEnd = 0x4AB;
constexpr std::uint32_t kPictureTable = 0x2FC8A8, kFadeTable = 0x2FCA50, kZoomTable = 0x2FCA70;   // pointers to records of eight (pictures) and four (fades, zoom) longs
constexpr std::uint32_t kCardTable = 0x304218, kCardTableEnd = 0x304470, kCardRecordBytes = 0x28;   // the title cards: {start, length, ...}
constexpr std::uint32_t kSecondCardLetters = 0x304470, kSecondCardLength = 0x21C, kSecondCardTicks = 0x21D;   // the letters' record and length; the card runs one tick longer
constexpr std::uint32_t kTickerFirst = 0x3C, kTickerLength = 0x461, kFirstCardFirst = 0x4A8, kFirstCardLength = 0x1A5, kSecondCardFirst = 0x6FA;
constexpr std::uint32_t kRollFirst = 0x8EC, kRollLength = 0x2E0E, kRollScrollFirst = 0x964;
constexpr std::uint32_t kRollTable = 0x321550, kRollLines = 0xD1, kRollRecordBytes = 12;
constexpr std::uint32_t kRollColour[4] = {0x80101010, 0x80303030, 0x80303030, 0x80101010};
constexpr std::uint32_t kPicturePack = 0x38, kRollPack = 0x39;   // the sections of the ending's pack the cards and the roll draw from (not compared: the walk logs them as addresses)
constexpr std::uint32_t kGlow = 0x2000;

float real(std::uint32_t word) { return std::bit_cast<float>(word); }
std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }
std::int16_t lowHalf(std::uint32_t word) { return static_cast<std::int16_t>(word & 0xFFFFu); }
std::int16_t highHalf(std::uint32_t word) { return static_cast<std::int16_t>(word >> 16); }
std::uint32_t halves(std::int16_t low, std::int16_t high) { return static_cast<std::uint16_t>(low) | static_cast<std::uint32_t>(static_cast<std::uint16_t>(high)) << 16; }
void setLow(std::uint32_t& word, std::int16_t value) { word = (word & 0xFFFF0000u) | static_cast<std::uint16_t>(value); }

// A record of the executable's tables: field `n` of eight-byte fields (the game keeps them as longs and reads their low words).
struct Record {
  const MenuKit& kit;
  std::uint32_t address;
  std::int32_t field(std::uint32_t n) const { return static_cast<std::int32_t>(kit.exeWord(address + 8 * n)); }
};
Record recordOf(MenuKit& kit, std::uint32_t table, std::uint32_t index) { return Record{kit, kit.exeWord(table + 4 * index)}; }

// The way out, by Start or by the picture table's end: the music's ramp raised (helper, not compared), the music stopped, the stream wait ended, the set-up's state cleared and the handler of the menus written.
MenuResult leave(MenuKit& kit, ending::Pool& p, Site ramp, Site stop, Site stream) {
  race::helper(kit, ramp, kMusicRamp, {2, 0});
  kit.sound(stop, SoundFn::MusicStop, {});
  kit.loader(stream, LoaderFn::StreamWait, {});
  p.state = 0;
  kit.state().outside[outside_word::kFlowHandler] = kMenusHandler;
  MenuResult result;
  result.kind = MenuResultKind::Exit;
  result.code = kMenusHandler;
  return result;
}

// 0x247560: the staff roll's names, 209 lines of the table at 0x321550 (font, column, line, text) scrolling up from tick 0x964; a line on screen is drawn four times, a unit apart, dark, light, light, dark.
void drawRollText(MenuKit& kit, std::uint32_t tick) {
  race::helper(kit, kRollText, helpers::kEndingNamesHelper, {tick});
  const std::int32_t scrolled = static_cast<std::int32_t>(tick) - static_cast<std::int32_t>(kRollScrollFirst);
  if (scrolled < 0) return;
  for (std::uint32_t i = 0; i < kRollLines; ++i) {
    const std::uint32_t at = kRollTable + kRollRecordBytes * i;
    const std::uint32_t head = kit.exeWord(at);
    const std::int32_t line = static_cast<std::int32_t>(kit.exeWord(at + 4));
    const std::int32_t y = (0xCB0 - (scrolled * 0x10628) / 0x2D1E) + line * 8;
    if (static_cast<std::uint32_t>(y - 0xC0) >= 0xBF1u) continue;
    const int font = static_cast<int>(head & 0xFFFFu);
    const int x = static_cast<int>(static_cast<std::int16_t>(head >> 16)) * 0x10 + 0x3A0;
    const std::uint32_t text = exeText(kit.exeWord(at + 8));
    for (std::size_t k = 0; k < kRollLine.size(); ++k) kit.text(kRollLine[k], font, x, y + 8 * static_cast<int>(k), text, kRollColour[k]);
  }
}

// 0x247690: the staff roll (ticks 0x8EC to 0x36FA): its names and the beams behind them (`0x2471D8`, a helper whose packets the trace cannot show).
void drawRoll(MenuKit& kit, std::uint32_t tick) {
  race::helper(kit, kRoll, helpers::kEndingRollHelper, {tick}).extra[0] = kRollPack;
  if (tick - kRollFirst >= kRollLength) return;
  drawRollText(kit, tick);
  race::helper(kit, kRollBeams, helpers::kEndingBeamsHelper, {tick - kRollFirst});
}

// The title cards' fade helper `0x2432F0(ordering slot, alpha, 0)`: its first argument is the ordering table's slot, an address of the game, so the call carries 0 there (not compared by the walks).
void cardFade(MenuKit& kit, Site site, std::int32_t alpha) { race::helper(kit, site, helpers::kEndingFadeHelper, {0, static_cast<std::uint32_t>(alpha), 0}); }

// 0x247100: the title cards. A ticker (`0x246C88`, ticks 0x3C to 0x49C), the first card (`0x246E70`), the second (`0x246F08`) and the table's cards (`0x246FF0`), each with its fades.
void drawTitleCards(MenuKit& kit, std::uint32_t tick) {
  race::helper(kit, kTitleCards, helpers::kEndingTitleCardsHelper, {tick}).extra[0] = kPicturePack;
  if (tick - kTickerFirst < kTickerLength) race::helper(kit, kTicker, helpers::kEndingTickerHelper, {tick - kTickerFirst});
  if (const std::uint32_t t = tick - kFirstCardFirst; t < kFirstCardLength) {
    race::helper(kit, kFirstCard, helpers::kEndingFirstCardParent, {t});
    if (t > 0x168) cardFade(kit, kCardFade, static_cast<std::int32_t>((t - 0x168) * 0x80 / 0x3C));
    race::helper(kit, kFirstCardDraw, helpers::kEndingFirstCardHelper, {0, t});
  }
  if (const std::uint32_t t = tick - kSecondCardFirst; t < kSecondCardTicks) {
    race::helper(kit, kSecondCard, helpers::kEndingSecondCardParent, {t});
    const std::int32_t s = static_cast<std::int32_t>(t);
    if (s < 0xB4) cardFade(kit, kSecondFadeIn, 0x80 - (s << 7) / 0xB4);
    if (s > 0x218) cardFade(kit, kSecondFadeOut, (s - 0x218) * 0x20);
    race::helper(kit, kSecondCardDraw, helpers::kEndingSecondCardHelper, {0, t});
    race::helper(kit, kSecondLetters, helpers::kEndingLettersHelper, {0, t, kSecondCardLength, kSecondCardLetters});
    race::helper(kit, kSecondGlow, helpers::kEndingGlowHelper, {0, kGlow});
  }
  for (std::uint32_t at = kCardTable; at < kCardTableEnd; at += kCardRecordBytes) {
    const std::int32_t start = static_cast<std::int32_t>(kit.exeWord(at)), length = static_cast<std::int32_t>(kit.exeWord(at + 4));
    const std::int32_t t = static_cast<std::int32_t>(tick) - start;
    if (t < 0 || t >= length) continue;
    race::helper(kit, kTableCard, helpers::kEndingTableCardParent, {static_cast<std::uint32_t>(t), static_cast<std::uint32_t>(length), at});
    if (t < 0x3C) cardFade(kit, kTableFadeIn, 0x80 - (t << 7) / 0x3C);
    else if (const std::int32_t left = t + 0x3C - length; left > 0) cardFade(kit, kTableFadeOut, left * 0x80 / 0x3C);
    race::helper(kit, kTableLetters, helpers::kEndingLettersHelper, {0, static_cast<std::uint32_t>(t), static_cast<std::uint32_t>(length), at});
    race::helper(kit, kTableGlow, helpers::kEndingGlowHelper, {0, kGlow});
  }
}

// A picture record of 0x2FC8A8 starts: its section of the pack is expanded and sent (two helpers whose arguments are addresses), and it goes into the next slot with its counts, texture word and size.
void startPicture(MenuKit& kit, ending::Pool& p, const Record& r) {
  race::helper(kit, kPictureExpand, helpers::kEndingPictureExpandHelper, {}).extra[0] = static_cast<std::uint32_t>(r.field(4));
  race::helper(kit, kPictureSend, helpers::kEndingPictureSendHelper, {});
  std::uint32_t* s = &p.slots[p.ring * ending::kSlotWords];
  s[sw::kLive] = 1;
  s[sw::kTexLow] = static_cast<std::uint32_t>(r.field(5));
  s[sw::kTexHigh] = kit.exeWord(r.address + 5 * 8 + 4);
  s[sw::kFadeIn] = halves(static_cast<std::int16_t>(r.field(1)), static_cast<std::int16_t>(r.field(1)));
  s[sw::kHold] = halves(static_cast<std::int16_t>(r.field(2)), static_cast<std::int16_t>(r.field(2)));
  s[sw::kFadeOut] = halves(static_cast<std::int16_t>(r.field(3)), static_cast<std::int16_t>(r.field(3)));
  setLow(s[sw::kPicture], static_cast<std::int16_t>(r.field(4)));
  s[sw::kSize] = halves(static_cast<std::int16_t>(r.field(6)), static_cast<std::int16_t>(r.field(7)));
  ++p.schedule;
  p.ring = (p.ring + 1) % ending::kSlots;
}

// The slots' shares, one tick (0x237ED8's loop over the three slots): the fade in rises, the hold is 1, the fade out falls; a slot whose counts are all spent is no longer live.
void stepSlots(ending::Pool& p) {
  for (std::size_t i = 0; i < ending::kSlots; ++i) {
    std::uint32_t* s = &p.slots[i * ending::kSlotWords];
    s[sw::kRatio] = 0;
    if (s[sw::kLive] == 0) continue;
    if (lowHalf(s[sw::kFadeIn]) != 0) {
      const int start = highHalf(s[sw::kFadeIn]), left = lowHalf(s[sw::kFadeIn]);
      setLow(s[sw::kFadeIn], static_cast<std::int16_t>(left - 1));
      s[sw::kRatio] = bits(static_cast<float>(start - left) / static_cast<float>(start));
    } else if (lowHalf(s[sw::kHold]) != 0) {
      s[sw::kRatio] = bits(1.0f);
      setLow(s[sw::kHold], static_cast<std::int16_t>(lowHalf(s[sw::kHold]) - 1));
    } else if (lowHalf(s[sw::kFadeOut]) != 0) {
      const int left = lowHalf(s[sw::kFadeOut]), start = highHalf(s[sw::kFadeOut]);
      setLow(s[sw::kFadeOut], static_cast<std::int16_t>(left - 1));
      s[sw::kRatio] = bits(static_cast<float>(left) / static_cast<float>(start));
    } else {
      s[sw::kLive] = 0;
    }
  }
}

// The screen's fade (0x1E2D078): rises over its first count, holds, falls over its last; 0 while no record runs.
void stepFade(ending::Pool& p) {
  p.fade = bits(0.0f);
  if (p.fadeLive == 0) return;
  if (lowHalf(p.fadeIn) != 0) {
    const int left = lowHalf(p.fadeIn), start = highHalf(p.fadeIn);
    // The console's divide: the screen's fade divides by a zero count after a record with no fade out (run k8-end-c: the picture alpha is 0x7FFFFFFF, then 0x80000000, for the twelve ticks picture 102 still shows
    // after the hold of the record at 10570).
    p.fade = bits(core::consoleQuotient(static_cast<float>(start - left), static_cast<float>(start)));
    setLow(p.fadeIn, static_cast<std::int16_t>(left - 1));
  } else if (lowHalf(p.fadeHold) != 0) {
    setLow(p.fadeHold, static_cast<std::int16_t>(lowHalf(p.fadeHold) - 1));
    p.fade = bits(1.0f);
  } else {
    const int left = lowHalf(p.fadeOut), start = highHalf(p.fadeOut);
    p.fade = bits(core::consoleQuotient(static_cast<float>(left), static_cast<float>(start)));
    setLow(p.fadeOut, static_cast<std::int16_t>(left - 1));
    if (left == 1) p.fadeLive = 0;   // a record with no fade out never ends this way: its count goes on below zero until the next record
  }
}

// The pictures' scale (0x1E2D068): from one hundredth value to another over its count; 1 while no record runs.
void stepZoom(ending::Pool& p) {
  p.zoom = bits(1.0f);
  if (p.zoomLive == 0) return;
  const int left = lowHalf(p.zoomCount), start = highHalf(p.zoomCount);
  const int from = lowHalf(p.zoomFromTo), to = highHalf(p.zoomFromTo);
  p.zoom = bits(static_cast<float>(from * left + to * (start - left)) / static_cast<float>(start * 100));
  setLow(p.zoomCount, static_cast<std::int16_t>(left - 1));
  if (left == 1) p.zoomLive = 0;
}

// The shares are scaled down together when they add up to more than 1 (in doubles: the library's routines), by the sum taken before the first is scaled.
void normaliseSlots(ending::Pool& p) {
  const auto ratio = [&](std::size_t i) { return real(p.slots[i * ending::kSlotWords + sw::kRatio]); };
  const float sum = (ratio(0) + ratio(1)) + ratio(2);
  if (!(static_cast<double>(sum) > 1.0)) return;
  for (std::size_t i = 0; i < ending::kSlots; ++i) {
    std::uint32_t& r = p.slots[i * ending::kSlotWords + sw::kRatio];
    r = bits(static_cast<float>(static_cast<double>(real(r)) * (1.0 / static_cast<double>(sum))));
  }
}

// The three slots drawn, oldest first (from the slot after the newest record's): `0x238578(zoom, alpha, texture word, width, height)`, the alpha being the share times the fade times 128. The picture's
// section rides in `extra[0]` and its slot in `extra[1]` for the layer builder and the host's picture fill.
void drawSlots(MenuKit& kit, const ending::Pool& p) {
  std::uint32_t at = p.schedule;
  for (std::size_t k = 0; k < ending::kSlots; ++k) {
    at = (at + 1) % ending::kSlots;
    const std::uint32_t* s = &p.slots[at * ending::kSlotWords];
    const float share = real(s[sw::kRatio]) * real(p.fade);
    const std::int32_t alpha = core::softFloatToInt32(static_cast<float>(static_cast<double>(share) * 128.0));
    view::MenuCall& call = race::helper(kit, kPictureDraw, helpers::kEndingPictureHelper,
                                        {static_cast<std::uint32_t>(alpha), s[sw::kTexLow], static_cast<std::uint32_t>(lowHalf(s[sw::kSize])), static_cast<std::uint32_t>(highHalf(s[sw::kSize]))}, {real(p.zoom)});
    call.extra[helpers::kSectionExtra] = static_cast<std::uint32_t>(lowHalf(s[sw::kPicture]));
    call.extra[helpers::kSlotExtra] = at;   // the game's slot the picture was sent into: the host keeps one texture per slot
  }
}

}  // namespace

MenuResult stepEndingCredits(MenuKit& kit, std::size_t row) {
  ending::Pool p = readPool<ending::Pool>(kit.state(), row);
  MenuResult result;
  if ((kit.pads().pad[0].pressed & kStartButton) != 0) result = leave(kit, p, kSkipRamp, kSkipMusicStop, kSkipStreamExit);   // the tick is still drawn
  if (p.tick == kMusicEndTick) kit.sound(kMusicEnd, SoundFn::MusicStop, {});
  if (p.tick < kWideBarsEnd) race::helper(kit, kWideBars, helpers::kEndingWideBarsHelper, {});
  race::helper(kit, kBars, helpers::kEndingBarsHelper, {});
  drawTitleCards(kit, p.tick);
  drawRoll(kit, p.tick);

  const Record picture = recordOf(kit, kPictureTable, p.schedule);
  if (static_cast<std::int32_t>(p.tick) == picture.field(0)) {
    if (picture.field(1) < 0) {
      result = leave(kit, p, kEndRamp, kEndMusicStop, kEndStreamExit);   // the end record: nothing more is drawn
      writePool(kit.state(), row, p);
      return result;
    }
    startPicture(kit, p, picture);
  }
  if (const Record fade = recordOf(kit, kFadeTable, p.fadeRecord); static_cast<std::int32_t>(p.tick) == fade.field(0)) {
    if (fade.field(1) >= 0) {
      p.fadeLive = 1;
      p.fadeIn = halves(static_cast<std::int16_t>(fade.field(1)), static_cast<std::int16_t>(fade.field(1)));
      p.fadeHold = halves(static_cast<std::int16_t>(fade.field(2)), static_cast<std::int16_t>(fade.field(2)));
      p.fadeOut = halves(static_cast<std::int16_t>(fade.field(3)), static_cast<std::int16_t>(fade.field(3)));
    }
    ++p.fadeRecord;
  }
  if (const Record zoom = recordOf(kit, kZoomTable, p.zoomRecord); static_cast<std::int32_t>(p.tick) == zoom.field(0)) {
    if (zoom.field(1) >= 0) {
      p.zoomLive = 1;
      p.zoomCount = halves(static_cast<std::int16_t>(zoom.field(1)), static_cast<std::int16_t>(zoom.field(1)));
      p.zoomFromTo = halves(static_cast<std::int16_t>(zoom.field(2)), static_cast<std::int16_t>(zoom.field(3)));
    }
    ++p.zoomRecord;
  }
  stepSlots(p);
  stepFade(p);
  stepZoom(p);
  normaliseSlots(p);
  drawSlots(kit, p);
  ++p.tick;
  writePool(kit.state(), row, p);
  return result;
}

}  // namespace kamata::ui::menu

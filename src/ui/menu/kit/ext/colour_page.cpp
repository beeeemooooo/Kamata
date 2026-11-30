#include "ui/menu/kit/ext/colour_page.h"

#include "ui/menu/kit/ext/entry_backdrop.h"
#include "ui/menu/kit/ext/entry_text.h"
#include "ui/menu/kit/ext/u1b_primitives.h"

namespace kamata::ui::menu::kit::ext::colour_page {

namespace {

// ---- Sites of 0x2845F0 (the jal's address plus 8; proved by the New Entry walk W1 (ticks 1323 to 1352) and the factory walk W5b) --------------------------------------------------------------------------------------
constexpr Site kHeadWidth = 0x284660, kHeadColour = 0x284678, kHeadText = 0x284690, kTeamWidth = 0x2846B8, kTeamColour = 0x2846D0, kTeamText = 0x2846E8, kDriverWidth = 0x284708, kDriverColour = 0x284720,
               kDriverText = 0x284738, kTypeColour = 0x284758, kTypeText = 0x284770;
constexpr Site kGaugeIn = 0x284844, kGaugeLeft = 0x28481C, kGaugeRight = 0x284864, kGaugeFar = 0x28489C, kGaugeSlide = 0x2848E4, kCardColour = 0x2848F8, kCardSprite = 0x284918, kSaveA = 0x284924,
               kGaugeFadeA = 0x284974, kFadeA = 0x28498C, kFadeAFull = 0x28499C, kFrameColourA = 0x2849A8, kFrameSpriteA = 0x2849C8, kFrameColourB = 0x2849D0, kFrameSpriteB = 0x2849F0, kRestoreA = 0x2849FC,
               kSaveB = 0x284A34, kGaugeFadeB = 0x284A84, kFadeB = 0x284A9C, kFadeBFull = 0x284AAC, kPanelColour = 0x284AB8, kPanelFill = 0x284AD4, kRestoreB = 0x284AE0;
constexpr Site kCardPacket = 0x284B10;   // the unlogged packet `0x21F980` appends to the draw chain (the cards' texture packet): not a call the trace shows

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kTeamNameFormat = 0x32E630, kSelectColourText = 0x32E640, kDriverNameFormat = 0x32E658, kTypeFormat = 0x3341D0;
constexpr std::uint32_t kRectangle = 0x1D6ACC8;   // the rectangle block the game builds its fills in
constexpr int kTextColour = 0xFB, kSelectedColour = 0xF8, kPanelColourId = 0x85;
constexpr int kCardCount = 4, kCardPicture = 99, kFramePicture = 0x6F;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The card index modulo 4 as the game computes it (an arithmetic shift of the value, or of the alternative when the value is negative).
int wrapped(int value, int alternative) {
  const int basis = value >= 0 ? value : alternative;
  return value + (basis >> 2) * -4;
}

}  // namespace

void draw(MenuKit& kit) {
  const career::Record& record = kit.record();
  std::uint32_t& counter = kit.word(word::kCounter);
  const int selected = asInt(kit.word(word::kSelH));
  const int previous = asInt(kit.word(word::kSelHPrev));
  const int subMode = asInt(kit.word(word::kSubMode));
  counter = counter + 1;
  entry::centredText(kit, 2, 0x44, entry::copied(kit, kSelectColourText), kHeadWidth, kHeadColour, kHeadText, kTextColour);
  entry::centredText(kit, 5, 0x14A, entry::formatted(kit, kTeamNameFormat, entry::viewOf(record.name_long)), kTeamWidth, kTeamColour, kTeamText, kTextColour);
  entry::centredText(kit, 5, 0x15A, entry::formatted(kit, kDriverNameFormat, entry::viewOf(record.name_short)), kDriverWidth, kDriverColour, kDriverText, kTextColour);
  const std::uint32_t typeText = u1b::bufferText(kit.context().frame, kTypeFormat, {u1b::FormatArg::number(selected + 0x41)});
  kit.text(kTypeText, 0, 0x118, 0x74, typeText, kit.colour(kTypeColour, kTextColour));
  const int direction = (selected == previous - 1 || selected == previous + 3) ? -1 : 1;
  if (subMode != -1) {
    const int count = asInt(counter);
    for (int card = 0; card < kCardCount; ++card) {
      int x = 0, picture = 0;
      if (card == 1) {
        kit.gauge(kGaugeIn, count, kSlideTicks, 0x7F);
        picture = selected;
      } else if (card == 0) {
        x = -0x104;
        kit.gauge(kGaugeLeft, kSlideTicks - count, 0x10, 0x7F);
        picture = wrapped(selected + 3, selected + 6);
      } else if (card == 2) {
        x = 0x104;
        kit.gauge(kGaugeRight, kSlideTicks - count, 0x10, 0x7F);
        picture = wrapped(selected + 1, selected + 4);
      } else {
        kit.gauge(kGaugeFar, kSlideTicks - count, 0x10, 0x7F);
        x = direction * -0x208;
        picture = wrapped(selected + 2, selected + 5);
      }
      x += static_cast<int>(kit.gauge(kGaugeSlide, kSlideTicks - count, kSlideTicks, direction * 0x104));
      kit.sprite(kCardSprite, picture + kCardPicture, x, 0x8E, 0xFFFFFF, 1, kit.colour(kCardColour, kTextColour));
      const bool fadesIn = card == 1;
      const bool fadesOut = (direction == -1 && card == 2) || (direction == 1 && card == 0);
      const auto fade = [&](int entryId, int base, Site gaugeSite, Site fadeSite, Site fullSite) {
        if (fadesIn || fadesOut) {
          const float level = kit.gauge(gaugeSite, fadesIn ? count : kSlideTicks - count, kSlideTicks, base);
          kit.colourFade(fadeSite, entryId, static_cast<int>(127.0f - level));
        } else {
          kit.colourFade(fullSite, entryId, 0x7F);
        }
      };
      kit.colourSave(kSaveA, 0, kSelectedColour);
      fade(kSelectedColour, 0x7F, kGaugeFadeA, kFadeA, kFadeAFull);
      kit.sprite(kFrameSpriteA, kFramePicture, x + 0xCD, 0x88, 0xFFFFFF, 1, kit.colour(kFrameColourA, kSelectedColour));
      kit.sprite(kFrameSpriteB, kFramePicture, x + 0xCD, 0x88, 0xFFFFFF, 1, kit.colour(kFrameColourB, kTextColour));
      kit.colourRestore(kRestoreA, 0, kSelectedColour);
      kit.colourSave(kSaveB, 0, kPanelColourId);
      fade(kPanelColourId, 0x76, kGaugeFadeB, kFadeB, kFadeBFull);
      kit.fill(kPanelFill, kRectangle, x + 0xD4, 0x8F, 0xD4, 0x84, kit.colour(kPanelColour, kPanelColourId), 0xFFFFFF, 1);
      kit.colourRestore(kRestoreB, 0, kPanelColourId);
    }
    kit.directPacket(kCardPacket, 0x21F980, {0, 0, 0, 0});   // the draw chain's link (`0x21F980`): unlogged
  }
  entry::backdrop(kit);
}

void storePreset(MenuKit& kit, const exe::ExeTables& tables) {
  career::Record& record = kit.record();
  const std::size_t slot = static_cast<std::size_t>(record.colour_slot) % record.team_colours.size();
  const std::size_t preset = static_cast<std::size_t>(record.colour_preset) % exe::kPresetCount;
  for (std::size_t line = 0; line < 4; ++line)
    record.team_colours[slot][line] = career::Rgb{tables.teamPresets[preset][line * 3], tables.teamPresets[preset][line * 3 + 1], tables.teamPresets[preset][line * 3 + 2]};
}

}  // namespace kamata::ui::menu::kit::ext::colour_page

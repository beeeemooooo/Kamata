// The list screens' selection bar `0x27C248` (selection_bar.h). Written for the garage (K8 G1, proved on W15) and moved here when the factory's list needed it (K8 U5).
#include "ui/menu/kit/ext/selection_bar.h"

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/runner_draw.h"

namespace kamata::ui::menu::kit::ext::bar {

namespace {

// The jal's address plus 8, from the disassembly of 0x27C248.
constexpr Site kBarMarkColour = 0x27C2A0, kBarMark = 0x27C2CC, kBarGrow = 0x27C2E4, kBarSaveA = 0x27C304, kBarGaugeA = 0x27C314, kBarFadeA = 0x27C32C;
constexpr Site kBarLineColour[4] = {0x27C334, 0x27C340, 0x27C36C, 0x27C378}, kBarLine[2] = {0x27C364, 0x27C39C}, kBarRestoreA = 0x27C3A8;
constexpr Site kBarShadowColour = 0x27C3B0, kBarShadow = 0x27C3D0, kBarSaveB = 0x27C3DC, kBarGaugeB = 0x27C3EC, kBarFadeB = 0x27C404;
constexpr Site kBarShadowLineColour[4] = {0x27C40C, 0x27C418, 0x27C444, 0x27C450}, kBarShadowLine[2] = {0x27C43C, 0x27C474}, kBarRestoreB = 0x27C480;
constexpr Site kStripGauge = 0x27C4D0, kStripSave[2] = {0x27C4F0, 0x27C548}, kStripFadeGauge[2] = {0x27C508, 0x27C560}, kStripColour[2] = {0x27C524, 0x27C57C}, kStripRestore[2] = {0x27C534, 0x27C58C};
constexpr Site kBarStrip = 0x27C5A0;   // the strip's packet: stores, no call (the address of the loop's kick, assumed)
constexpr int kTextColour = 0xFB, kShadowColour = 0xF6, kLineColour = 0xF3;

std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }
int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
int truncated(float v) { return static_cast<int>(v); }

}  // namespace

void selectionBar(MenuKit& kit, int y, int width) {
  const int tick = asInt(kit.word(word::kTimer20));
  kit.sprite(kBarMark, 0x5F, 0x3E, y, 0xFFFFFF, 1, kit.colour(kBarMarkColour, kTextColour));
  const int length = truncated(kit.gauge(kBarGrow, tick, 0x12, 0x280));
  kit.colourSave(kBarSaveA, 0, kLineColour);
  kit.colourFade(kBarFadeA, kLineColour, truncated(127.0f - kit.gauge(kBarGaugeA, tick, 0x12, 0x7F)));
  for (int i = 0; i < 2; ++i) {
    const int lineY = i == 0 ? y - 4 : y + 0x10;
    const std::uint32_t from = kit.colour(kBarLineColour[i * 2], kLineColour), to = kit.colour(kBarLineColour[i * 2 + 1], kLineColour);
    gradientLine(kit, kBarLine[i], 0, lineY, length, lineY, from, to, 0xFFFFFF);
  }
  kit.colourRestore(kBarRestoreA, 0, kLineColour);
  kit.sprite(kBarShadow, 0x5F, 0x40, y + 2, 0xFFFFFF, 1, kit.colour(kBarShadowColour, kShadowColour));
  kit.colourSave(kBarSaveB, 0, kShadowColour);
  kit.colourFade(kBarFadeB, kShadowColour, truncated(127.0f - kit.gauge(kBarGaugeB, tick, 0x12, 0x7F)));
  for (int i = 0; i < 2; ++i) {
    const int lineY = i == 0 ? y - 2 : y + 0x12;
    const std::uint32_t from = kit.colour(kBarShadowLineColour[i * 2], kShadowColour), to = kit.colour(kBarShadowLineColour[i * 2 + 1], kShadowColour);
    gradientLine(kit, kBarShadowLine[i], 0, lineY, length, lineY, from, to, 0xFFFFFF);
  }
  kit.colourRestore(kBarRestoreB, 0, kShadowColour);
  for (int pass = 0; pass < 2; ++pass) {
    const int slid = truncated(kit.gauge(kStripGauge, tick, 0x12, 0x220 - width));
    const int id = pass == 0 ? kTextColour : kShadowColour;
    kit.colourSave(kStripSave[pass], 0, id);
    runner::colourDarken(kit, id, truncated(127.0f - kit.gauge(kStripFadeGauge[pass], tick, 0x12, 0x7F)));
    const std::uint32_t colour = kit.colour(kStripColour[pass], id);
    kit.colourRestore(kStripRestore[pass], 0, id);
    kit.directPacket(kBarStrip, view::garage_bar_packet::kKind, {asWord(0x280 - slid + pass * 2), asWord(y + pass * 2), colour, asWord(pass)});
  }
}

}  // namespace kamata::ui::menu::kit::ext::bar

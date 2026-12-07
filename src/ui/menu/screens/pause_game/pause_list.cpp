// The pause's item list, state 1 (and 0x14 after its fade).
#include "ui/menu/screens/pause_game/pause_game_parts.h"

namespace kamata::ui::menu::pause_game {

namespace {

// The text the game formats with `sprintf(0x1E2F550, format)` from the table's strings, then measures and draws centred.
void descriptionLine(Pause& p, std::uint32_t format, Site widthSite, Site colourSite, Site textSite, int y) {
  const std::uint32_t text = u1b::bufferText(p.kit.context().frame, format);
  const int width = p.kit.textWidth(widthSite, 0x11, text);
  const std::uint32_t colour = p.kit.colour(colourSite, 0xEB);
  p.kit.text(textSite, 0x11, 0x140 - width / 2, y, text, colour);
}

// One 3D letter of the selected item's name, drawn as the game does while the name turns: the colour saved, the alpha eased, the letter, the colour restored.
// The pose the game writes into the letters' record `[gp - 0x5640]` before the call is not an argument: the screen hands it to the builder as a `RaceLetter` request (K8 R6, docs/status/k8/r6.md 1): x 310, y 212,
// the scale `S - (n % 60) / 40` and the turn about z `wrap(4 n)` degrees (the constants S and the degree's size at `scaleAddress`, `turnAddress`), the lift 260, and the colour entry 0xE3 after the fade.
void animatedLetter(Pause& p, int elapsed, int index, Site saveSite, Site gaugeSite, Site fadeSite, Site letterSite, Site restoreSite, std::uint32_t lettersModel, std::uint32_t scaleAddress, std::uint32_t turnAddress) {
  constexpr float kPoseX = 310.0f, kPoseY = 212.0f, kLift = 260.0f;
  constexpr std::uint32_t kMode = 0xA300;
  MenuKit& kit = p.kit;
  const Item& item = p.items[static_cast<std::size_t>(p.cur()) + 1];
  const float scale = kit.exeReal(scaleAddress) - static_cast<float>(elapsed % 0x3C) / 40.0f;
  const float turn = wrapAngle(static_cast<float>(elapsed * 4)) * kit.exeReal(turnAddress);
  kit.colourSave(saveSite, 0, 0xE3);
  const float eased = kit.gaugeEased(gaugeSite, elapsed % 0x3C, 10, 10, 0x32, 0x14);
  kit.colourFade(fadeSite, 0xE3, asInt(asWord(f2i(127.0f - eased)) & 0xFF));
  const int character = static_cast<std::int8_t>(kit.exeByte(item.label + static_cast<std::uint32_t>(item.length > 0 ? index % item.length : 0))) - 0x21;
  race::helper(kit, letterSite, kHelperLetter, {lettersModel, asWord(character), kMode});
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceLetter), letterSite,
                     {asWord(character), kMode, std::bit_cast<std::uint32_t>(kPoseX), std::bit_cast<std::uint32_t>(kPoseY), std::bit_cast<std::uint32_t>(scale), kit.state().kit.colours[0xE3],
                      std::bit_cast<std::uint32_t>(turn), std::bit_cast<std::uint32_t>(kLift)});
  kit.colourRestore(restoreSite, 0, 0xE3);
}

// The list's backdrop: the opening ring and the two description lines of the selected item.
void drawListHeader(Pause& p, int c) {
  MenuKit& kit = p.kit;
  race::helper(kit, 0x25D118, kHelperAlpha, {0, 1, 0, 1, 0});
  race::helper(kit, 0x25D138, kHelperRing, {asWord(c * -6 + 0x168), 0x74, 4});
  kit.colour(0x260040, 0xEB);   // the ring's own colour fetch (inside 0x25FFF0)
  const int alpha = f2i(kit.gauge(0x25D148, c, 0x3C, 0xA2));
  race::helper(kit, 0x25D168, kHelperAlpha, {0, 1, 2, 1, asWord(alpha + 0x1E)});

  const Item& selected = p.items[static_cast<std::size_t>(p.cur()) + 1];
  if (c > 0x50) {
    const std::uint32_t base = kDescriptionTable + (selected.id - 1) * 0x50;
    descriptionLine(p, base, 0x25D1C8, 0x25D1E0, 0x25D1F8, 0x160);
    descriptionLine(p, base + 0x28, 0x25D234, 0x25D24C, 0x25D264, 0x174);
    race::helper(kit, 0x25D26C, kHelperLayer, {3});
  }
}

// The five rows: a colour word each (the title, the items, the chances line), and the row's sprite once its turn has come.
void drawListRows(Pause& p, int c) {
  MenuKit& kit = p.kit;
  std::array<std::uint32_t, 5> colours{};
  const int itemEnd = p.lastItem + 2;
  int threshold = 0x3C;
  for (int e = 0; e < 5; ++e, threshold += 3) {
    const int ramp = (c - threshold) * 5;
    const std::size_t at = static_cast<std::size_t>(e);
    if (e < 1 || itemEnd <= e) {
      colours[at] = kit.colour(0x25D33C, 0xEB) + asWord((ramp < 0x81 ? ramp : 0x80) * 0x1000000) + 0x80000000u;
    } else {
      const bool isCurrent = p.cur() + 1 == e;
      int a = ramp;
      if (isCurrent ? ramp > 0x80 : ramp > 0x40) a = isCurrent ? 0x80 : 0x40;
      colours[at] = kit.colour(0x25D300, 0xEB) + 0x80000000u + asWord((isCurrent ? a + 0x40 : a) * 0x1000000);
    }
    if (threshold < c) {
      if (itemEnd <= e) {
        if (p.is(RaceMode::GrandPrix)) {
          race::helper(kit, 0x25D3B8, kHelperSprite, {0x1B, 0xFE, asWord(p.items[at].y), colours[at]});
          colours[at] = kit.colour(0x25D3C0, 0xE8) + asWord((ramp < 0x81 ? ramp : 0x80) * 0x1000000) + 0x80000000u;
          race::helper(kit, 0x25D3F4, kHelperSprite, {asWord(static_cast<std::int16_t>(p.chancesWord()) + 0x1C), 0x158, asWord(p.items[at].y), colours[at]});
        }
      } else {   // the title (e = 0) and the items
        race::helper(kit, 0x25D38C, kHelperSprite, {p.items[at].id + 0x15, 0xFE, asWord(p.items[at].y), colours[at]});
      }
    }
  }
}

// The selected name's letters, turning a letter at a time (the first from counter 0x6E, the second from 0x50), and the line under it.
void drawListLetters(Pause& p, int c, std::uint32_t lettersModel) {
  MenuKit& kit = p.kit;
  if (c > 0x6E) animatedLetter(p, c - 0x6E, ((c - 0x6E) / 0x3C) * 2 + 1, 0x25D4CC, 0x25D4F0, 0x25D510, 0x25D560, 0x25D56C, lettersModel, kLetterScaleFirst, kLetterTurnFirst);
  if (c > 0x50) {
    const int v = c - 0x50;
    animatedLetter(p, v, (v / 0x3C) * 2, 0x25D624, 0x25D648, 0x25D668, 0x25D6B4, 0x25D6C0, lettersModel, kLetterScaleSecond, kLetterTurnSecond);
    const int y = p.cur() * p.spacing + 0xBE;
    const std::uint32_t colour = kit.colour(0x25D6D8, 0xF3);
    race::helper(kit, 0x25D6F4, kHelperLine, {0xE6, asWord(y), 0x19A, asWord(y), asWord(v), colour});
  }
}

// The cursor: a ring that opens in the first 60 ticks, then settles at the selected row; three dots turn on it.
void drawListCursor(Pause& p, int c) {
  MenuKit& kit = p.kit;
  const float ringRate = kit.exeReal(kConstantRing);
  if (c < 0x3D) {
    const float angle = wrapAngle(static_cast<float>(c * -6 + 0xB4));
    p.w[kPointerX] = asWord(f2i(core::gameCos(angle * ringRate) * 120.0f) + 0x140);
    p.w[kPointerY] = asWord(0xE0 - f2i(core::gameSin(wrapAngle(static_cast<float>(c * -6 + 0xB4)) * ringRate) * 120.0f));
  } else {
    p.w[kPointerX] += p.w[kPointerX] < 0xF4 ? 1u : 0u;
    const int target = p.cur() * p.spacing + 0xB0;
    const int y = asInt(p.w[kPointerY]);
    if (y < target) p.w[kPointerY] = asWord(y + 2);
    else if (target < y) p.w[kPointerY] = asWord(y - 2);
  }
  const float dotRate = kit.exeReal(kConstantDots);
  const int x = asInt(p.w[kPointerX]), y = asInt(p.w[kPointerY]);
  race::helper(kit, 0x25D7F8, kHelperSprite, {0x20, asWord(x - 8), asWord(y - 8), kit.colour(0x25D7DC, 0xEB)});
  const float angle = static_cast<float>(c * -6 + 0xB4);
  {
    const int dx = f2i(core::gameCos(wrapAngle(angle) * dotRate) * 16.0f);
    const int dy = f2i(core::gameSin(wrapAngle(angle) * dotRate) * 8.0f);
    const int px = x + dx, py = y + dy;
    race::helper(kit, 0x25D880, kHelperSprite, {0x21, asWord(px - 4), asWord(py - 4), kit.colour(0x25D86C, 0xEB)});
    const int mx = x - dx, my = y - dy;
    race::helper(kit, 0x25D900, kHelperSprite, {0x21, asWord(mx - 4), asWord(my - 4), kit.colour(0x25D8EC, 0xEB)});
  }
}

// The list's frame lines and panel once the ring has opened, and the dimming fill.
void drawListFooter(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (c > 0x3C) {
    const std::uint32_t a = kit.colour(0x25D918, 0xE3), b = kit.colour(0x25D924, 0xE3);
    gradientLine(kit, 0x25D948, 0x104, 0x90, 0x17C, 0x90, a, b, 0xFFFFFF);
    const std::uint32_t a2 = kit.colour(0x25D950, 0xE3), b2 = kit.colour(0x25D95C, 0xE3);
    gradientLine(kit, 0x25D980, 0x104, 0x128, 0x17C, 0x128, a2, b2, 0xFFFFFF);
    race::helper(kit, 0x25D9BC, kHelperPanel, {0, c - 0x3C < 0x21 ? asWord((c - 0x3C) * 0x2000000 + 0x404040) : 0x40404040u}, {1.0f});
  }
  race::helper(kit, 0x25D9C4, kHelperLayer, {4});
  const int dim = f2i(kit.gauge(0x25D9EC, c, 0x3C, 0x40));
  kit.fill(0x25DA0C, kStackRect, 0, 0, 0x280, 0x1C0, asWord(dim << 24), 0xFFFFFF, 1);
}

// The input: after 100 ticks, up and down move the cursor (and wrap), a decision acts on the item.
void stepListInput(Pause& p, int c) {
  MenuKit& kit = p.kit;
  if (c > 100 && p.timer() == 0) {
    const std::uint16_t repeat = p.pad().repeat;
    if ((repeat & kPadUp) != 0) {
      p.cursor() = p.cursor() == 0 ? asWord(p.lastItem) : p.cursor() - 1;
      kit.sound(0x25DA80, SoundFn::Cue, {0, 0xFFFF, 3});
      p.counter() = kInputDelay;
    }
    if ((repeat & kPadDown) != 0) {
      p.cursor() = p.cur() == p.lastItem ? 0 : p.cursor() + 1;
      kit.sound(0x25DAD4, SoundFn::Cue, {0, 0xFFFF, 3});
      p.counter() = kInputDelay;
    }
    const std::uint32_t touch = (kit.state().outside[kOutsideTouch] >> (16 * p.port)) & 0xFFFFu;
    const std::uint32_t id = p.items[static_cast<std::size_t>(p.cur()) + 1].id;
    if ((p.pad().decision != 0 && p.state() == kStateList) || (touch == 1 && id == 1)) {
      switch (id) {
        case 1:
          p.result = 0;
          kit.sound(0x25DBA4, SoundFn::Cue, {1, 0xFFFF, 3});
          p.state() = kStateOpening;
          break;
        case 2:
          kit.sound(0x25DBBC, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateSound;
          kit.word(blockIndex(0x1E30864)) = 0;
          kit.word(word::kSelH) = p.w[kMusicChoice] == 0xFFFFFFFFu ? 0u : asWord(trackId(kit, 0x25DBF0, asInt(p.w[kMusicChoice]) + 6) + 1);
          break;
        case 3:
        case 5:
          kit.sound(0x25DC14, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateRetireFade;
          p.timer() = asWord(p.count() * 4 - 0xB4);   // the counter as the moves of this tick left it
          p.counter() = 0;
          if (p.is(RaceMode::GrandPrix)) p.decrementChances();
          break;
        case 4:
          kit.sound(0x25DC60, SoundFn::Cue, {2, 0xFFFF, 3});
          p.state() = kStateClosing;
          break;
        default: break;
      }
    }
  }
}

}  // namespace

// 0x25CCC0, state 1 (and 0x14 after its fade): the item list.
void stateList(Pause& p, std::uint32_t lettersModel) {
  const int c = p.count();
  drawListHeader(p, c);
  drawListRows(p, c);
  drawListLetters(p, c, lettersModel);
  drawListCursor(p, c);
  drawListFooter(p, c);
  stepListInput(p, c);
  p.counter() += 1;
}

}  // namespace kamata::ui::menu::pause_game

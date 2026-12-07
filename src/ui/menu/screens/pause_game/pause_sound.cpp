// The pause's sound page, state 10.
#include "ui/menu/screens/pause_game/pause_game_parts.h"

namespace kamata::ui::menu::pause_game {

namespace {

// 0x25B2F8's own drawing: the text's glyphs scroll from x, a glyph is drawn (its colour fetched, 0xE8) when it is not entirely left of the clip (x 0x7C) and the pen is not beyond the right edge (0x204).
void scrollGlyphs(MenuKit& kit, std::uint32_t text, int x) {
  for (std::uint32_t at = text;; ++at) {
    const std::uint32_t c = kit.exeByte(at);
    if (c == 0) break;
    int glyph;
    if (c == 0x20) {
      glyph = 0;
    } else {
      glyph = static_cast<int>(c) - 0x2F;
      if (static_cast<std::uint8_t>(c - 0x30) > 9) {
        glyph = static_cast<int>(c) - 0x36;
        if (static_cast<std::uint8_t>(c - 0x41) > 0x19) {
          if (c == 0x2E) glyph = 0x3F;
          else if (c == 0x2C) glyph = 0x40;
          else if (c == 0x5B) glyph = 0x41;
          else if (c == 0x5D) glyph = 0x42;
          else glyph = static_cast<int>(c) - 0x3C;
        }
      }
    }
    const int advance = asInt(kit.exeWord(kGlyphAdvances + static_cast<std::uint32_t>(glyph) * 4));
    const bool left = x + advance < 0x7C;
    if (0x204 < x) break;
    if (!left) kit.colour(0x25B488, 0xE8);
    x = x + 3 + advance;
    if (0x204 < x) break;
  }
}

// The record's sound bytes (0x1E2F3F8 and after): the output mode and the three volumes in the game's order of rows (BGM, SE, VOICE).
std::uint8_t& volumeByte(career::Record& record, int row) { return row == 0 ? record.volume_2 : row == 1 ? record.volume_0 : record.volume_1; }

// A line of text centred at x = 0x140, as the game draws a formatted line: width, colour, text.
void centredLine(Pause& p, std::uint32_t text, int font, int y, Site widthSite, Site colourSite, Site textSite, std::uint32_t colourId) {
  const int width = p.kit.textWidth(widthSite, font, text);
  const std::uint32_t colour = p.kit.colour(colourSite, static_cast<int>(colourId));
  p.kit.text(textSite, font, 0x140 - width / 2, y, text, colour);
}

// The sound page's frame: four nested rectangles.
void drawSoundFrame(MenuKit& kit, bool editing, std::uint32_t frameColour) {
  const int bottom = (editing ? 0x70 : 0x55) + 0xA0;
  int top = 0xA0, low = bottom;
  for (int i = 0; i < 3; ++i) {
    gradientLine(kit, 0x25BC38, 0x78, top, 0x208, top, frameColour, frameColour, 0xFFFFFF);
    gradientLine(kit, 0x25BC5C, 0x78, low, 0x208, low, frameColour, frameColour, 0xFFFFFF);
    low -= 1;
    gradientLine(kit, 0x25BC84, i + 0x78, 0xA0, i + 0x78, bottom, frameColour, frameColour, 0xFFFFFF);
    gradientLine(kit, 0x25BCAC, 0x208 - i, 0xA0, 0x208 - i, bottom, frameColour, frameColour, 0xFFFFFF);
    top = i + 0xA1;
  }
}

// The track list's upper half: its lines, the selected track's title, the two texts and the buttons. Gives the page's second colour (the game's uVar3).
std::uint32_t drawTrackPageTop(Pause& p, std::uint32_t frameColour) {
  MenuKit& kit = p.kit;
  const std::uint32_t selH = kit.word(word::kSelH);
  gradientLine(kit, 0x25BCE4, 0x78, 0xB2, 0x208, 0xB2, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD0C, 0x78, 0xCF, 0x208, 0xCF, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD30, 0xC4, 0xDE, 0x208, 0xDE, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD54, 0xC4, 0xCF, 0xC4, 0xF5, frameColour, frameColour, 0xFFFFFF);
  gradientLine(kit, 0x25BD78, 0xC5, 0xCF, 0xC5, 0xF5, frameColour, frameColour, 0xFFFFFF);
  const std::uint32_t colourB = kit.colour(0x25BD80, 0xEB);
  if (asInt(selH) > 1) {
    const std::uint32_t title = trackText(kit, 0x25BDA8, kHelperTrackTitle, kTrackTitleBase, asInt(selH) - 1);
    const std::uint32_t text = u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(title))});
    if (selH == 3) {
      const int width = kit.textWidth(0x25BDD4, 0x11, text);
      kit.text(0x25BDFC, 0x11, -width / 2 + 0x168, 0xE3, text, colourB);
    } else {
      const int width = kit.textWidth(0x25BE0C, 0x12, text);
      kit.text(0x25BE34, 0x12, -width / 2 + 0x168, 0xE3, text, colourB);
    }
  }
  {
    const std::uint32_t t1 = u1b::bufferText(kit.context().frame, kTextSelectTrack);
    const int w1 = kit.textWidth(0x25BE58, 0x11, t1);
    kit.text(0x25BE7C, 0x11, 0x140 - w1 / 2, 0x160, t1, colourB);
    const std::uint32_t t2 = u1b::bufferText(kit.context().frame, kTextSoundConfig);
    const int w2 = kit.textWidth(0x25BE98, 0x11, t2);
    kit.text(0x25BEBC, 0x11, 0x140 - w2 / 2, 0x174, t2, colourB);
  }
  if (p.pad().mode == 5) {
    kit.text(0x25BF0C, 0x11, 0x159, 0x174, exeText(kTextButton), colourB);
    race::helper(kit, 0x25BF14, kHelperLayer, {3});
  } else {
    race::helper(kit, 0x25BF24, kHelperLayer, {3});
    race::helper(kit, 0x25BF38, kHelperSprite, {0x11, 0x159, 0x172, colourB});
  }
  race::helper(kit, 0x25BF4C, kHelperSprite, {0xC, 200, 0x15E, colourB});
  race::helper(kit, 0x25BF68, kHelperSprite, {0xD, 0x1AC, 0x15E, colourB});
  race::helper(kit, 0x25BF78, kHelperPanel, {6, colourB}, {1.0f});
  race::helper(kit, 0x25BF88, kHelperPanel, {7, colourB}, {1.0f});
  race::helper(kit, 0x25BF98, kHelperPanel, {5, colourB}, {1.0f});
  return colourB;
}

// The track list's lower half: the line under the title (BGM MUTE, RANDOM PLAY or the artist of the selected track, scrolling) and the cursor.
void drawTrackPageScroll(Pause& p, std::uint32_t colourB) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& scrollCount = kit.word(blockIndex(0x1E30864));
  career::Record& record = kit.record();
  std::uint32_t lineAddress = 0;
  if (asInt(selH) < 2) {
    lineAddress = selH == 0 ? kTextBgmMute : kTextRandomPlay;
  } else {
    lineAddress = trackText(kit, 0x25BFBC, kHelperTrackArtist, kTrackArtistBase, asInt(selH) - 1);
  }
  const std::uint32_t line = asInt(selH) < 2 ? u1b::bufferText(kit.context().frame, lineAddress) : u1b::bufferText(kit.context().frame, kFormatString, {u1b::FormatArg::text(exeText(lineAddress))});
  const int length = exeLength(kit, lineAddress);
  std::uint32_t& scroll = p.w[kScroll];
  const auto restart = [&]() {
    scroll = asWord(length * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
  };
  if (scrollCount == 0) restart();
  scrollCount += 1;
  if ((scrollCount & 3) == 0 && 0x3C < scrollCount) scroll = asWord(asInt(scroll) - 3);
  if (asInt(scroll) < length * -0x13 + 0x8C) scroll = 0x230;
  race::helper(kit, 0x25C0B8, kHelperScroll, {0x1E2F550, scroll}).extra[0] = line;   // the buffer's string, for the builder (K8 R6)
  scrollGlyphs(kit, lineAddress, asInt(scroll));
  if (asInt(selH) > 1) {
    race::helper(kit, 0x25C0D0, kHelperDigits, {asWord(asInt(selH) - 1)});
    kit.colour(0x25B660, 0xEB);
    kit.colour(0x25B660, 0xEB);
  }
  // The cursor: Up goes to RANDOM PLAY, Down to BGM MUTE, Left and Right through the tracks.
  const std::uint16_t pressed = p.pad().pressed;
  if ((pressed & 0x1000) != 0 && selH != 1) {
    kit.sound(0x25C110, SoundFn::Cue, {0, 0xFFFF, 3});
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    selH = 1;
    scrollCount = 0;
  } else if ((pressed & 0x4000) != 0 && selH != 0) {
    kit.sound(0x25C188, SoundFn::Cue, {0, 0xFFFF, 3});
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    selH = 0;
    scrollCount = 0;
  } else if (kit.listNav(0x25C1E0, asInt(record.list_unlock_level) + 2, 1, p.port, 0)) {
    scroll = asWord(exeLength(kit, lineAddress) * -10 + 0x14A);
    if (asInt(scroll) < 0x8C) scroll = 0x8C;
    scrollCount = 0;
  }
  race::helper(kit, 0x25C238, kHelperPanel, {2, colourB}, {1.0f});
  race::helper(kit, 0x25C240, kHelperLayer, {2});
}

// The volume rows (the editing page): the descriptions, the labels, the bars and the knobs.
void drawVolumePage(Pause& p, std::uint32_t frameColour) {
  MenuKit& kit = p.kit;
  career::Record& record = kit.record();
  const std::uint32_t row = kit.word(word::kSelV);
  const std::uint32_t mode = record.sound_output_mode;
  const auto line = [&](std::uint32_t format, int y, Site fmtWidth, Site fmtColour, Site fmtText) {
    centredLine(p, u1b::bufferText(kit.context().frame, format), 0x11, y, fmtWidth, fmtColour, fmtText, 0xEB);
  };
  if (row == 3) {
    line(kSoundDescriptions + mode * 0x50 + 0xF0, 0x160, 0x25C35C, 0x25C374, 0x25C38C);
    line(kSoundDescriptions + mode * 0x50 + 0x118, 0x174, 0x25C3B0, 0x25C3C8, 0x25C3E0);
  } else {
    line(kSoundDescriptions + row * 0x50, 0x160, 0x25C410, 0x25C428, 0x25C440);
    line(kSoundDescriptions + row * 0x50 + 0x28, 0x174, 0x25C464, 0x25C47C, 0x25C494);
  }
  const auto label = [&](Site colourSite, std::uint32_t colourId, Site textSite, int x, int y, std::uint32_t address) {
    kit.text(textSite, 0x12, x, y, exeText(address), kit.colour(colourSite, static_cast<int>(colourId)));
  };
  label(0x25C4B8, row == 0 ? 0xE8 : 0xEB, 0x25C4E4, 0xA0, 0xAC, kLabelBgm);
  label(0x25C504, row == 1 ? 0xE8 : 0xEB, 0x25C520, 0xA0, 0xBE, kLabelSe);
  label(0x25C534, row == 2 ? 0xE8 : 0xEB, 0x25C54C, 0xA0, 0xD0, kLabelVoice);
  kit.text(0x25C568, 0x12, 0x1D0, 0xE2, exeText(kLabelMax), frameColour);
  label(0x25C57C, row == 3 ? 0xE8 : 0xEB, 0x25C594, 0xA0, 0xF6, kLabelOutput);
  label(0x25C5A4, mode == 0 ? 0xEB : 0xE7, 0x25C5BC, 0x110, 0xF6, kLabelStereo);
  label(0x25C5D0, mode == 1 ? 0xEB : 0xE7, 0x25C5E8, 0x176, 0xF6, kLabelMono);
  race::helper(kit, 0x25C5F0, kHelperLayer, {3});
  int y = 0xAC;
  for (int i = 0; i < 3; ++i) {
    const std::uint32_t bar = kit.colour(0x25C61C, static_cast<int>(row == static_cast<std::uint32_t>(i) ? 0xE0 : 0xE3));
    race::helper(kit, 0x25C634, kHelperBars, {asWord(volumeByte(record, i) + 1), asWord(i), bar, 0xF0, 0xAC});
    const std::uint32_t knob = kit.colour(0x25C658, static_cast<int>(row == static_cast<std::uint32_t>(i) ? 0xEB : 0xE7));
    race::helper(kit, 0x25C66C, kHelperSprite, {0x12, 0x88, asWord(y), knob});
    y += 0x12;
  }
  race::helper(kit, 0x25C68C, kHelperSprite, {0x13, 0xF0, 0xE2, frameColour});
  const std::uint32_t a = kit.colour(0x25C694, 0xEB), b = kit.colour(0x25C6A0, 0xEB);
  gradientLine(kit, 0x25C6C4, 0xFC, 0xE8, 0x1B8, 0xE8, a, b, 0xFFFFFF);
  race::helper(kit, 0x25C6D8, kHelperSprite, {0x14, 0x1B8, 0xE4, frameColour});
  race::helper(kit, 0x25C6E0, kHelperLayer, {2});
}

// 0x25BB38(editing): the sound page. Its frame (four nested rectangles), then the track list (editing = 0) or the volume rows (editing = 1), then its tail packet.
void drawSoundPage(Pause& p) {
  MenuKit& kit = p.kit;
  const bool editing = p.w[kEditing] != 0;
  const std::uint32_t frameColour = kit.colour(0x25BBF4, 0xE3);
  drawSoundFrame(kit, editing, frameColour);
  if (!editing) {
    drawTrackPageScroll(p, drawTrackPageTop(p, frameColour));
  } else {
    drawVolumePage(p, frameColour);
  }
  const std::uint32_t panelColour = kit.colour(0x25C718, 0xE9);   // the tail packet's colour (its quads are written inline)
  kit.directPacket(0x25C718, 0x8004, {});
  // The panel that packet draws (a strip from (121, 163) to (520, 245), or to 272 while editing), for the builder (K8 R6): the trace holds no value of it.
  runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::RaceStrip), 0x25C718, {0x79, 0xA3, 0x208, editing ? 0x110u : 0xF5u, panelColour});
}

}  // namespace

namespace {

// Browsing the tracks: the press that opens the volumes' editing (a page of its own: editing = 1). True when it opened.
bool soundOpenEditing(Pause& p) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& selV = kit.word(word::kSelV);
  career::Record& record = kit.record();
  const std::uint16_t pressed = p.pad().pressed;
  const bool enter = p.pad().mode != 5 ? (pressed & 0x80) != 0 : (pressed & 0x10) != 0;
  if (!enter) return false;
  kit.sound(0x25F3FC, SoundFn::Cue, {0xB, 0xFFFF, 3});
  p.w[kEditing] = 1;
  kit.word(word::kReturnFlag) = selH;
  selV = 0;
  p.w[kSavedBytes] = static_cast<std::uint32_t>(record.volume_2) | (static_cast<std::uint32_t>(record.volume_0) << 8) | (static_cast<std::uint32_t>(record.volume_1) << 16) | (static_cast<std::uint32_t>(record.sound_output_mode) << 24);
  return true;
}

// Browsing the tracks: the cancel leaves the page, a decision takes the chosen track (none, a random one among those unlocked, or the row's) back to the list.
void soundBrowse(Pause& p) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& scrollCount = kit.word(blockIndex(0x1E30864));
  career::Record& record = kit.record();
  if (kit.listCancel(0x25F478, p.port) == 0) {
    if (kit.listConfirm(0x25F490, p.port) != 0) {
      p.state() = kStateList;
      if (selH == 0) {
        p.w[kMusicChoice] = 0xFFFFFFFFu;
      } else {
        std::int32_t index;
        if (selH == 1) {
          const std::uint32_t draw = kit::ext::runner::gameRandom(kit, 0x25F4CC);
          race::helper(kit, 0x25F4CC, kHelperRandom, {});
          index = trackIndex(kit, 0x25F4EC, asInt((draw % std::max<std::uint32_t>(record.list_unlock_level, 1)) + 1));
        } else {
          index = trackIndex(kit, 0x25F4FC, asInt(selH) - 1);
        }
        p.w[kMusicChoice] = asWord(index - 6);
      }
      scrollCount = 0;
    }
  } else {
    p.state() = kStateList;
  }
}

// Editing the volumes: the rows' levels and the output, the cancel that gives the page's values back and the decision that sets the library's levels.
void soundEdit(Pause& p) {
  MenuKit& kit = p.kit;
  std::uint32_t& selH = kit.word(word::kSelH);
  std::uint32_t& selV = kit.word(word::kSelV);
  std::uint32_t& scrollCount = kit.word(blockIndex(0x1E30864));
  career::Record& record = kit.record();
  kit.listNav(0x25F538, 4, 0, p.port, 0);
  if (selV < 3) {
    std::uint8_t& volume = volumeByte(record, static_cast<int>(selV));
    selH = volume;
    if (kit.listNav(0x25F580, 0xF, 3, p.port, 10)) volume = static_cast<std::uint8_t>(selH);
  } else {
    selH = record.sound_output_mode;
    if (kit.listNav(0x25F5C4, 2, 1, p.port, 10)) record.sound_output_mode = static_cast<std::uint8_t>(selH);
  }
  if (kit.listCancel(0x25F5E0, p.port) != 0) {
    const std::uint32_t saved = p.w[kSavedBytes];
    record.volume_2 = static_cast<std::uint8_t>(saved);
    record.volume_0 = static_cast<std::uint8_t>(saved >> 8);
    record.volume_1 = static_cast<std::uint8_t>(saved >> 16);
    record.sound_output_mode = static_cast<std::uint8_t>(saved >> 24);
    selH = kit.word(word::kReturnFlag);
    scrollCount = 0;
    p.w[kEditing] = 0;
  }
  if (kit.listConfirm(0x25F644, p.port) != 0) {
    race::helper(kit, 0x25F660, kHelperVolume, {0, asWord(record.volume_0 + 1)});
    race::helper(kit, 0x25F674, kHelperVolume, {1, asWord(record.volume_1 + 1)});
    race::helper(kit, 0x25F688, kHelperVolume, {2, asWord(record.volume_2 + 1)});
    race::helper(kit, 0x25F698, kHelperOutput, {asWord(1 - record.sound_output_mode)});
    p.w[kEditing] = 0;
    scrollCount = 0;
    selH = kit.word(word::kReturnFlag);
  }
}

}  // namespace

// 0x25CCC0, state 10: the sound page. Browsing the tracks (editing = 0) or editing the volumes (editing = 1).
void stateSound(Pause& p) {
  MenuKit& kit = p.kit;
  bool edit = p.w[kEditing] != 0;
  if (!edit) edit = soundOpenEditing(p);
  if (!edit) {
    soundBrowse(p);
  } else {
    soundEdit(p);
  }
  drawSoundPage(p);
  race::helper(kit, 0x25F6CC, kHelperRing, {0xFFFFFE0Cu, 0x74, 4});
  kit.colour(0x260040, 0xEB);
  race::helper(kit, 0x25F6E0, kHelperPanel, {0, 0x60400000}, {1.0f});
  race::helper(kit, 0x25F6F8, kHelperAlpha, {0, 1, 0, 1, 0});
  kit.fill(0x25F74C, kStackRect, 0, 0, 0x280, 0x1C0, 0x40000000, 0xFFFFFF, 1);
}

}  // namespace kamata::ui::menu::pause_game

#include "ui/menu/screens/select_class_round/select_class_round_parts.h"

#include <cstring>

namespace kamata::ui::menu::class_round {

// ---- 0x262558, cases 4 and 5: the course list that rolls past and the pick ----

namespace {

void courseRollInput(MenuKit& kit, ClassRound& s, int classId) {
  std::uint32_t& flag = kit.word(word::kFlag);
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  const bool decided = kit.pads().pad[0].decision != 0;
  hintSet(kit, classId == 4 ? kHintWaitFourth : kHintWait, classId == 4 ? 0xC : 0x12);
  if (asInt(timer20) < 1) {
    if (decided) {
      if (timer20 == 0) kit.sound(kCueWait, SoundFn::Cue, {0xB, 0xFFFF, 3});
      flag = 5;
      ++timer20;
    }
  } else {
    flag = 5;
    ++timer20;
  }
  if (timer20 == 0 && kit.listCancel(kCancelC, 0) != 0) {
    counter = 0xA0;
    flag = 2;
    s.pending = 0xFFFFFFFFu;
  }
  ++counter;
}

// The class's name rolling in over the letters, and the fade that follows the decision.
void courseRollIntro(MenuKit& kit, int classId) {
  const int difficulty = kit.record().difficulty;
  const int t20 = asInt(kit.word(word::kTimer20));
  const float rollX = kit.gauge(kWaitGauge, t20, 0x3C, 200);
  letters(kit, kWaitGauge, 3, rollX + 120.0f, 192.0f, runner::tableReal(kit, 0x3334E0));
  const std::uint32_t nameRef = pointedText(kit, kFmtPlain, kCaptionBasis + asWord(difficulty * 5 + classId) * 4);
  const int nameWidth = kit.textWidth(kWaitWidth, 2, nameRef);
  const int shift = toInt(kit.gauge(kWaitEase, t20, 0x3C, 200));
  runner::textFaded(kit, kWaitText, 2, (shift + 0x78) - nameWidth / 2, 0xB8, 0xFB, 0, nameRef);
  if (t20 > 0) {
    const int fade = toInt(kit.gauge(kWaitFadeGauge, t20, 0x3C, 0x7F));
    kit::ext::race::helper(kit, kWaitFadePacket, kPacketFill, {asWord(fade) << 24, 1});
  }
}

// The four slots of the list of courses, each with its fade and its digits, rolling past until counter 500.
void courseSlots(MenuKit& kit, int c, int classId) {
  int stageShift = 0;
  for (int i = 0; i < 4; ++i, stageShift += 0x18) {
    if (classId == 4 && i >= 1) continue;
    kit.colourSave(kSlotSave, 0, 0xF3);
    float lift = 0.0f;
    if (i < 1) {
      if (c == 0x208) kit.sound(kCueSlot, SoundFn::Cue, {9, 0xFFFF, 3});
    } else {
      kit.colourFade(kSlotFadeA, 0xF3, toInt(kit.gauge(kSlotGaugeA, c - 0x1E0, 0x28, 0x7F)));
      lift = kit.gauge(kSlotGaugeB, c - 0x1E0, 0x28, i * -0x28);
    }
    letters(kit, kSlotSave, 4, 230.0f, static_cast<float>(i) * 52.0f + 110.0f + lift, runner::tableReal(kit, 0x3334E4));
    kit.colourRestore(kSlotRestoreA, 0, 0xF3);
    kit.colourSave(kSlotSaveB, 0, 0xFB);
    int y = 0;
    if (classId == 4 || c < 500) {
      if (c < 0x1CC || i == 0) {
        const float f = kit.gauge(kSlotGaugeD, c - 400, 0x1E, 0x7F);
        kit.colourFade(kSlotFadeD, 0xFB, toInt(127.0f - f));
      } else {
        const float f = kit.gauge(kSlotGaugeE, c - ((3 - i) * 5 + 0x1CC), 0x1E, 0x7F);
        kit.colourFade(kSlotFadeE, 0xFB, toInt(f));
      }
      y = i * 0x34;
    } else {
      int phase = ((4 - i) * 500 + c + 0x460) % 2000;
      bool drawn = true;
      if (phase < 0x605) {
        if (phase > 0x4F) {
          kit.colourFade(kSlotFadeFull, 0xFB, 0x7F);
          drawn = false;
        } else {
          phase = 0x50 - phase;
        }
      } else {
        phase -= 0x604;
      }
      if (drawn) {
        const float f = kit.gauge(kSlotGaugeC, phase, 0x50, 0x7F);
        kit.colourFade(kSlotFadeC, 0xFB, toInt(127.0f - f));
      }
    }
    // The five digits of the slot and the last, each a sprite of the game's table whose frame the game shifts in place.
    std::uint32_t x = 0;
    for (int k = 0; k < 5; ++k) {
      const std::uint32_t colour = kit.colour(kDigitColour, 0xFB);
      kit.sprite(kDigit, 0x1E, asInt(x + 0xFA), y + 0x60, 0xFFFFFF, 1, colour);
      kit.context().frame.calls.back().extra[0] = asWord(0x18 * k);
      x += kStageWidth[k];
    }
    const std::uint32_t colour = kit.colour(kLastDigitColour, 0xFB);
    kit.sprite(kLastDigit, 0x1E, asInt(x + 0xFA), y + 0x60, 0xFFFFFF, 1, colour);
    kit.context().frame.calls.back().extra[0] = asWord(0x18 * 5 + stageShift);
    kit.colourRestore(kSlotRestoreB, 0, 0xFB);
  }
}

// The class's name, its level and a line, once the list has stopped (counter 0x208 on).
void courseClassText(MenuKit& kit, int c, int classId) {
  if (c > 0x207) {
    // The class's name, its level and a line, fading in once the list has stopped. The names are labels the game builds on its stack, nine bytes apart: STANDARD, EXTRA (four times), MAXIMUM.
    // (They are a second table of six on this branch's stack, nine bytes apart, copied from the executable's text at 0x32C318: the inline reader reads the function's first table only.)
    const std::uint32_t label = exeText(0x32C318 + asWord(classId) * 9);
    const std::uint32_t refs[3] = {u1b::bufferText(kit.context().frame, kFmtClassName, {Arg::text(label)}),
                                   pointedText(kit, kFmtClassLevel, kCaptionNormal + asWord(classId) * 4), exeText(kFmtClassLine)};
    const int rows[3] = {0xCA, 0xDE, 0xF2};
    for (int k = 0; k < 3; ++k) {
      const float f = kit.gauge(kClassGauge[k], c - 0x208, 0x50, 0x7F);
      runner::textFaded(kit, kClassText[k], 0xB, 0xFA, rows[k], 0xFB, toInt(127.0f - f), refs[k]);
    }
  }
}

// The pick's information for each slot, once the list has stopped (counter 500 on): the course's picture fades, its length, the laps and the variants.
void coursePicks(MenuKit& kit, int c, int classId, int classRow) {
  const std::uint32_t& flag = kit.word(word::kFlag);
  for (int i = 0; i < 4; ++i) {
    if (c <= 499) continue;
    int phase;
    if (classId == 4) {
      if (i > 0) continue;
      phase = c + 0x460 < 0x6A5 ? 0 : 0x6A4;
    } else {
      phase = ((4 - i) * 500 + c + 0x460) % 2000;
    }
    const std::uint32_t remainder = asWord(phase % 500);
    if (remainder == 0x46 && i == 0 && flag == 4) kit.sound(kCuePick, SoundFn::Cue, {9, 0xFFFF, 3});
    int level = 0;
    bool measured = false;
    int source = 0;
    if (c < 0x244 || classId == 4) {
      if (i == 0) {
        source = phase - 0x604;
        measured = true;
      }
    } else if (phase < 0x605) {
      if (phase <= 0x4F) {
        source = 0x50 - phase;
        measured = true;
      }
    } else {
      source = phase - 0x604;
      measured = true;
    }
    if (measured) level = toInt(kit.gauge(kNameGauge, source, 0x50, 0x7F));
    kit.colourSave(kNameSave, 0, 0x51);
    kit.colourFade(kNameFade, 0x51, (0x7F - level) * 0x1000000 >> 24);
    const std::uint32_t row = asWord(classRow) * 0x10 + asWord(i) * 4;
    const std::uint32_t course = runner::tableWord(kit, kCourseByRound + row);
    const std::uint32_t plateAlpha = asWord(toInt(kit.gauge(kNameEase, level, 0x40, 0x40)));
    const std::uint32_t plateColour = kit.colour(kNameColour, 0x51);
    // `0x24C208(0x1F, 0xFA, 0x88, 0, course, height, colour)`: the course's name plate (sprite 0x1F's cell moved down by the course), opening with the eased height.
    kit.directPacket(kNamePacket, view::sprite_cell_packet::kKind, {kCoursePlateSprite, view::sprite_cell_packet::place(0xFA, 0x88), view::sprite_cell_packet::cell(0, course, plateAlpha), plateColour});
    kit.colourRestore(kNameRestore, 0, 0x51);
    const int length = runner::tableHalf(kit, kLengthTable + course * 0x24);   // (the decompile ORs the draw's phase into the address; the walk's texts show it does not take part)
    const std::uint32_t shade = 0x808080u + (asWord(level) << 24);
    kit.text(kInfoText[0], 6, 0xFA, 0x90, u1b::bufferText(kit.context().frame, kFmtLength, {Arg::number(length / 1000), Arg::number(length % 1000)}), shade);
    kit.text(kInfoText[1], 6, 0xFA, 0xA0, u1b::bufferText(kit.context().frame, kFmtLaps, {Arg::number(asInt(runner::tableWord(kit, kLapsByClass + asWord(classId) * 4)))}), shade);
    kit.text(kInfoText[2], 6, 0xFA, 0xB0, u1b::bufferText(kit.context().frame, kFmtVariant, {Arg::number(asInt(runner::tableWord(kit, kVariantsByClass + asWord(i) * 4 + asWord(classId) * 0x10)))}), shade);
    if (phase > 0x62C) {
      const std::uint32_t selV = kit.word(word::kSelV);
      if (selV == 1) {   // EXTRA: the text of the round's course; on the random rounds also the course and its variant into the first two bytes of the record's event log (`0x1E2F400`, `0x1E2F401`)
        kit.word(word::kTextId) = asWord(asInt(kit.word(word::kTimer18)) * 0xB + i + (classRow == 6 ? 0x14 : 0x10));
        if (classRow == 6) {
          const std::uint32_t course = kit.state().outside[outside_word::kGpOrder + static_cast<std::size_t>(i)];
          career::EventLogEntry& scratch = kit.record().event_log[0];
          scratch.b = static_cast<std::uint8_t>(kit.state().outside[outside_word::kGpVariant + static_cast<std::size_t>(i)]);
          scratch.a = static_cast<std::uint8_t>(classId == 3 ? course + 7 : course);
        }
      } else if (selV == 0) kit.word(word::kTextId) = asWord(i + 9);
      else if (selV == 2) kit.word(word::kTextId) = asWord(i + 0x33);
    }
  }
}

// The oval that opens over 80 ticks from counter 500 and the scan lines.
void courseOval(MenuKit& kit, int c) {
  if (c > 499) {
    const int a = toInt(kit.gauge(kRunGaugeA, c - 500, 0x50, 0xF6));
    const int b = toInt(kit.gauge(kRunGaugeB, c - 500, 0x50, 0xA8));
    const int tintLevel = toInt(kit.gauge(kRunGaugeC, c - 500, 0x50, 0x7F));
    const std::uint32_t rule = asWord(tintLevel) << 24 | 0xB2FFu;
    gradientLine(kit, kRunLine, 0xF0, 0xC2, 0x26C, 0xC2, rule, rule, 0xFFFFFF);
    // `0x25A110(a, b, x, y)`: the black outside an oval of half-axes a and b round (x, y), which opens over 80 ticks: the course roll shows only through it. Recorded as the race helpers record it (its
    // arguments in `ints`), so the builder's oval draws it (it was a bare packet with its arguments in `extra`, which nothing drew: the roll showed at once over the whole screen).
    kit::ext::race::helper(kit, kRunPacket, kPacketGlow, {asWord(a), asWord(b), 0x1A3, 0xCE});
    for (int y = 0; y < 0x1C0; y += 4) {
      const std::uint32_t c0 = kit.colour(kScanColourA, 0x80);
      const std::uint32_t c1 = kit.colour(kScanColourB, 0x80);
      gradientLine(kit, kScanLine, 0, y, 0x280, y, c0, c1, 0xFFFFFF);
    }
  }
}

// The course pictures that show through the oval.
void courseRollPictures(MenuKit& kit, int c, int classId, int classRow) {
  for (int i = 0; i < 4; ++i) {
    if (c <= 499) continue;
    int level;
    if (classId == 4) {
      if (i >= 1) continue;
      int base = 0x6A4;
      if ((4 - i) * 500 + c + 0x460 < 0x6A5) base = 0;
      level = toInt(kit.gauge(kPicGauge, base - 0x604, 0x50, 0x5A));
    } else {
      int phase = ((4 - i) * 500 + c + 0x460) % 2000;
      if (phase < 0x605) {
        if (phase < 0x50) level = toInt(kit.gauge(kPicGauge, 0x50 - phase, 0x50, 0x50));
        else level = 0;
      } else {
        level = toInt(kit.gauge(kPicGauge, phase - 0x604, 0x50, 0x50));
      }
    }
    if (level != 0) {
      const std::uint32_t course = runner::tableWord(kit, kCourseByRound + asWord(i) * 4 + asWord(classRow) * 0x10);
      const std::uint32_t shade = 0x808080u + (asWord(level) << 24);
      // The course's picture and its time of day, each closed by the send of its upload `0x21F980(..., 0x1E30798[n])` (the course file's slots: the course at 7 + n, the time of day at 14 + n), so that
      // each round shows its own course (as `coursePictures` does).
      kit.sprite(kPicSprite, asInt(course + 0x22), 0xE0, 0x46, 0xFFFFFF, 1, shade);
      kit::ext::race::send(kit, kPicSend, kit::ext::race::kSendCourse0 + (course + 7) * 4);
      kit.sprite(kPicSprite2, 0x29, 0, 0, 0xFFFFFF, 1, shade);
      kit::ext::race::send(kit, kPicSend2, kit::ext::race::kSendCourse0 + (course + 14) * 4);
    }
  }
}

}  // namespace

MenuResult courseRoll(MenuKit& kit, ClassRound& s, int classRow) {
  const int classId = recordClass(kit);
  courseRollInput(kit, s, classId);
  courseRollIntro(kit, classId);
  std::uint32_t& counter = kit.word(word::kCounter);
  const int c = asInt(counter);
  courseSlots(kit, c, classId);
  courseClassText(kit, c, classId);
  coursePicks(kit, c, classId, classRow);
  courseOval(kit, c);
  courseRollPictures(kit, c, classId, classRow);
  if ((kit.pads().pad[0].pressed & kPadDown) != 0 && c % 500 < 0x1A5) counter = asWord(c - c % 500 + 0x1A4);
  return MenuResult{};
}

}  // namespace kamata::ui::menu::class_round

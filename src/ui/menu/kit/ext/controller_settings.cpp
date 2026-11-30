// The controller page's settings states (docs/behaviour/menus/controller1_setup.md "The settings states"): the digital pads' saving (state 2) and the analog pads' pages after the type: the variant (4), the steering
// mode (5), the throttle's and the brake's pressure rows (6, 7), the vibration (8) and the saving (9). Each state's handlers are the pair of the table `0x314900`, told apart by the page's handler word. Sites are
// the return addresses of the original's calls (the trace's `ra`).
#include <cstring>

#include "ui/menu/kit/ext/card_menu.h"
#include "ui/menu/kit/ext/controller_page_parts.h"
#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/text_ref.h"

namespace kamata::ui::menu::controller_page::detail {

namespace {

// A handler's answer as `0x2BA538` reads it.
constexpr std::uint32_t kNext = 1, kNextState = 2, kBack = 4, kToLeave = 8;
constexpr std::uint16_t kPadRight = 0x2000, kPadLeft = 0x8000, kPadStart = 0x800, kPadR1 = 8, kPadL1 = 4;

std::uint32_t asWord(std::int32_t v) { return static_cast<std::uint32_t>(v); }
std::int32_t asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

void text(const Context& c, Site site, std::uint32_t id) { kit::ext::card::setTextId(c.kit, site, id); }

// The page's edited set-up (+0x1C of the record) as bytes, and its copy into the live set-up (`0x2BD1C0`, `0x2BE838`: 0x5C bytes).
std::uint8_t* editedBytes(const Page& p) { return &p.recByte(kEdited * 4); }
void keepEdited(const Context& c) { std::memcpy(c.live.data(), editedBytes(c.page), kSetUpBytes); }

// The live set-up's word `at`, 0 beyond the set-up (a pad type outside the game's five).
std::uint32_t liveWord(const SetUp& live, std::size_t at) { return at + 4 <= kSetUpBytes ? live.word(at) : 0; }

// A text of a page's three alternatives (the type chosen): the same text id base plus the type shown, from one of three call sites.
struct TextBases {
  std::array<Site, 3> sites;
  std::array<std::uint32_t, 3> bases;
};
void textOfType(const Context& c, const TextBases& t) {
  const std::uint32_t chosen = c.page.rec(kChosen);
  if (chosen < 3) text(c, t.sites[chosen], c.page.rec(kShown) + t.bases[chosen]);
}

// ---- State 4: the variant of the analog type ----
constexpr TextBases kVariantStatus = {{0x2BD710, 0x2BD72C, 0x2BD748}, {0x22, 0x1A, 0x2A}};
constexpr TextBases kVariantRight = {{0x2BD8B4, 0x2BD8D0, 0x2BD8EC}, {0x22, 0x1A, 0x2A}};
constexpr TextBases kVariantLeft = {{0x2BD954, 0x2BD970, 0x2BD98C}, {0x22, 0x1A, 0x2A}};
constexpr Site kVariantTimer = 0x2BD6D8, kVariantRightCue = 0x2BD8FC, kVariantRightArrow = 0x2BD904, kVariantRightLines = 0x2BD90C, kVariantLeftCue = 0x2BD99C, kVariantLeftArrow = 0x2BD9A4, kVariantLeftLines = 0x2BD9AC;
constexpr Site kVariantDecisionCue = 0x2BD808, kVariantCancelCue = 0x2BD860;

// The digital type's word (`+0x44`) the variant means: the variant's row of the type, past 4 for the third type, else the row mod 6.
std::uint32_t settingOfVariant(std::uint32_t chosen, std::int32_t variant) {
  const std::int32_t row = variant % 8;
  return chosen == 2 ? asWord(row + 4) : asWord(row % 6);
}

std::uint32_t variantOpen(const Context& c) {
  const Page& p = c.page;
  const std::int32_t shown = asInt(p.rec(kAnalogSetting)) % 8;
  p.rec(kShown) = asWord(shown);
  if (p.rec(kChosen) == 2 && shown > 1) p.rec(kShown) = 0;
  p.rec(kFlags) |= kFlagDigital;
  text(c, 0x2BD670, 0x19);
  restart(c.kit, p, 0x2BD678, kTimerEntry);
  restart(c.kit, p, 0x2BD680, kLinesEntry);
  hintSet(c.kit, 0x2BD688, 1);
  return kNext;
}

std::uint32_t variantChoose(const Context& c) {
  const Page& p = c.page;
  const std::int32_t last = p.rec(kChosen) == 2 ? 1 : 7;
  if (status(c.kit, p, kVariantTimer, kTimerEntry) == 2) textOfType(c, kVariantStatus);
  arrows(c.kit, p, 0);
  if (c.pad.decision != 0) {
    const std::int32_t variant = asInt(p.rec(kShown)) + asInt(p.rec(kChosen)) * 8;
    p.rec(kAnalogSetting) = asWord(variant);
    p.rec(kVariant) = asWord(variant);
    p.rec(kDigitalSetting) = settingOfVariant(p.rec(kChosen), variant);
    p.rec(kShown) = asWord(-1);
    p.rec(kFlags) &= ~kFlagDigital;
    cue(c.kit, kVariantDecisionCue, 2);
    return kNextState;
  }
  if (c.pad.cancel != 0) {
    const std::int32_t variant = asInt(p.rec(kShown)) + asInt(p.rec(kChosen)) * 8;
    p.rec(kFlags) &= ~kFlagDigital;
    p.rec(kShown) = asWord(-1);
    p.rec(kVariant) = asWord(variant);
    p.rec(kAnalogSetting) = asWord(variant);
    cue(c.kit, kVariantCancelCue, 1);
    return kBack;
  }
  if ((c.pad.pressed & kPadRight) != 0) {
    const std::int32_t shown = asInt(p.rec(kShown));
    p.rec(kShown) = shown < last ? asWord(shown + 1) : 0;
    textOfType(c, kVariantRight);
    cue(c.kit, kVariantRightCue, 0);
    restart(c.kit, p, kVariantRightArrow, kRightArrowEntry);
    restart(c.kit, p, kVariantRightLines, kLinesEntry);
  } else if ((c.pad.pressed & kPadLeft) != 0) {
    const std::int32_t shown = asInt(p.rec(kShown));
    p.rec(kShown) = shown < 1 ? asWord(last) : asWord(shown - 1);
    textOfType(c, kVariantLeft);
    cue(c.kit, kVariantLeftCue, 0);
    restart(c.kit, p, kVariantLeftArrow, kLeftArrowEntry);
    restart(c.kit, p, kVariantLeftLines, kLinesEntry);
  }
  return 0;
}

// ---- The pages that edit one byte of the live set-up with the arrows or the shoulder buttons (states 5, 6, 7) ----
// Each shows a pad glyph for the value, two captions and the arrows; the value is a byte of the live set-up that the page changes in place, and when it keeps the choice it saves it in the record and puts the live byte
// back from the record's saved word (+0xD4).
struct SettingPage {
  std::size_t liveAt;                   // the byte of the live set-up
  std::size_t keptAt;                   // the byte of the record that keeps the choice (+0x60 to +0x62)
  std::uint32_t zeroText, textBase;     // the text of value 0, and the base of the others
  Site statusSite, zeroSite, valueSite;
  Site colourSite, glyphSite, captionColourA, captionA, captionColourB, captionB;
  std::uint32_t captionAAddress, captionBAddress;
  Site decisionCue;
};

void settingText(const Context& c, const SettingPage& s, Site zeroSite, Site valueSite) {
  const std::uint32_t value = c.live.byte(s.liveAt);
  if (value == 0) text(c, zeroSite, s.zeroText);
  else text(c, valueSite, value + s.textBase);
}

void settingCaptions(const Context& c, const SettingPage& s) {
  c.kit.text(s.captionA, 8, 0x3C, 0x6A, exeText(s.captionAAddress), c.kit.colour(s.captionColourA, 0xFB));
  c.kit.text(s.captionB, 8, 0x208, 0x6A, exeText(s.captionBAddress), c.kit.colour(s.captionColourB, 0xFB));
}

// Right (+1 to 3, then 0) or Left (-1, 0 to 3).
void stepSetting(const Context& c, const SettingPage& s, bool right, Site zeroSite, Site valueSite, Site cueSite, Site arrowSite) {
  std::uint8_t& value = c.live.byte(s.liveAt);
  if (right) value = value < 3 ? static_cast<std::uint8_t>(value + 1) : 0;
  else value = value == 0 ? 3 : static_cast<std::uint8_t>(value - 1);
  settingText(c, s, zeroSite, valueSite);
  cue(c.kit, cueSite, 0);
  restart(c.kit, c.page, arrowSite, right ? kRightArrowEntry : kLeftArrowEntry);
}

// Keeps the choice (the Start button): the live byte into the record, the live byte back from the saved word.
std::uint32_t keepSetting(const Context& c, const SettingPage& s) {
  c.page.recByte(s.keptAt) = c.live.byte(s.liveAt);
  c.live.byte(s.liveAt) = c.page.recByte(kSavedMode * 4);
  cue(c.kit, s.decisionCue, 2);
  return kNextState;
}

// ---- State 5: the steering mode (the live set-up's +0x44) ----
constexpr SettingPage kSteering = {0x44,     0x60,     0x34,     0x30,     0x2BDADC, 0x2BDB14, 0x2BDB24, 0x2BDC68, 0x2BDC7C, 0x2BDC8C, 0x2BDCA4, 0x2BDCB4, 0x2BDCCC, 0x334968, 0x334970, 0x2BDD08};
constexpr Site kSteeringOpenText = 0x2BDA74, kSteeringOpenTimer = 0x2BDA7C, kSteeringOpenHint = 0x2BDA84, kSteeringPresetA = 0x2BDA10, kSteeringPresetB = 0x2BDA24;
constexpr Site kSteeringRightZero = 0x2BDD4C, kSteeringRightValue = 0x2BDD5C, kSteeringRightCue = 0x2BDD6C, kSteeringRightArrow = 0x2BDD74;
constexpr Site kSteeringLeftZero = 0x2BDDAC, kSteeringLeftValue = 0x2BDDBC, kSteeringLeftCue = 0x2BDDCC, kSteeringLeftArrow = 0x2BDDD4;

// The steering page's bar (`0x2BDAA0`'s own drawing): a bar of 8 pixels and the knob, which the steering byte moves to either side.
void steeringBar(const Context& c) {
  constexpr std::uint32_t kBarColour = 0x80614600;
  const std::int32_t steer = c.pad.steer;
  const std::int32_t reach = steer * 0xBB / 0x80;
  if (steer < 0) {
    c.kit.spriteWidth(0x2BDB80, 0xB1, reach + 0x134, 0x6D, 8 - reach, kBarColour);
    c.kit.sprite(0x2BDBA4, 0xB2, 0x13C, 0x6D, 0xFFFFFF, 1, kBarColour);
  } else {
    c.kit.spriteWidth(0x2BDBE4, 0xB1, 0x134, 0x6D, reach + 8, kBarColour);
    c.kit.sprite(0x2BDC08, 0xB2, reach + 0x13C, 0x6D, 0xFFFFFF, 1, kBarColour);
  }
  c.kit.sprite(0x2BDC30, 0xAC, 0x78, 0x6C, 0xFFFFFF, 1, c.kit.colour(0x2BDC10, 0xFB));
  c.kit.sprite(0x2BDC58, 0xAD, 0x1F8, 0x6C, 0xFFFFFF, 1, c.kit.colour(0x2BDC38, 0xFB));
  c.kit.directPacket(0x2BDC60, 0x258350, {0x14, 0, 0, 0});
}

std::uint32_t steeringOpen(const Context& c) {
  const Page& p = c.page;
  p.rec(kSavedMode) = c.live.byte(0x44);
  applyPreset(c.kit, kSteeringPresetA, p.port(), 2, p.rec(kAnalogSetting));
  applyPreset(c.kit, kSteeringPresetB, p.port(), 1, p.rec(kVariant));
  if (asInt(p.rec(kPadType)) != 1 && asInt(p.rec(kAnalogSetting)) / 8 == 1) {
    p.rec(kSavedPreset) = c.live.word(0x30);
    text(c, kSteeringOpenText, 0x30);
    restart(c.kit, p, kSteeringOpenTimer, kTimerEntry);
    hintSet(c.kit, kSteeringOpenHint, 3);
    return kNext;
  }
  return kNextState;
}

std::uint32_t steeringChoose(const Context& c) {
  const Page& p = c.page;
  if (status(c.kit, p, kSteering.statusSite, kTimerEntry) == 2) settingText(c, kSteering, kSteering.zeroSite, kSteering.valueSite);
  steeringBar(c);
  padGlyph(c.kit, kSteering.glyphSite, 0xFA, 300, c.kit.colour(kSteering.colourSite, 0xFB), c.live.byte(kSteering.liveAt));
  settingCaptions(c, kSteering);
  arrows(c.kit, p, 1);
  if ((c.pad.pressed & kPadStart) != 0) return keepSetting(c, kSteering);
  if ((c.pad.pressed & kPadR1) != 0) stepSetting(c, kSteering, true, kSteeringRightZero, kSteeringRightValue, kSteeringRightCue, kSteeringRightArrow);
  else if ((c.pad.pressed & kPadL1) != 0) stepSetting(c, kSteering, false, kSteeringLeftZero, kSteeringLeftValue, kSteeringLeftCue, kSteeringLeftArrow);
  return 0;
}

// ---- States 6 and 7: the pressure rows of the throttle (+0x45) and the brake (+0x46) ----
struct PressurePage {
  SettingPage setting;
  Site openText, openTimer, openHint;
  Site rightZero, rightValue, rightCue, rightArrow, leftZero, leftValue, leftCue, leftArrow;
  std::uint32_t openTextId;
};
constexpr PressurePage kThrottle = {{0x45, 0x61, 0x39, 0x35, 0x2BDEA4, 0x2BDEDC, 0x2BDEEC, 0x2BDF08, 0x2BDF1C, 0x2BDF2C, 0x2BDF44, 0x2BDF54, 0x2BDF6C, 0x334978, 0x334980, 0x2BE070},
                                    0x2BDE48, 0x2BDE50, 0x2BDE58, 0x2BDFB4, 0x2BDFC4, 0x2BDFD4, 0x2BDFDC, 0x2BE014, 0x2BE024, 0x2BE034, 0x2BE03C, 0x35};
constexpr PressurePage kBrake = {{0x46, 0x62, 0x3E, 0x3A, 0x2BE16C, 0x2BE1A4, 0x2BE1B4, 0x2BE1D0, 0x2BE1E4, 0x2BE1F4, 0x2BE20C, 0x2BE21C, 0x2BE234, 0x334978, 0x334980, 0x2BE338},
                                 0x2BE10C, 0x2BE114, 0x2BE11C, 0x2BE27C, 0x2BE28C, 0x2BE29C, 0x2BE2A4, 0x2BE2DC, 0x2BE2EC, 0x2BE2FC, 0x2BE304, 0x3A};

// Whether the pressure pages are shown: not for a pad of type 1, and not for the variants 6 and 7 of the type.
bool pressurePagesShown(const Page& p) {
  if (asInt(p.rec(kPadType)) == 1) return false;
  const std::int32_t variant = asInt(p.rec(kAnalogSetting)) % 8;
  return static_cast<std::uint32_t>(variant - 6) > 1;
}

// The brake's page also keeps the live byte as the page found it (the saved word the pages put back); the throttle's page leaves the word the steering page saved.
std::uint32_t pressureOpen(const Context& c, const PressurePage& pp, bool keepsLiveByte) {
  if (!pressurePagesShown(c.page)) return kNextState;
  if (keepsLiveByte) c.page.rec(kSavedMode) = c.live.byte(pp.setting.liveAt);
  text(c, pp.openText, pp.openTextId);
  restart(c.kit, c.page, pp.openTimer, kTimerEntry);
  hintSet(c.kit, pp.openHint, 4);
  return kNext;
}

std::uint32_t pressureChoose(const Context& c, const PressurePage& pp, int pressure) {
  const Page& p = c.page;
  const SettingPage& s = pp.setting;
  if (status(c.kit, p, s.statusSite, kTimerEntry) == 2) settingText(c, s, s.zeroSite, s.valueSite);
  pressureBar(c.kit, pressure << 1);
  padGlyph(c.kit, s.glyphSite, 0xFA, 300, c.kit.colour(s.colourSite, 0xFB), c.live.byte(s.liveAt));
  settingCaptions(c, s);
  arrows(c.kit, p, 1);
  if ((c.pad.pressed & kPadRight) != 0) stepSetting(c, s, true, pp.rightZero, pp.rightValue, pp.rightCue, pp.rightArrow);
  else if ((c.pad.pressed & kPadLeft) != 0) stepSetting(c, s, false, pp.leftZero, pp.leftValue, pp.leftCue, pp.leftArrow);
  return (c.pad.pressed & kPadStart) != 0 ? keepSetting(c, s) : 0;
}

// ---- State 8: the vibration (the live set-up's word +0x40: 1 off) ----
constexpr Site kVibrationPresetA = 0x2BE37C, kVibrationPresetB = 0x2BE390, kVibrationOpenText = 0x2BE3D4, kVibrationOpenTimer = 0x2BE3DC, kVibrationOpenHint = 0x2BE3E4;
constexpr Site kVibrationTimer = 0x2BE43C, kVibrationText = 0x2BE46C, kVibrationRunning = 0x2BE474;
constexpr Site kVibrationDecisionCue = 0x2BE758, kVibrationCancelCue = 0x2BE77C, kVibrationRightText = 0x2BE7B8, kVibrationRightCue = 0x2BE7C8, kVibrationRightStop = 0x2BE7D0;
constexpr Site kVibrationLeftText = 0x2BE7F8, kVibrationLeftCue = 0x2BE808, kVibrationLeftRestart = 0x2BE810;
constexpr std::uint32_t kPadModeOfPlay = 2, kOnScale = 0x333A84, kOffScale = 0x333A88, kLabel = 0x3302D0, kLetterOn = 0x334988, kLetterOff = 0x334990;
constexpr std::uint32_t kVibrationOn = 0, kVibrationOff = 1;

std::uint32_t vibrationOpen(const Context& c) {
  const Page& p = c.page;
  applyPreset(c.kit, kVibrationPresetA, p.port(), 2, p.rec(kSavedPreset));
  applyPreset(c.kit, kVibrationPresetB, p.port(), 1, p.rec(kSavedPreset));
  if (c.pad.mode == kPadModeOfPlay) return kNextState;
  p.rec(kSavedMode) = c.live.word(0x40);
  text(c, kVibrationOpenText, 0x3F);
  restart(c.kit, p, kVibrationOpenTimer, kTimerEntry);
  hintSet(c.kit, kVibrationOpenHint, 1);
  return kNext;
}

// The choice as the page draws it: the two arrows, the two labels at the sides and the two 3D letters; the setting made is lit (vibration on lights the left side).
void vibrationDraw(const Context& c, bool off) {
  MenuKit& kit = c.kit;
  if (!off) {
    arrow(kit, 0x2BE4D8, 0x13A, 0x136, 0x18, 2, kit.colour(0x2BE4BC, 0xF0));
    arrow(kit, 0x2BE4F8, 0x142, 0x136, 0x18, 3, kit.colour(0x2BE4E0, 0xF6));
    kit.text(0x2BE520, 0, 0x14, 0xBB, exeText(kLabel), kit.colour(0x2BE508, 0xF8));
    kit.text(0x2BE540, 0, 500, 0xBB, exeText(kLabel), kit.colour(0x2BE528, 0xF7));
    letters3d(kit, 0x2BE560, exeText(kLetterOn), 0xB000, 62.0f, 243.0f, kit.exeReal(kOnScale));
    letters3d(kit, 0x2BE580, exeText(kLetterOff), 0xB500, 504.0f, 243.0f, kit.exeReal(kOnScale));
  } else {
    arrow(kit, 0x2BE5B4, 0x13A, 0x136, 0x18, 2, kit.colour(0x2BE598, 0xF6));
    arrow(kit, 0x2BE5D4, 0x142, 0x136, 0x18, 3, kit.colour(0x2BE5BC, 0xF0));
    kit.text(0x2BE5FC, 0, 0x14, 0xBB, exeText(kLabel), kit.colour(0x2BE5E4, 0xF7));
    kit.text(0x2BE61C, 0, 500, 0xBB, exeText(kLabel), kit.colour(0x2BE604, 0xF8));
    letters3d(kit, 0x2BE63C, exeText(kLetterOn), 0xB500, 62.0f, 243.0f, kit.exeReal(kOffScale));
    letters3d(kit, 0x2BE65C, exeText(kLetterOff), 0xB000, 504.0f, 243.0f, kit.exeReal(kOffScale));
  }
  // The page then writes a GS packet inline and kicks it (`0x21FCE8` at 0x2BE72C): not drawn by Kamata.
}

std::uint32_t vibrationChoose(const Context& c) {
  const Page& p = c.page;
  if (status(c.kit, p, kVibrationTimer, kTimerEntry) == 2) text(c, kVibrationText, c.live.word(0x40) + 0x40);
  // The page pulses the pad's small motor (`pad + 0x3A`) while the entry 4 runs: the host has no actuator to hand it to (register).
  (void)status(c.kit, p, kVibrationRunning, kVibrationEntry);
  vibrationDraw(c, c.live.word(0x40) != kVibrationOn);
  if (c.pad.decision != 0) {
    p.rec(kEditedVibration) = c.live.word(0x40);
    c.live.setWord(0x40, p.rec(kSavedMode));
    cue(c.kit, kVibrationDecisionCue, 2);
    return kNextState;
  }
  if (c.pad.cancel != 0) {
    cue(c.kit, kVibrationCancelCue, 1);
    return kBack;
  }
  if ((c.pad.pressed & kPadRight) != 0 && c.live.word(0x40) == kVibrationOn) {
    c.live.setWord(0x40, kVibrationOff);
    text(c, kVibrationRightText, 0x41);
    cue(c.kit, kVibrationRightCue, 0);
    race::Animation a = p.animation(kVibrationEntry);
    race::animationStop(c.kit, kVibrationRightStop, kVibrationEntry, a);
    p.store(kVibrationEntry, a);
  } else if ((c.pad.pressed & kPadLeft) != 0 && c.live.word(0x40) == kVibrationOff) {
    c.live.setWord(0x40, kVibrationOn);
    text(c, kVibrationLeftText, 0x40);
    cue(c.kit, kVibrationLeftCue, 0);
    restart(c.kit, p, kVibrationLeftRestart, kVibrationEntry);
  }
  return 0;
}

// ---- States 2 and 9: the saving ----
constexpr Site kSaveDigitalPreset = 0x2BD2F8, kSaveAnalogBrake = 0x2BE964, kSaveAnalogSteering = 0x2BE980, kSaveAnalogRow = 0x2BE99C;

}  // namespace

std::uint32_t saveDigitalState(const Context& c) {
  keepEdited(c);
  const std::uint32_t type = c.pad.controllerType;
  applyPreset(c.kit, kSaveDigitalPreset, c.page.port(), type, liveWord(c.live, 0x28 + static_cast<std::size_t>(type) * 4));
  keepSetUp(c.kit, c.page.port(), c.live);
  return kToLeave;
}

std::uint32_t variantState(const Context& c) { return c.page.w[kHandler] == 0 ? variantOpen(c) : variantChoose(c); }
std::uint32_t steeringState(const Context& c) { return c.page.w[kHandler] == 0 ? steeringOpen(c) : steeringChoose(c); }
std::uint32_t throttleState(const Context& c) { return c.page.w[kHandler] == 0 ? pressureOpen(c, kThrottle, false) : pressureChoose(c, kThrottle, c.pad.pressureA); }
std::uint32_t brakeState(const Context& c) { return c.page.w[kHandler] == 0 ? pressureOpen(c, kBrake, true) : pressureChoose(c, kBrake, c.pad.pressureB); }
std::uint32_t vibrationState(const Context& c) { return c.page.w[kHandler] == 0 ? vibrationOpen(c) : vibrationChoose(c); }

std::uint32_t saveAnalogState(const Context& c) {
  keepEdited(c);
  applyPreset(c.kit, kSaveAnalogBrake, c.page.port(), 2, c.live.word(0x30));
  applyPreset(c.kit, kSaveAnalogSteering, c.page.port(), 1, c.live.word(0x2C));
  applyPreset(c.kit, kSaveAnalogRow, c.page.port(), 0, c.live.word(0x28));
  keepSetUp(c.kit, c.page.port(), c.live);
  return kToLeave;
}

}  // namespace kamata::ui::menu::controller_page::detail

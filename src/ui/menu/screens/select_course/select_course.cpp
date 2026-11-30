#include "ui/menu/screens/select_course/select_course.h"

#include <array>
#include <bit>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace runner = kit::ext::runner;
namespace race = kit::ext::race;
namespace u1b = kit::ext::u1b;

namespace {

// ---- Sites (the trace's `ra`; a marked one was read from the disassembly, the `jal` address plus 8) ----------------------------------------------------------------------------------------------------------------
// 0x266490, the card's control.
constexpr Site kFadeStopHead = 0x2664C0;          // (disassembly) not reached by W1
constexpr Site kRandom = 0x266508;                // 0x211AA0, the game's own generator: not logged
constexpr Site kCourseSetup = 0x266570;           // 0x27DF70, packets only: not logged
constexpr Site kMusicQuery = 0x266578;
constexpr Site kMusicStart = 0x26658C;            // (disassembly) not reached by W1: the card's track is already playing
constexpr Site kConfirm = 0x2665F0;
constexpr Site kFadeOut = 0x266610;
constexpr Site kMusicStop = 0x266624;
constexpr Site kMusicOff = 0x26662C;
// 0x265CA0, the card's drawing.
constexpr Site kEase0 = 0x265D14, kEase1 = 0x265D2C, kEase2 = 0x265D54, kEase3 = 0x265D84, kGaugeLine = 0x265D98, kLine = 0x265DE4;
constexpr Site kGaugeA = 0x265E04, kGaugeB = 0x265E1C, kPlate = 0x265E54, kGaugeC = 0x265E90, kGaugeD = 0x265EA8;
constexpr Site kCaptionWidth = 0x265F74, kCaptionText = 0x265F9C;
constexpr Site kLettersGauge = 0x265FD8, kLettersSave = 0x26601C, kLettersEase = 0x266038, kLettersFade = 0x266058, kLettersScene = 0x266070, kLettersRestore = 0x26607C;
constexpr Site kNameSave = 0x2660D8, kNameEaseA = 0x2660F4, kNameFade = 0x266114, kNameEaseB = 0x266130, kNameScene = 0x266198, kNameRestore = 0x2661A4;
constexpr Site kLeaveGauge = 0x2661D8, kLeavePacket = 0x2661F4;
constexpr Site kMusicFadeStop = 0x26629C, kMusicPair = 0x2662A4, kLights = 0x2662AC;
constexpr Site kInfoScene = 0x26644C, kEndPacket = 0x266458, kMusicFadeStopHead = 0x266294;
// 0x24EA68, the music choice.
constexpr Site kMusicNav = 0x24EAB0, kMusicCueUp = 0x24EAF0, kMusicCueDown = 0x24EB24, kMusicRandom = 0x24EB44;
// 0x24E5C0, its caption.
constexpr Site kCapGaugeForward = 0x24E644, kCapGaugeBack = 0x24E674, kCapSave = 0x24E68C, kCapFadeGauge = 0x24E6A0, kCapFade = 0x24E6C0;
constexpr Site kCapWidthA = 0x24E728, kCapColourA = 0x24E740, kCapTextA = 0x24E758;
constexpr Site kCapWidthB = 0x24E798, kCapColourB = 0x24E7B8, kCapTextB = 0x24E7D0, kCapRestoreA = 0x24E7DC;
constexpr Site kCapSaveB = 0x24E7FC, kCapFadeGaugeB = 0x24E80C, kCapFadeB = 0x24E824;
constexpr Site kCapWidthC = 0x24E868, kCapColourC = 0x24E880, kCapTextC = 0x24E898;
constexpr Site kCapWidthD = 0x24E8D0, kCapColourD = 0x24E8E8, kCapTextD = 0x24E900, kCapRestoreB = 0x24E90C;
constexpr Site kCapColourArrowL = 0x24E91C, kCapArrowL = 0x24E934, kCapColourArrowR = 0x24E93C, kCapArrowR = 0x24E954;
constexpr Site kCapBarGauge = 0x24E97C, kCapBarFill = 0x24E9A0, kCapLineGauge = 0x24E9BC, kCapLineColourA = 0x24E9D0, kCapLineColourB = 0x24E9E0, kCapLine = 0x24EA04;
constexpr Site kCapLine2ColourA = 0x24EA0C, kCapLine2ColourB = 0x24EA18, kCapLine2 = 0x266428;
// 0x27DCC8, the course's information.
constexpr Site kInfoSave = 0x27DD30, kInfoFadeGauge = 0x27DD4C, kInfoFade = 0x27DD6C, kInfoLineGauge = 0x27DD80, kInfoLineColour = 0x27DD94, kInfoLine = 0x27DDBC;
constexpr Site kInfoNameColour = 0x27DDFC, kInfoName = 0x27DE14, kInfoDayColour = 0x27DE38, kInfoDay = 0x27DE50, kInfoLengthColour = 0x27DE90, kInfoLength = 0x27DEA8;
constexpr Site kInfoDay2Colour = 0x27DECC, kInfoDay2 = 0x27DEE4, kInfoLength2Colour = 0x27DF28, kInfoLength2 = 0x27DF40, kInfoRestore = 0x27DF4C;
// 0x27E0B8, the camera's scene: the colour fetches are the only logged calls.
constexpr Site kCamColour5F_A = 0x27E178, kCamColour5D_A = 0x27E184, kCamColour5F_B = 0x27E2AC, kCamColour5D_B = 0x27E2B8, kCamColour5C = 0x27E2D4, kCamColour5E = 0x27E674;

// ---- The game's numbers (immediates of the code) --------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kCaptionTable = 0x305558;      // 18 pointers to the caption texts ("standard / 4 rounds / normal" ...)
constexpr std::uint32_t kCourseTable = 0x305268;       // the course records, 0x24 bytes each: the name first, the track length (a halfword) at +0x16
constexpr std::uint32_t kRoundNames = 0x314668;        // the round names' pointers ("ROUND1" ...), `0x2B6088`'s `which` less 7
constexpr std::uint32_t kLetterColour = 0xF3;          // the letters' colour word (font mode 0x3B300: the glyph's colour index plus 0xB3)
constexpr float kDegree = 0.0174532924f;               // the float 0x3C8EFA35 at gp - 0x7188 and gp - 0x7184: pi / 180
constexpr std::uint32_t kMusicTable = 0x30B588;        // the music list's first words
constexpr std::uint32_t kSoundTable = 0x3126F0;        // the sound library's track entries, 0xF8 bytes each (the first word is the track's number, the title follows at +8)
constexpr std::uint32_t kFormatName = 0x334128, kFormatDay = 0x32DE78, kFormatLength = 0x32DE88, kFormatDay2 = 0x334130, kFormatLength2 = 0x32DE98, kFormatTrack = 0x32AFE8;
constexpr std::uint32_t kTextAll = 0x32AFC8, kTextRandom = 0x32AFD8;
constexpr std::uint32_t kInfoFunction = 0x27DCC8;
constexpr std::int32_t kReadyAt = 0x17C;
constexpr std::int32_t kSkipTo = 0x1A4;
constexpr std::int32_t kLeaveAt = 0x1CC;
constexpr std::uint32_t kShortMusicLimit = 0x3D9;
constexpr std::int32_t kStartIndex[14] = {0x14, 0x14, 0xA2, 0x3B, 0xA2, 0x3B, 0x97, 0x273, 0x533, 0x11B, 0x2CE, 0x11B, 0x7F4, 0x4A2};   // the camera path's first point per course, then per course reversed

// Kinds of the unlogged drawing and scenes of the card (K6 placeholders; docs/behaviour/menus/select_course.md).
constexpr std::uint32_t kPacketCoursePlate = 0x252CC0;
constexpr std::uint32_t kPacketCourseSetup = view::course_setup_packet::kKind;
constexpr std::uint32_t kPacketFill = 0x259D98;
constexpr std::uint16_t kSceneCourseLetters = view::kindOf(view::MenuSceneKind::CourseLetters), kSceneCourseCamera = view::kindOf(view::MenuSceneKind::CourseCamera), kSceneCourseLights = view::kindOf(view::MenuSceneKind::CourseLights);

constexpr std::size_t kInfoSlotDay = 1;

// The card's pool: the hand-over, the camera and the music choice. Padding free.
struct CourseCard {
  std::uint32_t mode = 0;
  std::uint32_t course = 0;
  std::uint32_t timeOfDay = 0;
  std::uint32_t classId = 0;
  std::uint32_t reverse = 0;
  std::uint32_t cameraCount = 0;
  std::uint32_t cameraIndex = 0;      // `iGpffff9860`
  std::int32_t musicEntry = 0;        // the card's output to `RaceStart` (the sound library's entry of the chosen track less 6, -1 for none), not the word `0x1DC0040` itself: the game's word is `host::MusicWord`, which a load puts this in
  std::uint32_t finished = 0;
  std::uint32_t skipSite = 0x282714;  // the runner's call of `0x266490` plus 8: the skip cue is a tail call and carries it (each runner has its own)
};

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }
std::uint32_t asWord(int v) { return static_cast<std::uint32_t>(v); }

// `0x2D2C40`: a float of the gauges to an integer.
int toInt(float v) { return static_cast<int>(v); }

// `0x2A5E20(n)`: the entry (1 to 20) of the sound library's table whose first word is n, or -1.
int soundEntry(MenuKit& kit, std::int32_t number) {
  for (int i = 0; i < 0x14; ++i)
    if (asInt(runner::tableWord(kit, kSoundTable + static_cast<std::uint32_t>(i) * 0xF8)) == number) return i + 1;
  return -1;
}

// `0x2A5F68(n)`: the title text of that entry (the game's `0x2A5EF0`: entry * 0xF8 + 0x312600, an entry above 20 gives 0).
std::uint32_t soundTitle(MenuKit& kit, std::int32_t number) {
  const int entry = soundEntry(kit, number);
  return entry > 0x14 ? 0u : asWord(entry) * 0xF8u + 0x312600u;
}

// ---- 0x24EA68: the music choice ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void musicChoice(MenuKit& kit, CourseCard& card) {
  std::uint32_t& selection = kit.word(word::kSelH);
  const int unlocked = static_cast<int>(kit.record().list_unlock_level);
  if (kit.word(word::kSubMode) < 2 && kit.listNav(kMusicNav, unlocked + 2, 1, 0, 0)) kit.word(word::kTimer18) = 0;
  const std::uint16_t pressed = kit.pads().pad[0].pressed;
  if ((pressed & kPadUp) == 0 || selection == 1) {
    if ((pressed & kPadDown) != 0 && selection != 0) {
      kit.sound(kMusicCueUp, SoundFn::Cue, {0, 0xFFFF, 3});
      selection = 0;
    }
  } else {
    kit.sound(kMusicCueDown, SoundFn::Cue, {0, 0xFFFF, 3});
    selection = 1;
  }
  int number;
  if (selection == 1) {
    const std::uint32_t r = runner::gameRandom(kit, kMusicRandom);
    number = unlocked == 0 ? 1 : static_cast<int>(r % static_cast<std::uint32_t>(unlocked)) + 1;
  } else {
    number = asInt(selection) - 1;
    if (selection == 0) {
      card.musicEntry = -1;
      runner::setPrefixHalf(kit, 0x1E2D15A, selection);
      return;
    }
  }
  card.musicEntry = soundEntry(kit, number) - 6;
  runner::setPrefixHalf(kit, 0x1E2D15A, selection);
}

// ---- 0x24E5C0: the caption of the music choice, the arrows and the two lines at the bottom --------------------------------------------------------------------------------------------------------
// The text of a choice: 0 and 1 are the two fixed texts; the others are "n. title".
std::uint32_t trackText(MenuKit& kit, std::uint32_t choice) {
  if (choice == 0) return exeText(kTextAll);
  if (choice == 1) return exeText(kTextRandom);
  const int n = asInt(choice) - 1;
  return u1b::bufferText(kit.context().frame, kFormatTrack, {u1b::FormatArg::number(n), u1b::FormatArg::text(exeText(soundTitle(kit, n)))});
}

void caption(MenuKit& kit) {
  const std::uint32_t selection = kit.word(word::kSelH);
  const std::uint32_t previous = kit.word(word::kSelHPrev);
  const int unlocked = static_cast<int>(kit.record().list_unlock_level);
  std::uint32_t& timer = kit.word(word::kTimer18);
  const int t = asInt(timer);
  int direction, x;
  ++timer;
  if (selection == previous - 1 || selection == previous + static_cast<std::uint32_t>(unlocked) + 1) {
    direction = 1;
    x = toInt(kit.gauge(kCapGaugeForward, t, 0xC, 0x280)) - 0x140;
  } else {
    direction = -1;
    x = toInt(kit.gauge(kCapGaugeBack, t, 0xC, -0x280)) + 0x3C0;
  }
  kit.colourSave(kCapSave, 0, 0xFC);
  float f = kit.gauge(kCapFadeGauge, asInt(timer), 0xC, 0x7F);
  kit.colourFade(kCapFade, 0xFC, toInt(127.0f - f));
  // The text of the chosen entry, centred on x. The two branches of the game (the fixed texts and the numbered one) draw from other sites.
  {
    const bool fixedText = asInt(selection) < 2;
    const std::uint32_t text = trackText(kit, selection);
    const int width = kit.textWidth(fixedText ? kCapWidthA : kCapWidthB, 6, text);
    const std::uint32_t colour = kit.colour(fixedText ? kCapColourA : kCapColourB, 0xFC);
    kit.text(fixedText ? kCapTextA : kCapTextB, 6, x - width / 2, 0x189, text, colour);
  }
  kit.colourRestore(kCapRestoreA, 0, 0xFC);
  x += direction * 0x280;
  kit.colourSave(kCapSaveB, 0, 0xFC);
  f = kit.gauge(kCapFadeGaugeB, asInt(timer), 0x1E, 0x7F);
  kit.colourFade(kCapFadeB, 0xFC, toInt(f));
  {
    const bool fixedText = asInt(previous) < 2;
    const std::uint32_t text = trackText(kit, previous);
    const int width = kit.textWidth(fixedText ? kCapWidthC : kCapWidthD, 6, text);
    const std::uint32_t colour = kit.colour(fixedText ? kCapColourC : kCapColourD, 0xFC);
    kit.text(fixedText ? kCapTextC : kCapTextD, 6, x - width / 2, 0x189, text, colour);
  }
  kit.colourRestore(kCapRestoreB, 0, 0xFC);
  arrow(kit, kCapArrowL, 0x1F, 400, 5, 2, kit.colour(kCapColourArrowL, 0xF3));
  arrow(kit, kCapArrowR, 0x262, 400, 5, 3, kit.colour(kCapColourArrowR, 0xF3));
  // The bar behind the caption grows with the second timer; the two lines at its edge run across with it.
  std::uint32_t& timer24 = kit.word(word::kTimer24);
  const int barHeight = toInt(kit.gauge(kCapBarGauge, asInt(timer24), 0x1E, 0x1C));
  kit.fill(kCapBarFill, 0x1D6ABD0, 0, 0x182, 0x280, barHeight, 0x60000000u, 0xFFFFFF, 1);
  const int t24 = asInt(timer24);
  ++timer24;
  const int run = toInt(kit.gauge(kCapLineGauge, t24, 0x3C, 0x280));
  const std::uint32_t a0 = kit.colour(kCapLineColourA, 0xF3);
  const std::uint32_t a1 = kit.colour(kCapLineColourB, 0xF3);
  gradientLine(kit, kCapLine, 0, 0x180, run, 0x180, a0, a1, 0xFFFFFF);
  const std::uint32_t b0 = kit.colour(kCapLine2ColourA, 0xF3);
  const std::uint32_t b1 = kit.colour(kCapLine2ColourB, 0xF3);
  gradientLine(kit, kCapLine2, 0x280, 0x19E, 0x280 - run, 0x19E, b0, b1, 0xFFFFFF);
}

// ---- 0x27DCC8: the course's name, the time of day and the track length --------------------------------------------------------------------------------------------------------------------------------
void courseInformation(MenuKit& kit, const CourseCard& card) {
  const int counter = asInt(kit.word(word::kCounter));
  using Arg = u1b::FormatArg;
  view::MenuCallFrame& frame = kit.context().frame;
  kit.colourSave(kInfoSave, 0, 0xFB);
  float f = kit.gauge(kInfoFadeGauge, counter - 500, 0x3C, 0x7F);
  kit.colourFade(kInfoFade, 0xFB, toInt(127.0f - f));
  const int run = toInt(kit.gauge(kInfoLineGauge, counter - 500, 0x3C, 0x1A4));
  const std::uint32_t lineColour = kit.colour(kInfoLineColour, 0xF3);
  gradientLine(kit, kInfoLine, 0, 0x151, run, 0x151, lineColour, 0x808080, 0xFFFFFF);
  const std::uint32_t nameText = exeText(kCourseTable + card.course * 0x24);
  const std::uint32_t day = inlineLabel(kInfoFunction, static_cast<std::uint32_t>(kInfoSlotDay + card.timeOfDay));
  const int length = runner::tableHalf(kit, kCourseTable + 0x16 + card.course * 0x24);
  const Arg thousands = Arg::number(length / 1000), rest = Arg::number(length % 1000);
  kit.text(kInfoName, 1, 0x14, 0x140, u1b::bufferText(frame, kFormatName, {Arg::text(nameText)}), kit.colour(kInfoNameColour, 0xFB));
  kit.text(kInfoDay, 6, 0x14, 0x156, u1b::bufferText(frame, kFormatDay, {Arg::text(day)}), kit.colour(kInfoDayColour, 0xFB));
  kit.text(kInfoLength, 6, 0x14, 0x164, u1b::bufferText(frame, kFormatLength, {thousands, rest}), kit.colour(kInfoLengthColour, 0xFB));
  kit.text(kInfoDay2, 6, 0x8C, 0x156, u1b::bufferText(frame, kFormatDay2, {Arg::text(day)}), kit.colour(kInfoDay2Colour, 0xFB));
  kit.text(kInfoLength2, 6, 0x8C, 0x164, u1b::bufferText(frame, kFormatLength2, {thousands, rest}), kit.colour(kInfoLength2Colour, 0xFB));
  kit.colourRestore(kInfoRestore, 0, 0xFB);
}

// ---- 0x27E0B8: the camera over the course, a 3D scene --------------------------------------------------------------------------------------------------------------------------------------------------
void courseCamera(MenuKit& kit, const CourseCard& card, int direction) {
  // The near cut and the fade ease by 1 a tick toward four times the camera row's bytes (`0x334BDC`, `0x334BE0`), kit-wide: they carry over from the last card visit.
  KitState& state = kit.state().kit;
  const std::uint32_t slot = view::courseCardSlot(card.course, card.reverse != 0);
  if (slot < view::kCourseCardScenes) {
    const KitTables::CourseCardRows& rows = kit.context().tables.courseCardRows[slot];
    const std::uint32_t row = view::courseCardRow(card.cameraIndex, rows.pointsPerRow);
    if (row < rows.cutAndFade.size()) {
      state.courseCardCut = view::courseCardEase(state.courseCardCut, rows.cutAndFade[row][0]);
      state.courseCardFade = view::courseCardEase(state.courseCardFade, rows.cutAndFade[row][1]);
    }
  }
  runner::sceneWords(kit, kSceneCourseCamera, kInfoScene,
                     {card.cameraIndex, asWord(direction), card.course, card.timeOfDay, asWord(state.courseCardCut), asWord(state.courseCardFade)});
  kit.colour(kCamColour5F_A, 0x5F);
  kit.colour(kCamColour5D_A, 0x5D);
  kit.colour(kCamColour5F_B, 0x5F);
  kit.colour(kCamColour5D_B, 0x5D);
  kit.colour(kCamColour5C, 0x5C);
  kit.colour(kCamColour5E, 0x5E);
}

// ---- 0x266490: the card's control ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
void control(MenuKit& kit, CourseCard& card) {
  std::uint32_t& timer20 = kit.word(word::kTimer20);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  if (timer20 == 0x3D8) kit.sound(kFadeStopHead, SoundFn::MusicFadeStop, {});
  if (asInt(timer20) < 0x7FFFFFFF) timer20 += 1;   // plus the frame-skip word `0x334DF4`, which is 0 in a run at full speed
  if (subMode == 0) {
    subMode = 1;
    const std::uint32_t r = runner::gameRandom(kit, kRandom);
    kit.word(word::kSelH) = r % 9 + 2;
    kit.directPacket(kCourseSetup, kPacketCourseSetup, {0, 0, 0, 0});
    if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != 5) kit.sound(kMusicStart, SoundFn::MusicStart, {5, 0});
  }
  (void)card;
}

}  // namespace

void enterSelectCourse(MenuKit& kit, std::size_t row, const SelectCourseArgs& args) {
  CourseCard card;
  card.mode = args.mode;
  card.course = args.course;
  card.timeOfDay = args.timeOfDay;
  card.classId = args.classId;
  card.reverse = args.reverse;
  // The camera's ring (`iGpffffa6d4`, gp - 0x592C): the point count of the scene the card's loader installed, course + 7 * reverse (`0x27DA68` state 0, `0x20A1C8`).
  const std::uint32_t slot = view::courseCardSlot(args.course, args.reverse != 0);
  const auto& points = kit.context().tables.courseCardPoints;
  card.cameraCount = slot < points.size() ? points[slot] : 0;
  card.skipSite = args.skipSite;
  card.musicEntry = -1;
  writePool(kit.state(), row, card);
}

bool selectCourseFinished(const MenuState& state, std::size_t row) { return readPool<CourseCard>(state, row).finished != 0; }

std::int32_t selectCourseTrack(const MenuState& state, std::size_t row) { return readPool<CourseCard>(state, row).musicEntry; }

namespace {

// The card's control, the decision that skips the reading time, and the leaving fade.
void stepCardLeave(MenuKit& kit, CourseCard& card) {
  std::uint32_t& counter = kit.word(word::kCounter);
  std::uint32_t& subMode = kit.word(word::kSubMode);
  const MenuPads& pads = kit.pads();

  control(kit, card);
  // The decision skips the card's reading time (the cue is a tail call out of the control; the drawing that follows is still made this tick).
  const bool skipped = pads.pad[0].decision != 0 && asInt(counter) < kReadyAt;
  if (skipped) {
    counter = asWord(kSkipTo);
    kit.sound(card.skipSite, SoundFn::Cue, {10, 0xFFFF, 3});
  }
  bool leaving = subMode == 2;
  if (!skipped && !leaving && kit.listConfirm(kConfirm, 0) != 0 && asInt(counter) > kReadyAt - 1) leaving = true;
  if (!skipped && leaving) {
    if (!kit.fadeOutStep(kFadeOut)) {
      subMode = 2;
    } else {
      subMode = 0;
      kit.word(word::kTimer24) = 0;
      kit.sound(kMusicStop, SoundFn::MusicStop, {});
      kit.sound(kMusicOff, SoundFn::Fn2A0558, {});
      kit.word(word::kPrelude) = kPreludeNone;
      card.finished = 1;
    }
  }
}

// What the banner's drawing leaves for the lines after it.
struct CardBanner {
  int drop;
  int ease1;
  std::uint32_t textColour;
};

// The banner: the line, the box with the mode's title plate, and the fade of the text.
CardBanner drawCardBanner(MenuKit& kit, const CourseCard& card, int c) {
  kit.gaugeEased(kEase0, c, 100, 0xF0, 0x140, 0x78);
  const int ease1 = toInt(kit.gaugeEased(kEase1, c, 100, 0xF0, 0x140, 0xDC));
  const int ease2 = toInt(kit.gaugeEased(kEase2, c, 100, 0xF0, 0x140, 0x78));
  const std::uint32_t lineColour = asWord(0x7F - ease2) * 0x10101u - 0x80000000u;
  kit.gaugeEased(kEase3, c, 100, 0xF0, 0x140, 0xDC);
  const int drop = toInt(kit.gauge(kGaugeLine, c - 0xF0, 0x78, -0xA0));
  const int lineEnd = c < 0xB4 ? c * 3 + 0x32 : 0x24E;
  gradientLine(kit, kLine, 0x32, drop + 0xD2, lineEnd, drop + 0xD2, lineColour, lineColour, 0xFFFFFF);
  const int plateA = toInt(kit.gauge(kGaugeA, c - 0x78, 0x50, 0x7F));
  const int plateB = toInt(kit.gauge(kGaugeB, c - 0xF0, 0x50, 0x78));
  // `0x252CC0(0x10F, 0x78, drop + 0xB8, 0, 0, colour)`: the box with the mode's title plate ("<sponsor> GrandPrix"), the plate the runner loaded (kit data for the builder: `extra[0]`, plate + 1).
  const std::uint32_t plate = race::titlePlateOf(card.mode, kit.record().difficulty, static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A))) + 1;
  race::helper(kit, kPlate, kPacketCoursePlate, {0x10F, 0x78, asWord(drop + 0xB8), 0, 0, asWord(plateA) * 0x1000000u + asWord(plateB) * 0x10101u}).extra[0] = plate;
  const int textA = toInt(kit.gauge(kGaugeC, c - 0x8C, 0x50, 0x7F));
  const int textB = toInt(kit.gauge(kGaugeD, c - 0xF0, 0x50, 0x78));
  const std::uint32_t textColour = asWord(textA) * 0x1000000u + asWord(textB) * 0x10101u;
  return CardBanner{drop, ease1, textColour};
}

// The caption of the mode, class and round (a pointer table of the game's).
void drawCardCaption(MenuKit& kit, const CourseCard& card, const CardBanner& banner) {
  const int drop = banner.drop;
  const std::uint32_t textColour = banner.textColour;
  int row6 = 0;
  switch (card.mode) {
    case 0: row6 = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A)); break;
    case 1: row6 = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A)) + 6; break;
    case 2: row6 = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14C)) + 0xB; break;
    case 3: row6 = 0xE; break;
    case 4: row6 = 0xF; break;
    case 5: row6 = 0x10; break;
    case 6: row6 = 0x11; break;
    default: break;
  }
  const std::uint32_t captionText = exeText(runner::tableWord(kit, kCaptionTable + asWord(row6) * 4));
  const int width = kit.textWidth(kCaptionWidth, 7, captionText);
  kit.text(kCaptionText, 7, 0x140 - width / 2, drop + 0xD6, captionText, textColour);
}

// The round's name and the course's name in 3D letters.
void drawCardLetters(MenuKit& kit, const CourseCard& card, int c, int round) {
  // The 3D letters `0x2B6088(x, which)`: the pose's turn about x is the gauge less 90, in degrees (`(g - 90) * 0x3334E8`, pi / 180), its lift 260 (the request's reader holds it); the colour word 0xF3 as the fade
  // left it at the draw (the restore after it puts it back before the builder sees the frame's end), read from the table without a call of the game's.
  const auto letters = [&](Site site, float x, std::uint32_t which, float degrees, std::uint32_t text) {
    namespace word = view::course_letters_word;
    std::array<std::uint32_t, word::kWords> w{};
    w[word::kX] = std::bit_cast<std::uint32_t>(x);
    w[word::kWhich] = which;
    w[word::kTurn] = std::bit_cast<std::uint32_t>((degrees - 90.0f) * kDegree);
    w[word::kColour] = kit.state().kit.colours[kLetterColour];
    w[word::kText] = text;
    runner::sceneWords(kit, kSceneCourseLetters, site, {w[0], w[1], w[2], w[3], w[4]});
  };
  if (card.mode == 0) {
    const float turnA = kit.gauge(kLettersGauge, c - 300, 0x6B, 0x5A);
    kit.colourSave(kLettersSave, 0, 0xF3);
    const float fadeA = kit.gaugeEased(kLettersEase, c - 300, 0x3C, 0x50, 0x8C, 0x7F);
    kit.colourFade(kLettersFade, 0xF3, toInt(127.0f - fadeA));
    letters(kLettersScene, 320.0f, asWord(round + 7), turnA, exeText(runner::tableWord(kit, kRoundNames + asWord(round) * 4)));
    kit.colourRestore(kLettersRestore, 0, 0xF3);
  }
  for (int i = -1; i < 2; ++i) {
    if (i == 0 || c > 0x1DF) {
      kit.colourSave(kNameSave, 0, 0xF3);
      const float fadeB = kit.gaugeEased(kNameEaseA, c - 400, 0x28, 0x50, 0x8C, 0x7F);
      kit.colourFade(kNameFade, 0xF3, toInt(127.0f - fadeB));
      const float slide = kit.gaugeEased(kNameEaseB, c - 400, 0x28, 0x50, 0x8C, 0x5A);
      letters(kNameScene, static_cast<float>(i * (0x1CC - c) * 2) + 320.0f, card.course, slide, exeText(kCourseTable + card.course * 0x24));
      kit.colourRestore(kNameRestore, 0, 0xF3);
    }
  }
}

// The tick the card's reading time ends: the music's fade, the scene's lights, the first camera of the scene, and the track the mode and course choose.
void startCardCourse(MenuKit& kit, CourseCard& card, int round) {
  if (kit.word(word::kTimer20) < kShortMusicLimit) {
    kit.sound(kMusicFadeStopHead, SoundFn::Fn2A0558, {});
    kit.sound(kMusicFadeStop, SoundFn::MusicFadeStop, {});
  }
  kit.sound(kMusicPair, SoundFn::MusicPair, {1});
  runner::sceneWords(kit, kSceneCourseLights, kLights, {});
  kit.word(word::kTimer24) = 0;
  // The scene's slot (`view::courseCardSlot`), kept as the game's arithmetic: it reads past its table for a course above 6 or a reverse above 1, and the index is kept then.
  const std::uint32_t startSlot = card.reverse * view::kCourseCardCourses + card.course;
  if (startSlot < view::kCourseCardScenes) card.cameraIndex = asWord(kStartIndex[startSlot]);
  std::uint32_t entry;
  switch (card.mode) {
    case 0:
      if (kit.record().gp_progress > 4 && static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A)) > 0 && static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14A)) < 4) entry = card.course * 3 + card.timeOfDay + 0x1F;
      else entry = card.classId * 4 + asWord(round);
      break;
    case 1: entry = card.classId + 0x18; break;
    case 4: entry = 0x1D; break;
    case 5: entry = 0x1E; break;
    default: entry = card.course * 3 + card.timeOfDay + 0x1F; break;
  }
  const std::uint32_t listed = runner::tableWord(kit, kMusicTable + entry * 4);
  kit.word(word::kSelH) = listed - 4;
  card.musicEntry = soundEntry(kit, asInt(listed) - 5) - 6;
}

}  // namespace

MenuResult stepSelectCourse(MenuKit& kit, std::size_t row) {
  CourseCard card = readPool<CourseCard>(kit.state(), row);
  card.finished = 0;
  stepCardLeave(kit, card);

  // ---- 0x265CA0: the drawing ----
  std::uint32_t& counter = kit.word(word::kCounter);
  ++counter;
  const int c = asInt(counter);
  const CardBanner banner = drawCardBanner(kit, card, c);
  drawCardCaption(kit, card, banner);
  const int round = static_cast<std::int16_t>(runner::prefixHalf(kit, 0x1E2D14E));
  drawCardLetters(kit, card, c, round);
  if (static_cast<std::uint32_t>(c - kLeaveAt) < 0x20u) {
    const float leave = kit.gauge(kLeaveGauge, c - kLeaveAt, 0x1E, 0x7F);
    race::helper(kit, kLeavePacket, kPacketFill, {asWord(toInt(127.0f - leave)) << 24, 1});
  }
  if (c != kLeaveAt) {
    if (c > kLeaveAt) {
      if (card.cameraCount != 0) card.cameraIndex = card.reverse == 0 ? (card.cameraIndex + card.cameraCount - 1) % card.cameraCount : (card.cameraIndex + 1) % card.cameraCount;
      musicChoice(kit, card);
      caption(kit);
      courseInformation(kit, card);
      courseCamera(kit, card, card.reverse != 0 ? -1 : 1);
    }
  } else {
    startCardCourse(kit, card, round);
  }
  race::helper(kit, kEndPacket, kPacketFill, {(asWord(banner.ease1) * 0x10101u) - 0x80000000u, 1});   // the background behind the course, from black to grey (`0x259D98`, depth 1)
  writePool(kit.state(), row, card);
  return MenuResult{};
}

}  // namespace kamata::ui::menu

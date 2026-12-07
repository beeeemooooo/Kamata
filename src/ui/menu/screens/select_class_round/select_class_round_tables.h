#pragma once
// The tables of the class and round screen (`0x262558` and `0x265850`): the sites the trace names (the `ra` of each call), the game's numbers and the addresses of its text. One home for every sub-screen
// (the class list, the round list with its EXTRA rows, the course roll); the three .cpp files and the dispatcher read these and nothing else holds a site.
#include <cstring>

#include "ui/menu/kit/ext/draw_primitives.h"
#include "ui/menu/kit/ext/word_cast.h"
#include "ui/menu/kit/ext/race_helpers.h"
#include "ui/menu/kit/ext/runner_draw.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/ext/runner_tables.h"
#include "ui/menu/kit/ext/u1b_primitives.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

#include "ui/menu/screens/select_class_round/select_class_round.h"

namespace kamata::ui::menu::class_round {

namespace runner = kit::ext::runner;
namespace u1b = kit::ext::u1b;

// ---- Sites (the trace's `ra`; a site marked "(disassembly)" is not reached by W1 and is the `jal` address plus 8) ------------------------------------------------------------------------------------------
// 0x265850.
inline constexpr Site kFadeIn = 0x2658CC, kFadeOut = 0x265914;
// 0x262558, the class list (case 0 and 1).
inline constexpr Site kHintClassList = 0x262678;   // (disassembly)
// 0x262558, the round list (case 2 and 3).
inline constexpr Site kHintStandard = 0x263144, kHintExtra = 0x263160, kHintMaximum = 0x2631A0;   // (EXTRA: W34; MAXIMUM: W36)
inline constexpr Site kCancelB = 0x263300, kLayoutB = 0x263328, kEnterModeList = 0x263338;   // the last two: (disassembly)
inline constexpr Site kSave1 = 0x26336C, kCueRoundIn = 0x26338C, kLetterGauge = 0x2633AC, kLetterEase = 0x2633D4, kLetterFade = 0x2633F4, kLetterDepth = 0x263428, kRestore1 = 0x26345C;
inline constexpr Site kSave2 = 0x263468, kDarkenGaugeA = 0x2634A0, kDarkenGaugeB = 0x2634B8, kDarken = 0x2634D4, kRestore2 = 0x263518;
inline constexpr Site kSave3 = 0x26356C, kBoxGaugeA = 0x263580, kBoxGaugeB = 0x263598, kBoxFade = 0x2635B0, kRestore3 = 0x263600;
inline constexpr Site kLineColour = 0x263620, kLineEase = 0x263640, kLine = 0x26367C, kSlide = 0x263690;
inline constexpr Site kTitleWidth = 0x2641B4, kTitleGauge = 0x2641E4, kTitleLeft = 0x264208, kTitleEase = 0x26423C, kTitleRight = 0x264260;
inline constexpr Site kNoteWidth = 0x26427C, kNoteEaseA = 0x2642B0, kNoteA = 0x2642D4, kNoteEaseB = 0x2642F0, kNoteB = 0x264314;
inline constexpr Site kBoxSaveA = 0x264320, kBoxSaveB = 0x26432C, kBoxEaseA = 0x264348, kBoxFadeA = 0x264360, kBoxEaseB = 0x26437C, kBoxFadeB = 0x264394, kBoxRestoreA = 0x2643A8, kBoxRestoreB = 0x2643B4;
inline constexpr Site kRuleColour = 0x2643C8, kRuleEase = 0x2643FC;
inline constexpr Site kRuleGauge[4] = {0x264430, 0x264470, 0x2644B0, 0x2644F0};
inline constexpr Site kRuleLine[4] = {0x26445C, 0x26449C, 0x2644DC, 0x26451C};
inline constexpr Site kBarSave = 0x264548, kBarEase = 0x26456C, kBarFade = 0x264584, kBarColour = 0x264590, kBarFill = 0x2645A8, kBarRestore = 0x2645B8;
inline constexpr Site kHeadGaugeA = 0x2645DC, kHeadA = 0x264600, kHeadGaugeB = 0x264614, kHeadB = 0x264638, kHeadWidth = 0x264654, kHeadGaugeC = 0x264678, kHeadC = 0x2646A0, kHeadGaugeD = 0x2646B4, kHeadD = 0x2646D8;
inline constexpr Site kPlateSaveA = 0x2646E4, kPlateSaveB = 0x2646F0, kPlateGaugeA = 0x264704, kPlateFadeA = 0x26471C, kPlateGaugeB = 0x264730, kPlateFadeB = 0x264748, kPlateColourA = 0x264750, kPlateColourB = 0x264778;
inline constexpr Site kPlateRestoreA = 0x2647A4, kPlateRestoreB = 0x2647B0;
inline constexpr Site kLineWidth[3] = {0x2647CC, 0x26487C, 0x26492C};
inline constexpr Site kLineEaseA[3] = {0x2647F8, 0x2648A8, 0x264958};
inline constexpr Site kLineTextA[3] = {0x264820, 0x2648D0, 0x264980};
inline constexpr Site kLineEaseB[3] = {0x26483C, 0x2648EC, 0x26499C};
inline constexpr Site kLineTextB[3] = {0x264860, 0x264910, 0x2649C0};
// 0x262558, the wait and the loading list (case 4 and 5).
inline constexpr Site kHintWait = 0x264A08, kHintWaitFourth = 0x2649F8, kCueWait = 0x264A48, kCancelC = 0x264A80, kWaitGauge = 0x264ACC, kWaitWidth = 0x264B74, kWaitEase = 0x264B88, kWaitText = 0x264BB8;
inline constexpr Site kWaitFadeGauge = 0x264BCC, kWaitFadePacket = 0x264BE0;
inline constexpr Site kSlotSave = 0x264C1C, kSlotGaugeA = 0x264C40, kSlotFadeA = 0x264C58, kSlotGaugeB = 0x264C80, kCueSlot = 0x264CAC, kSlotRestoreA = 0x264D14, kSlotSaveB = 0x264D20;
inline constexpr Site kSlotGaugeC = 0x264DA4, kSlotFadeC = 0x264DBC, kSlotFadeFull = 0x264DD0, kSlotGaugeD = 0x264E08, kSlotFadeD = 0x264E20, kSlotGaugeE = 0x264E4C, kSlotFadeE = 0x264E64;
inline constexpr Site kDigitColour = 0x264EB4, kDigit = 0x264ED4, kLastDigitColour = 0x264F28, kLastDigit = 0x264F48, kSlotRestoreB = 0x264F78;
inline constexpr Site kNameGauge = 0x265288, kNameSave = 0x2652A0, kNameFade = 0x2652C4, kNameEase = 0x2652EC, kNameColour = 0x265300, kNameRestore = 0x26532C, kNamePacket = 0x265320;
inline constexpr Site kInfoText[3] = {0x2653A0, 0x2653E0, 0x265424};
inline constexpr Site kCuePick = 0x265218;
inline constexpr Site kClassGauge[3] = {0x26507C, 0x2650DC, 0x265124};
inline constexpr Site kClassText[3] = {0x2650A0, 0x265100, 0x265148};
inline constexpr Site kRunGaugeA = 0x265528, kRunGaugeB = 0x265548, kRunGaugeC = 0x265568, kRunLine = 0x26559C, kRunPacket = 0x2655B0, kScanColourA = 0x2655B8, kScanColourB = 0x2655C4, kScanLine = 0x2655E8;
inline constexpr Site kPicGauge = 0x2656E0, kPicSprite = 0x265738, kPicSprite2 = 0x265784, kPicSend = 0x26575C, kPicSend2 = 0x2657A8;

// ---- The game's numbers --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
using runner::kCourseByRound;
using runner::kLapsByClass;
using runner::kTimeByRound;
inline constexpr std::uint32_t kCaptionBasis = 0x3055B8, kCaptionNormal = 0x3055A0;
inline constexpr std::uint32_t kLengthTable = 0x30527E, kVariantsByClass = 0x3054B8;
inline constexpr std::uint32_t kFmtPlain = 0x333EC0, kFmtWord = 0x333EC8, kFmtHeader = 0x32C1C0, kFmtTitle = 0x333EB8, kFmtNote = 0x32C268, kFmtLineA = 0x32C278, kFmtLineB = 0x32C2B0, kFmtLineC = 0x32C2E0;
inline constexpr std::uint32_t kFmtLength = 0x32C388, kFmtLaps = 0x32C3A8, kFmtVariant = 0x32C3B8;
inline constexpr std::uint32_t kFmtClassName = 0x32C350, kFmtClassLevel = 0x32C360, kFmtClassLine = 0x32C370;
inline constexpr std::uint32_t kClassFunction = 0x262558;
inline constexpr std::uint32_t kRect = 0x1D6AC40;
inline constexpr std::uint32_t kClassPlateSprite = 0x20, kCoursePlateSprite = 0x1F;   // the sheets of the class and course name plates (`0x24C208`'s sprites)
inline constexpr std::uint32_t kPacketFill = 0x259D98, kPacketGlow = 0x25A110;
inline constexpr std::uint16_t kSceneLetters = view::kindOf(view::MenuSceneKind::ClassLetters), kSceneMesh = view::kindOf(view::MenuSceneKind::ClassMesh);
inline constexpr std::uint32_t kClassAddress = 0x1E2D14A, kClassSideAddress = 0x1E2D14C, kRoundAddress = 0x1E2D14E;
inline constexpr std::uint32_t kStageWidth[5] = {0x16, 0x15, 0x13, 0x13, 0x22};

// ---- 0x262558, cases 0 and 1: the class list ----
inline constexpr Site kClassCancel = 0x262690, kClassLayout = 0x2626B4, kClassEnterModeList = 0x2626C4, kClassConfirm = 0x26272C;
inline constexpr Site kClassTitleWidth = 0x2627D0, kClassTitleGauge = 0x2627F8, kClassTitleLeft = 0x26281C, kClassTitleGaugeB = 0x262838, kClassTitleRight = 0x26285C;
inline constexpr Site kClassSaveA = 0x262868, kClassSaveB = 0x262874, kClassGaugeA = 0x262888, kClassFadeA = 0x2628A0, kClassGaugeB = 0x2628B4, kClassFadeB = 0x2628CC;
inline constexpr Site kClassPlateColourA = 0x2628D4, kClassPlateColourB = 0x2628FC, kClassRestoreA = 0x262928, kClassRestoreB = 0x262934, kClassNav = 0x262968;
inline constexpr Site kClassHeadGauge = 0x2629D0, kClassHeadText = 0x262A08;
inline constexpr Site kClassLineWidth[3] = {0x262A24, 0x262ACC, 0x262B74};
inline constexpr Site kClassLineEaseA[3] = {0x262A48, 0x262AF0, 0x262B98};
inline constexpr Site kClassLineTextA[3] = {0x262A74, 0x262B1C, 0x262BC4};
inline constexpr Site kClassLineEaseB[3] = {0x262A8C, 0x262B34, 0x262BDC};
inline constexpr Site kClassLineTextB[3] = {0x262AB0, 0x262B58, 0x262C00};
inline constexpr Site kClassSave2A = 0x262C20, kClassSave2B = 0x262C2C, kClassGauge2A = 0x262C3C, kClassFade2A = 0x262C54, kClassEase2A = 0x262C6C, kClassFade2B = 0x262C84;
inline constexpr Site kClassGauge2C = 0x262C94, kClassFade2C = 0x262CAC, kClassEase2C = 0x262CC4, kClassFade2D = 0x262CDC, kClassNameWidth = 0x262CF4, kClassCursorGauge = 0x262D0C;
inline constexpr Site kClassCursorColour[2] = {0x262D48, 0x262D88}, kClassCursorBar[2] = {0x262D64, 0x262DA0}, kClassCursorSideColour[2] = {0x262DBC, 0x262DF8}, kClassCursorSide[2] = {0x262DDC, 0x262E18};
inline constexpr Site kClassRestore2A = 0x262E24, kClassRestore2B = 0x262E30, kClassSave3A = 0x262E3C, kClassSave3B = 0x262E48, kClassSave3C = 0x262E54;
inline constexpr Site kClassEase3[3] = {0x262E6C, 0x262E9C, 0x262ECC}, kClassFade3[3] = {0x262E84, 0x262EB4, 0x262EE4};
inline constexpr Site kClassRowWidthOn = 0x262F1C, kClassRowColourOn = 0x262F34, kClassRowTextOn = 0x262F4C, kClassRowWidthOff = 0x262F5C, kClassRowColourOff = 0x262F74, kClassRowTextOff = 0x262F8C;
inline constexpr Site kClassRowShadowColour = 0x262F98, kClassRowShadowText = 0x262FB8, kClassRestore3A = 0x262FE0, kClassRestore3B = 0x262FF4, kClassRestore3C = 0x263000;
inline constexpr Site kClassSave4 = 0x26300C, kClassEase4 = 0x263024, kClassFade4 = 0x263044, kClassRuleGauge = 0x263054, kClassRuleColourA = 0x263070, kClassRuleColourB = 0x263080, kClassRule = 0x2630A4, kClassRestore4 = 0x2630B0;

// ---- 0x262558, cases 2 and 3 for EXTRA: the four rounds that scroll ----
inline constexpr Site kExtraCueDown = 0x263710, kExtraCueUp = 0x263750, kCueExtraRefused = 0x263220;
inline constexpr Site kExtraWidth = 0x2637B4;
inline constexpr Site kExtraLockSave = 0x2637E8, kExtraLockGauge = 0x263800, kExtraLockFade = 0x263818, kExtraLockColour = 0x263828, kExtraLockSprite = 0x263848, kExtraLockRestore = 0x263854;
inline constexpr Site kExtraNoticeGauge = 0x263874, kExtraNoticeText = 0x263898, kExtraNameGaugeA = 0x2638F0, kExtraNameTextA = 0x263914;
inline constexpr Site kExtraOpenSave = 0x26393C, kExtraOpenGauge = 0x263954, kExtraOpenFade = 0x26396C, kExtraOpenColour = 0x26397C, kExtraOpenSprite = 0x26399C, kExtraOpenRestore = 0x2639A8;
inline constexpr Site kExtraNameGaugeB = 0x2639D0, kExtraNameTextB = 0x2639F4, kExtraArrowGauge = 0x263A18, kExtraArrowText = 0x263A3C;
inline constexpr Site kExtraEaseSave = 0x263A50, kExtraEaseGauge = 0x263A74, kExtraEaseFade = 0x263A8C, kExtraEaseColour = 0x263A9C, kExtraEaseSprite = 0x263ABC, kExtraEaseRestore = 0x263AC8;
inline constexpr Site kExtraEaseNameGauge = 0x263AF4, kExtraEaseNameText = 0x263B18, kExtraEaseArrowGauge = 0x263B44, kExtraEaseArrowText = 0x263B68;
inline constexpr Site kExtraRowGauge = 0x263BB0, kExtraRowWidth = 0x263C3C;
inline constexpr Site kExtraRowGaugeA[4] = {0x263CBC, 0x263D10, 0x263D58, 0x263D8C}, kExtraRowTextA[4] = {0x263CE0, 0x263D34, 0x263D7C, 0x263DB0};
inline constexpr Site kExtraRowEase[4] = {0x263E04, 0x263E64, 0x263EB8, 0x263EF8}, kExtraRowTextB[4] = {0x263E28, 0x263E88, 0x263EDC, 0x263F1C};
inline constexpr Site kExtraEndWidth = 0x263FCC, kExtraEndGauge[4] = {0x26401C, 0x264070, 0x2640B4, 0x2640E8}, kExtraEndText[4] = {0x264040, 0x264094, 0x2640D8, 0x26410C};

}  // namespace kamata::ui::menu::class_round

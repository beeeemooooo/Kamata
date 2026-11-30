#include "ui/menu/screens/new_entry_load/new_entry_load.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>

#include "ui/menu/kit/ext/resource_load.h"
#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

// ---- Sites: the dispatcher's inline range 0x24F6AC..0x24F808 ---------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr Site kResourceLoad = 0x24F720;
constexpr Site kMusicQuery = 0x24F7D4;
constexpr Site kMusicStart = 0x24F7E8;
constexpr Site kEnterDifficulty = 0x24F7F8;   // the jal at 0x24F7F0 plus 8 (reached by the walk at tick 1169, in the difficulty row's first tick)
// 0x23F090 (read from the disassembly; proved by the walk: 0x23F180, 0x23F190, 0x23F1A4).
constexpr Site kOpeningMusic = 0x23F180;
constexpr Site kMusicReady = 0x23F190;
constexpr Site kMusicFade = 0x23F1A4;
// 0x23F748.
constexpr Site kLayersScene = 0x23F7AC;   // the five layer writers (0x24B150 ... 0x24AC20) draw packets the trace cannot log: one scene request, at the first one's return
constexpr Site kSlotDraw = 0x23FB7C;      // the call of `0x23FC28`, once for each of the three slots
constexpr Site kMusicStop = 0x23F844;
constexpr Site kStreamWaitStart = 0x23F0F0;   // `0x29A630()` in 0x23F090 case 0 (the trace's own `ra`)
constexpr Site kStreamWaitExit = 0x23F84C;    // `0x29A670()` where the intro ends
constexpr Site kFilePoll = 0x23F130;          // `0x2937C0` in 0x23F090 case 1
// 0x24A388, the typing captions (sites read from the oracle's trace of W11-a: the first caption at frame 0, the second at 600, the dialogue lines at 954 and 1254).
constexpr Site kCaptionShadowless = 0x24A474, kCaptionShadow = 0x24A498, kCaptionWidth = 0x24A4A4;
constexpr Site kSecondShadowless = 0x24A524, kSecondShadow = 0x24A540, kSecondWidth = 0x24A54C;
constexpr Site kLineShadowless = 0x24A6B8, kLineShadow = 0x24A6D4;                                  // a line that ends in a new line
constexpr Site kLastShadowless = 0x24A714, kLastShadow = 0x24A72C, kLastWidth = 0x24A738;           // the last line

// ---- The game's numbers ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr int kLoadEntry = 0x2ED, kLoadCount = 7, kLoadHeap = 2;
constexpr int kOpeningFile = 0x38C;   // the opening's file, polled by 0x23F090 case 1
constexpr std::uint32_t kStartButton = 0x800;
constexpr std::uint32_t kFirstCaptionText = 0x32AB80;   // the first caption: a string in the executable that `0x24A388` copies to the scratch buffer (the decompiler shows the copy as immediates)
constexpr int kCaptionFont = 10, kCaptionX = 0xD, kCaptionY = 99, kCaptionPeriod = 0x28, kCaptionEnd = 0x168, kCaptionLength = 10;
constexpr std::uint32_t kCaptionColour = 0x60707070, kCaptionShadowColour = 0x60181818;
constexpr std::uint32_t kCaptionsEnd = 0x1554;        // from this frame on `0x24A388` draws nothing
constexpr std::uint32_t kSecondStart = 600, kSecondLength = 0x5A, kSecondTyped = 12, kSecondText = 0x333C58;   // the second caption: a short word in the executable
constexpr std::uint32_t kBoxStart = 0x14DC, kBoxRamp = 0x3C;   // the fade box's ramp (its packets are not calls); the dialogue's alpha follows it
constexpr std::uint32_t kCursorEnd = 0x1518;                   // the cursor is drawn below this frame
constexpr std::uint32_t kDialogueTable = 0x304498, kDialogueEntries = 9, kDialogueStride = 12, kDialogueFade = 0x1E, kDialogueLine = 11, kDialogueAlpha = 0x70;   // (start, end, text) per entry
constexpr std::uint32_t kFirstTrack = 2, kMenuTrack = 4;
constexpr std::uint32_t kLastStep = 13;   // the opening's last loading step (0x23F090 case 4 runs 13 times)

// The effect timeline (0x23F748's second half): a table of pointers to nine records of 0x60 bytes; the intro's frame equals a record's first word when the record starts, a negative second word ends the intro.
constexpr std::uint32_t kTimelinePointers = 0x3033E8;
constexpr int kSlotCount = 3, kSlotWords = 14;   // the three slots at 0x1E2D090 + 0x38 k; slot 2 is the first 14 words of the save block's prefix (compared), slots 0 and 1 are below it (the pool)
// The slot's words: the flag, the picture's GS word (two words), three shorts counted down (each twice: the count and its start), the picture index, the picture's size, the ratio, the position and its step.
namespace slot_word {
constexpr int kFlag = 0, kPictureLow = 2, kPictureHigh = 3, kFade = 4, kHold = 5, kOut = 6, kIndex = 7, kRatio = 8, kSize = 9, kX = 10, kY = 11, kDx = 12, kDy = 13;
}

// The screen's private words: the game's globals this function and its caller keep (gp - 0x6954, 0x334EA0, 0x334E9C, 0x334BAC, 0x333C24, 0x333C28) and slots 0 and 1. How long its waits last is the services' answer
// (`MenuServices::loader`).
struct Pool {
  std::uint32_t stage;         // the dispatcher's stage: 0 start, 1 loading the entry, 2 running 0x23F090
  std::uint32_t loaderState;   // 0x334EA0: 0x23F090's state
  std::uint32_t frame;         // 0x334E9C: the intro's frame counter
  std::uint32_t step;          // 0x334BAC: case 4's loop counter
  std::uint32_t record;        // 0x333C24: the next timeline record
  std::uint32_t ring;          // 0x333C28: the slot the next record goes into
  std::array<std::uint32_t, (kSlotCount - 1) * kSlotWords> lowSlots;   // 0x1E2D090 to 0x1E2D0FF: slots 0 and 1
};

std::uint32_t* slotWords(MenuKit& kit, Pool& p, int slot) {
  return slot < kSlotCount - 1 ? &p.lowSlots[static_cast<std::size_t>(slot * kSlotWords)] : &kit.state().outside[outside_word::kRecordPrefix];
}

float real(std::uint32_t word) { return std::bit_cast<float>(word); }
std::uint32_t bits(float value) { return std::bit_cast<std::uint32_t>(value); }
std::int16_t lowHalf(std::uint32_t word) { return static_cast<std::int16_t>(word & 0xFFFFu); }
std::int16_t highHalf(std::uint32_t word) { return static_cast<std::int16_t>(word >> 16); }
void setLow(std::uint32_t& word, std::int16_t value) { word = (word & 0xFFFF0000u) | static_cast<std::uint16_t>(value); }
void setHigh(std::uint32_t& word, std::int16_t value) { word = (word & 0x0000FFFFu) | static_cast<std::uint32_t>(static_cast<std::uint16_t>(value)) << 16; }

// The game starts the stream wait (`0x29A630`) and ends it (`0x29A670`); the services own what that does.
void streamWaitStart(MenuKit& kit) { kit.loader(kStreamWaitStart, LoaderFn::StreamWait, {}); }
void streamWaitExit(MenuKit& kit) { kit.loader(kStreamWaitExit, LoaderFn::StreamWait, {}); }

// 0x23F090: the opening's preparation, one step a tick. True when finished.
bool prepareOpening(MenuKit& kit, Pool& p) {
  switch (p.loaderState) {
    case 0:
      streamWaitStart(kit);
      p.frame = 0;
      p.record = 0;
      p.ring = 0;
      for (int slot = 0; slot < kSlotCount; ++slot) slotWords(kit, p, slot)[slot_word::kFlag] = 0;   // the game clears slot 0, 1 (at 0x1E2D0C8) and 2 (0x1E2D100)
      ++p.loaderState;
      break;
    case 1:
      if (kit.loader(kFilePoll, LoaderFn::FileLoad, {0, kOpeningFile, 0}) == 1) ++p.loaderState;
      break;
    case 2:
      kit.sound(kOpeningMusic, SoundFn::MusicStart, {static_cast<std::int32_t>(kFirstTrack), 1});
      ++p.loaderState;
      break;
    case 3:
      if (kit.sound(kMusicReady, SoundFn::MusicReady, {}) != 1) return false;   // the music is not ready: wait a tick
      kit.sound(kMusicFade, SoundFn::MusicFadeStop, {});
      p.step = 0;
      ++p.loaderState;
      break;
    case 4:
      ++p.step;
      if (p.step == kLastStep) {
        p.loaderState = 0;
        return true;
      }
      break;
    default:
      break;
  }
  return false;
}

// One line of the scratch text, the way `0x24A388` draws it: the text at the buffer's address moved on by `offset`, twice (the shadow one unit right and down).
void drawLine(MenuKit& kit, Site plain, Site shadow, std::uint32_t source, int characters, int offset, int y, std::uint32_t colour, std::uint32_t shadowColour) {
  scratchText(kit, plain, kCaptionFont, kCaptionX, y, source, characters, colour, offset);
  scratchText(kit, shadow, kCaptionFont, kCaptionX + 1, y + 1, source, characters, shadowColour, offset);
}

// What the caption block leaves for the packets the trace does not log (0x24A388's last part): whether a character is still being typed, the y of the line the text ended on, and the dialogue's alpha (the fade
// box's ramp takes it down).
struct CaptionState {
  bool typing = false;
  int lineY = kCaptionY;
  int alpha = static_cast<int>(kDialogueAlpha);
  int boxAlpha = 0;   // the fade box's alpha (0 to 255): the box exists from frame 0x14DD
};

// The dialogue block of 0x24A388: the entry whose end is above the frame; its text typed one character every two frames, fading out over the last 30 frames, line by line.
void drawDialogue(MenuKit& kit, std::uint32_t frame, CaptionState& state) {
  const int alpha = state.alpha;
  std::uint32_t entry = 0;
  while (entry < kDialogueEntries && frame >= kit.exeWord(kDialogueTable + entry * kDialogueStride + 4)) ++entry;
  if (entry == kDialogueEntries) return;
  const std::uint32_t at = kDialogueTable + entry * kDialogueStride;
  const int start = static_cast<int>(kit.exeWord(at));
  if (static_cast<int>(frame) < start) return;
  const int duration = static_cast<int>(kit.exeWord(at + 4)) - start, elapsed = static_cast<int>(frame) - start;
  const int faded = duration - static_cast<int>(kDialogueFade) < elapsed ? alpha * (duration - elapsed) / static_cast<int>(kDialogueFade) : alpha;
  const std::uint32_t colour = static_cast<std::uint32_t>(faded) << 24 | 0x707070u, shadowColour = static_cast<std::uint32_t>(faded) << 24 | 0x181818u;
  const std::uint32_t text = kit.exeWord(at + 8), source = exeText(text);
  int length = 0;
  while (kit.exeByte(text + static_cast<std::uint32_t>(length)) != 0) ++length;
  const int typed = std::min(length, elapsed / 2);
  if (elapsed / 2 < length) state.typing = true;
  int y = kCaptionY, offset = 0;
  while (offset < typed) {
    int end = offset;
    while (end < typed && kit.exeByte(text + static_cast<std::uint32_t>(end)) != 10) ++end;
    if (end == typed) {   // the last line: drawn, then measured
      drawLine(kit, kLastShadowless, kLastShadow, source, typed, offset, y, colour, shadowColour);
      scratchTextWidth(kit, kLastWidth, kCaptionFont, source, typed, offset);
      break;
    }
    drawLine(kit, kLineShadowless, kLineShadow, source, typed, offset, y, colour, shadowColour);
    y += kDialogueLine;
    offset = end + 1;
  }
  state.lineY = y;
}

// 0x24A388: the captions of the intro. The first caption (frames below 0x168), the second (600 to 689), the dialogue (the table at 0x304498); the fade box (from 0x14DC) and the blinking cursor are packets the trace
// does not log: they are the `IntroLayers` request's (the caller writes them from what this returns), the box's ramp also sets the dialogue's alpha.
CaptionState drawCaption(MenuKit& kit, std::uint32_t frame) {
  CaptionState state;
  if (frame > kCaptionsEnd) return state;
  if (frame < static_cast<std::uint32_t>(kCaptionEnd)) {
    state.typing = true;
    const int typed = static_cast<int>(frame % kCaptionPeriod) + 3;
    const int characters = (typed >> 2) < kCaptionLength ? (typed >> 2) : kCaptionLength;
    const std::uint32_t source = exeText(kFirstCaptionText);
    scratchText(kit, kCaptionShadowless, kCaptionFont, kCaptionX, kCaptionY, source, characters, kCaptionColour);
    scratchText(kit, kCaptionShadow, kCaptionFont, kCaptionX + 1, kCaptionY + 1, source, characters, kCaptionShadowColour);
    scratchTextWidth(kit, kCaptionWidth, kCaptionFont, source, characters);   // the width moves the later captions' x in the game: none of them is drawn in the same frame
  }
  const std::uint32_t second = frame - kSecondStart;   // unsigned: frames before 600 are far above the length
  if (second < kSecondLength) {
    int length = 0;
    while (kit.exeByte(kSecondText + static_cast<std::uint32_t>(length)) != 0) ++length;
    if (second < kSecondTyped) state.typing = true;
    const int characters = second < kSecondTyped ? static_cast<int>(second >> 2) : length;
    drawLine(kit, kSecondShadowless, kSecondShadow, exeText(kSecondText), characters, 0, kCaptionY, kCaptionColour, kCaptionShadowColour);
    scratchTextWidth(kit, kSecondWidth, kCaptionFont, exeText(kSecondText), characters);
  }
  if (frame > kBoxStart) {
    int ramp = static_cast<int>(frame - kBoxStart);
    if (ramp > static_cast<int>(kBoxRamp)) ramp = 2 * static_cast<int>(kBoxRamp) - ramp;
    state.alpha = (static_cast<int>(kBoxRamp) - ramp) * 0x80 / static_cast<int>(kBoxRamp);   // 0x80 is the full alpha of the GS: the dialogue fades as the box brightens
    state.boxAlpha = ramp * 0xFF / static_cast<int>(kBoxRamp);
  }
  drawDialogue(kit, frame, state);
  return state;
}

// The cursor's alpha at the end of 0x24A388: a box drawn while the frame is below 0x1518. While a character is being typed it blinks every frame at the full alpha; otherwise it is on for the first 20 of every 40
// frames at the dialogue's alpha. 0: no cursor.
int cursorAlpha(const CaptionState& state, std::uint32_t frame) {
  if (frame >= kCursorEnd) return 0;
  if (state.typing) return (frame & 1) != 0 ? 0 : 0x80;
  return frame % kCaptionPeriod < kCaptionPeriod / 2 ? state.alpha : 0;
}

// The record `index` of the timeline table, copied into a slot (0x23F748: the frame equals its first word).
void startRecord(MenuKit& kit, std::uint32_t* slot, std::uint32_t record) {
  const auto longOf = [&](std::uint32_t field) { return static_cast<std::int64_t>(static_cast<std::uint64_t>(kit.exeWord(record + field * 8 + 4)) << 32 | kit.exeWord(record + field * 8)); };
  const auto shortOf = [&](std::uint32_t field) { return static_cast<std::int16_t>(longOf(field)); };
  const auto fixedOf = [&](std::uint32_t field) { return static_cast<float>(longOf(field) * 16); };   // the game shifts the table's positions left by 4 (sixteenths of a unit) before it makes floats of them
  slot[slot_word::kFlag] = 1;
  setLow(slot[slot_word::kFade], shortOf(1));
  setHigh(slot[slot_word::kFade], shortOf(1));
  setLow(slot[slot_word::kHold], shortOf(2));
  setHigh(slot[slot_word::kHold], shortOf(2));
  setLow(slot[slot_word::kOut], shortOf(3));
  setHigh(slot[slot_word::kOut], shortOf(3));
  setLow(slot[slot_word::kIndex], shortOf(4));
  slot[slot_word::kPictureLow] = kit.exeWord(record + 5 * 8);
  slot[slot_word::kPictureHigh] = kit.exeWord(record + 5 * 8 + 4);
  setLow(slot[slot_word::kSize], shortOf(6));
  setHigh(slot[slot_word::kSize], shortOf(7));
  const float x0 = fixedOf(8), x1 = fixedOf(9), y0 = fixedOf(10), y1 = fixedOf(11);
  const float frames = static_cast<float>(static_cast<int>(shortOf(1)) + static_cast<int>(shortOf(2)) + static_cast<int>(shortOf(3)));
  slot[slot_word::kX] = bits(x0);
  slot[slot_word::kY] = bits(y0);
  slot[slot_word::kDx] = bits((x1 - x0) / frames);
  slot[slot_word::kDy] = bits((y1 - y0) / frames);
}

// The slots' counters and ratios, one tick (the loop of 0x23F748 over the three slots and the normalisation). The positions advance after the slots are drawn (`advanceSlots`).
void updateTimeline(MenuKit& kit, Pool& p) {
  for (int i = 0; i < kSlotCount; ++i) {
    std::uint32_t* w = slotWords(kit, p, i);
    w[slot_word::kRatio] = 0;
    if (w[slot_word::kFlag] == 0) continue;
    if (lowHalf(w[slot_word::kFade]) == 0) {
      if (lowHalf(w[slot_word::kHold]) != 0) {
        w[slot_word::kRatio] = bits(1.0f);
        setLow(w[slot_word::kHold], static_cast<std::int16_t>(lowHalf(w[slot_word::kHold]) - 1));
        continue;
      }
      if (lowHalf(w[slot_word::kOut]) == 0) {
        w[slot_word::kFlag] = 0;
        break;   // the game's loop ends here: the slots after this one keep their ratio of the tick before
      }
      const int numerator = lowHalf(w[slot_word::kOut]), denominator = highHalf(w[slot_word::kOut]);
      setLow(w[slot_word::kOut], static_cast<std::int16_t>(numerator - 1));
      w[slot_word::kRatio] = bits(static_cast<float>(numerator) / static_cast<float>(denominator));
    } else {
      const int denominator = highHalf(w[slot_word::kFade]), numerator = denominator - lowHalf(w[slot_word::kFade]);
      setLow(w[slot_word::kFade], static_cast<std::int16_t>(lowHalf(w[slot_word::kFade]) - 1));
      w[slot_word::kRatio] = bits(static_cast<float>(numerator) / static_cast<float>(denominator));
    }
  }
  const auto sumOfRatios = [&] { return (real(slotWords(kit, p, 0)[slot_word::kRatio]) + real(slotWords(kit, p, 1)[slot_word::kRatio])) + real(slotWords(kit, p, 2)[slot_word::kRatio]); };
  if (static_cast<double>(sumOfRatios()) > 1.0) {   // the game does this in doubles (the library's routines); the sum is taken again after each slot is scaled
    for (int i = 0; i < kSlotCount; ++i) {
      std::uint32_t* w = slotWords(kit, p, i);
      w[slot_word::kRatio] = bits(static_cast<float>(static_cast<double>(real(w[slot_word::kRatio])) * (1.0 / static_cast<double>(sumOfRatios()))));
    }
  }
}

// The picture of each live slot, as `0x23FC28` is called with it (the slot's position and ratio, the picture's size and texture word): one `IntroSlot` request a slot, then the positions advance by their steps
// (the game's draw loop adds the step after it draws a slot).
void drawAndAdvanceSlots(MenuKit& kit, Pool& p) {
  for (int i = 0; i < kSlotCount; ++i) {
    std::uint32_t* w = slotWords(kit, p, i);
    if (w[slot_word::kFlag] != 0)
      kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::IntroSlot), kSlotDraw,
                                   {static_cast<std::uint32_t>(lowHalf(w[slot_word::kIndex])), w[slot_word::kRatio], w[slot_word::kX], w[slot_word::kY], static_cast<std::uint32_t>(lowHalf(w[slot_word::kSize])),
                                    static_cast<std::uint32_t>(highHalf(w[slot_word::kSize])), w[slot_word::kPictureLow], w[slot_word::kPictureHigh]});
    w[slot_word::kX] = bits(real(w[slot_word::kX]) + real(w[slot_word::kDx]));
    w[slot_word::kY] = bits(real(w[slot_word::kY]) + real(w[slot_word::kDy]));
  }
}

// The intro's end, by Start or by the timeline: 0x23F748's exit, which stops the music and ends the stream wait. True (the intro is over).
bool leaveOpening(MenuKit& kit, Pool& p) {
  kit.sound(kMusicStop, SoundFn::MusicStop, {});
  streamWaitExit(kit);
  p.loaderState = 0;
  return true;
}

// 0x23F748: one frame of the intro; true when the intro is over (Start was pressed, or the timeline's end record came).
bool runOpening(MenuKit& kit, Pool& p) {
  if ((kit.pads().pad[0].pressed & kStartButton) != 0) return leaveOpening(kit, p);
  const CaptionState caption = drawCaption(kit, p.frame);
  kit::ext::runner::sceneWords(kit, view::kindOf(view::MenuSceneKind::IntroLayers), kLayersScene,
                               {p.frame, static_cast<std::uint32_t>(caption.boxAlpha), static_cast<std::uint32_t>(cursorAlpha(caption, p.frame)), static_cast<std::uint32_t>(caption.lineY)});
  const std::uint32_t record = kit.exeWord(kTimelinePointers + p.record * 4);
  if (record != 0 && kit.exeWord(record) == p.frame && kit.exeWord(record + 4) == 0) {
    if (static_cast<std::int32_t>(kit.exeWord(record + 12)) < 0) return leaveOpening(kit, p);   // the second field is negative: the end record
    startRecord(kit, slotWords(kit, p, static_cast<int>(p.ring)), record);
    p.ring = (p.ring + 1) % kSlotCount;
    ++p.record;
  }
  updateTimeline(kit, p);
  drawAndAdvanceSlots(kit, p);
  ++p.frame;
  return false;
}

}  // namespace

MenuResult stepNewEntryLoad(MenuKit& kit, std::size_t row) {
  Pool p = readPool<Pool>(kit.state(), row);
  std::uint32_t& state = kit.word(word::kState);

  if (state == 0) {
    if (p.stage == 0) p.stage = 1;
    if (p.stage == 1) {
      if (resourceLoad(kit, kResourceLoad, kLoadEntry, kLoadCount, kLoadHeap) == 1) p.stage = 2;
    } else if (p.stage == 2 && prepareOpening(kit, p)) {
      p.stage = 0;
      ++state;
    }
  } else if (state == 1 && runOpening(kit, p)) {
    if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != static_cast<std::int32_t>(kMenuTrack)) kit.sound(kMusicStart, SoundFn::MusicStart, {static_cast<std::int32_t>(kMenuTrack), 0});
    kit.enterScreen(kEnterDifficulty, 0x12, -1, 1);
    kit.word(word::kSelV) = 1;   // the game stores the state word it loaded at 0x24EFF4, which is 1 on this path: the default difficulty row
    kit.word(word::kPrelude) = kPreludeHelpStrip;
    kit.word(word::kSubMode) = 0;
  }
  writePool(kit.state(), row, p);
  return MenuResult{};
}

}  // namespace kamata::ui::menu

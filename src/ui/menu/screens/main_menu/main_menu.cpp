#include "ui/menu/screens/main_menu/main_menu.h"

#include "ui/menu/kit/ext/runner_support.h"
#include "ui/menu/kit/text_ref.h"
#include "ui/menu/screens/main_menu/silhouette_clock.h"
#include "ui/menu/kit/ext/coming_soon_notice.h"
#include "ui/menu/kit/ext/prelude.h"

namespace kamata::ui::menu {

namespace {

// ---- Sites: the addresses the original's calls return to (the trace's `ra`), by function ---------------------------------------------------------------------------------------------------------------------------------
// The dispatcher's case 4.
constexpr int kComingSoonDarkText = 0x8B;   // the colour table's entry of the main menu's own item labels: dark text, for a light picture (screen 0x1E's literal 0x80E0E0E0 is too faint there)
constexpr Site kFadeIn = 0x24F088;
constexpr Site kMusicQuery = 0x24F0D4;
constexpr Site kMusicStart = 0x24F0EC;
constexpr Site kListNav = 0x24F128;
constexpr Site kListConfirm = 0x24F154;
constexpr Site kFadeOut = 0x24F198;
constexpr Site kEnterNewEntry = 0x24F1F8;
// Read from the disassembly (no walk reaches the first four: the row ends when the leaving fade ends, one tick before they are called).
constexpr Site kRefusedCue = 0x24F188;
constexpr Site kEnterStatus = 0x24F1D8;
constexpr Site kEnterVersus = 0x24F228;   // the VS and Load items share one call
constexpr Site kEnterOptions = 0x24F240;
constexpr Site kSilhouetteSetup = 0x24F0CC;   // 0x2360A0 and 0x2364F0 are not logged: scene requests carry the call's site as data
constexpr Site kSilhouette = 0x24F270;

// 0x275E78: the text and sprites.
constexpr Site kTitleColour = 0x276034;
constexpr Site kTitleSprite[4] = {0x276054, 0x276074, 0x276094, 0x2760B4};
constexpr Site kWaveSave8b = 0x276108, kWaveGauge8b = 0x276128, kWaveFadeA8b = 0x276144, kWaveFadeB8b = 0x276150, kWaveColourA8b = 0x276170, kWaveTextA8b = 0x276188, kWaveColourB8b = 0x276198, kWaveTextB8b = 0x2761B0, kWaveRestore8b = 0x2761BC;
constexpr Site kWaveSave8c = 0x2761C8, kWaveGauge8c = 0x2761F0, kWaveFadeA8c = 0x276208, kWaveFadeB8c = 0x276214, kWaveColourA8c = 0x276234, kWaveTextA8c = 0x27624C, kWaveColourB8c = 0x276254, kWaveTextB8c = 0x27626C, kWaveRestore8c = 0x276278;
constexpr Site kShadowSave8c = 0x276284, kShadowSave8d = 0x276290, kShadowGauge8c = 0x2762A8, kShadowFade8c = 0x2762C0, kShadowGauge8d = 0x2762D8, kShadowFade8d = 0x2762F0, kShadowColour8c = 0x2762F8, kShadowColour8d = 0x276304, kShadowText = 0x276320, kShadowRestore8c = 0x27632C, kShadowRestore8d = 0x276338;
constexpr Site kHeaderSave = 0x276350, kHeaderFade = 0x276368, kHeaderWidth = 0x276380, kHeaderColourF8 = 0x276394, kHeaderTextF8 = 0x2763B0, kHeaderColourFb = 0x2763B8, kHeaderTextFb = 0x2763D0, kHeaderColourA = 0x2763D8, kHeaderSpriteWidth = 0x2763F0, kHeaderColourB = 0x2763F8, kHeaderSprite = 0x276418, kHeaderFill = 0x276454;
constexpr Site kSubWidth = 0x276460, kSubColourFc = 0x27646C, kSubText = 0x27648C, kSubColourA = 0x276494, kSubSpriteWidth = 0x2764AC, kSubColourB = 0x2764B4, kSubSprite = 0x2764D4, kSubRestore = 0x2764E0;
constexpr Site kSelColourA = 0x2764F8, kSelSpriteA = 0x276520, kSelColourB = 0x276528, kSelSpriteB = 0x276548, kSelColourC = 0x276550, kSelSpriteC = 0x276570;
constexpr Site kIdleColourA = 0x276580, kIdleSpriteA = 0x2765A8, kIdleColourB = 0x2765B0, kIdleSpriteB = 0x2765D0, kIdleColourC = 0x2765D8, kIdleSpriteC = 0x2765F8;
constexpr Site kCursorColour = 0x276624, kCursorSprite = 0x276644;
constexpr Site kDrawState = 0x276024;
constexpr Site kTailPacket = 0x276700;   // the packet the function writes inline is kicked at this return address

// 0x276738 and 0x275AA8: the lattice.
constexpr Site kLatticeCall = 0x27685C;
constexpr Site kLatticeEndDrawState = 0x24F278;   // a tail call: it keeps the dispatcher's return address
constexpr Site kLatticeColour = 0x275B34;
constexpr Site kLineColourA0 = 0x276868, kLineColourA1 = 0x276874, kLineColourB0 = 0x2768A0, kLineColourB1 = 0x2768AC;
constexpr Site kLinePacketA = 0x276898, kLinePacketB = 0x2768CC;

// ---- The game's numbers -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------
constexpr std::uint32_t kWelcomeTextBase = 0x32D478;     // the welcome text's table: 20 entries of 56 bytes, copied to the stack by the game
constexpr std::uint32_t kWelcomeEntrySize = 56;
constexpr std::uint32_t kTitleText = 0x32D8D8;           // two strings in the executable
constexpr std::uint32_t kSubTitleText = 0x32D8E8;
constexpr std::uint32_t kInitialText = 0x3340B8;
constexpr std::uint32_t kLabelFunction = 0x275E78;       // the five item labels are built from immediates in this function's code
constexpr std::uint32_t kDimRect = 0x1D6AC80;
constexpr int kWaveCount = 20;
constexpr int kCounterWrap = 0x640;
constexpr std::uint16_t kScreenSceneSilhouette = view::kindOf(view::MenuSceneKind::Silhouette);   // the registry's kinds (view/menu_scene_kinds.h)
constexpr std::uint32_t kSubModeFadeIn = 0, kSubModeWait = 1, kSubModeFadeOut = 2;

int asInt(std::uint32_t v) { return static_cast<std::int32_t>(v); }

// The scene: the dispatcher calls the setup (`0x2360A0`) once, on the fade-in's first step, and the silhouette (`0x2364F0`) each tick after the lettering. Neither draws through a logged primitive, so both are requests.
// The viewer's own state (its motion, track frame and ticks: silhouette_clock.h) is the screen's pool; the set-up starts it from the menu's frame counter, which the dispatcher has stepped this tick.
static_assert(std::tuple_size_v<decltype(KitTables::silhouetteFrames)> == kSilhouetteMotions);
// The screen's pool: the silhouette's clock and Kamata's VS notice (kit/ext/coming_soon_notice.h, not the game's).
struct MainMenuPool {
  SilhouetteClock silhouette;
  ComingSoonNotice notice;
};
constexpr std::uint32_t kItemVs = 2;

void silhouetteSetup(MenuKit& kit, std::size_t row) {
  kit.sceneRequest(view::kindOf(view::MenuSceneKind::SilhouetteSetup), kSilhouetteSetup);
  MainMenuPool pool = readPool<MainMenuPool>(kit.state(), row);
  pool.silhouette = startSilhouette(kit.word(word::kFrame));
  writePool(kit.state(), row, pool);
}
void silhouetteDraw(MenuKit& kit, std::size_t row) {
  MainMenuPool pool = readPool<MainMenuPool>(kit.state(), row);
  const SilhouetteTick tick = stepSilhouette(pool.silhouette, kit.context().tables.silhouetteFrames);
  writePool(kit.state(), row, pool);
  kit::ext::runner::sceneWords(kit, kScreenSceneSilhouette, kSilhouette, {tick.motion, tick.frame, tick.ticks, static_cast<std::uint32_t>(tick.fade)});
}

// The wave's fade of one letter: the gauge's value, as the alpha step the colour entry is lowered by.
int waveStep(MenuKit& kit, Site site, int position) { return static_cast<int>(127.0f - kit.gaugeEased(site, position, 0x14, 0x46, 0x78, 0x7F)); }

}  // namespace

// 0x275E78
namespace {

void drawLettering(MenuKit& kit) {
  std::uint32_t& counter = kit.word(word::kCounter);
  counter = counter == static_cast<std::uint32_t>(kCounterWrap) ? 0 : counter + 1;
  kit.drawState(kDrawState, {1, 6, 0x40, 1, 0, 0, 1, 2});

  const std::uint32_t titleColour = kit.colour(kTitleColour, 0xFB);
  kit.sprite(kTitleSprite[0], 0xA5, 0x1E2, 0x3E, 0xFFFFFF, 1, titleColour);
  kit.sprite(kTitleSprite[1], 0xA5, 0x1E4, 0x40, 0xFFFFFF, 1, 0x80000000u);
  kit.sprite(kTitleSprite[2], 0xA2, 0x220, 0x19, 0xFFFFFF, 1, 0x60000000u);
  kit.sprite(kTitleSprite[3], 0xA2, 0x220, 0x52, 0xFFFFFF, 1, 0x60000000u);

  for (int i = 0; i < kWaveCount; ++i) {
    const int y = (i * 13 + 0x1C0) * 8 - asInt(counter) * 2;
    const int position = (y >> 3) - 0x148;
    const std::uint32_t welcome = stackCopyOfExeText(kWelcomeTextBase + static_cast<std::uint32_t>(i) * kWelcomeEntrySize);

    if (static_cast<std::uint32_t>(i - 4) < 0xE && i % 3 == 1) {
      const std::uint32_t label = inlineLabel(kLabelFunction, static_cast<std::uint32_t>(i / 3));
      kit.colourSave(kWaveSave8b, 0, 0x8B);
      const int step = waveStep(kit, kWaveGauge8b, position);
      kit.colourFade(kWaveFadeA8b, 0x8B, step);
      kit.colourFade(kWaveFadeB8b, 0x8B, 0x3C);
      kit.text(kWaveTextA8b, 0x69, 0xE0, y - 6, label, kit.colour(kWaveColourA8b, 0x8B));
      kit.text(kWaveTextB8b, 0x69, 0xE0, y + 6, label, kit.colour(kWaveColourB8b, 0x8B));
      kit.colourRestore(kWaveRestore8b, 0, 0x8B);
    }

    kit.colourSave(kWaveSave8c, 0, 0x8C);
    const int step = waveStep(kit, kWaveGauge8c, position);
    kit.colourFade(kWaveFadeA8c, 0x8C, step);
    kit.colourFade(kWaveFadeB8c, 0x8C, 0x3C);
    kit.text(kWaveTextA8c, 0x69, 0xE0, y - 6, welcome, kit.colour(kWaveColourA8c, 0x8C));
    kit.text(kWaveTextB8c, 0x69, 0xE0, y + 6, welcome, kit.colour(kWaveColourB8c, 0x8C));
    kit.colourRestore(kWaveRestore8c, 0, 0x8C);

    kit.colourSave(kShadowSave8c, 0, 0x8C);
    kit.colourSave(kShadowSave8d, 1, 0x8D);
    const int stepC = waveStep(kit, kShadowGauge8c, position);
    kit.colourFade(kShadowFade8c, 0x8C, stepC);
    const int stepD = waveStep(kit, kShadowGauge8d, position);
    kit.colourFade(kShadowFade8d, 0x8D, stepD);
    const std::uint32_t shadow = kit.colour(kShadowColour8c, 0x8C);
    const std::uint32_t front = kit.colour(kShadowColour8d, 0x8D);
    kit.textShadow(kShadowText, 0x69, 0xE0, y, welcome, shadow, front);
    kit.colourRestore(kShadowRestore8c, 0, 0x8C);
    kit.colourRestore(kShadowRestore8d, 1, 0x8D);
  }

  // The header strip: the two lines of text and the plates behind them.
  kit.colourSave(kHeaderSave, 0, 0xF6);
  kit.colourFade(kHeaderFade, 0xF6, 0x40);
  int width = kit.textWidth(kHeaderWidth, 2, exeText(kTitleText));
  kit.text(kHeaderTextF8, 2, 0x14, 0xD, exeText(kInitialText), kit.colour(kHeaderColourF8, 0xF8));
  kit.text(kHeaderTextFb, 2, 0x14, 0xD, exeText(kTitleText), kit.colour(kHeaderColourFb, 0xFB));
  kit.spriteWidth(kHeaderSpriteWidth, 0x55, 8, 10, 0xA0, kit.colour(kHeaderColourA, 0xF6));
  kit.sprite(kHeaderSprite, 0x59, width + 0x14, 10, 0xFFFFFF, 1, kit.colour(kHeaderColourB, 0xF6));
  kit.fill(kHeaderFill, kDimRect, 0xA7, 10, width - 0x94, 0x15, 0x40000000u, 0xFFFFFF, 1);
  width = kit.textWidth(kSubWidth, 6, exeText(kSubTitleText));
  kit.text(kSubText, 6, 0x5A, 0x28, exeText(kSubTitleText), kit.colour(kSubColourFc, 0xFC));
  kit.spriteWidth(kSubSpriteWidth, 0x53, 0x4E, 0x24, width + 0xC, kit.colour(kSubColourA, 0xF6));
  kit.sprite(kSubSprite, 0x57, width + 0x5A, 0x24, 0xFFFFFF, 1, kit.colour(kSubColourB, 0xF6));
  kit.colourRestore(kSubRestore, 0, 0xF6);

  // The five items and the cursor.
  const int selected = asInt(kit.word(word::kSelV));
  int y = 0x96;
  for (int item = 0; item < 5; ++item) {
    if (item == selected) {
      kit.sprite(kSelSpriteA, item + 0x97, 0, y, 0xFFFFFF, 1, kit.colour(kSelColourA, 0xFB));
      kit.sprite(kSelSpriteB, item + 0x97, 2, y + 2, 0xFFFFFF, 1, kit.colour(kSelColourB, 0xF6));
      kit.sprite(kSelSpriteC, 0xA3, 0x210, y - 0x16, 0xFFFFFF, 1, kit.colour(kSelColourC, 0xF8));
    } else {
      kit.sprite(kIdleSpriteA, item + 0x9D, 500, y + 3, 0xFFFFFF, 1, kit.colour(kIdleColourA, 0xFB));
      kit.sprite(kIdleSpriteB, item + 0x9D, 0x1F6, y + 5, 0xFFFFFF, 1, kit.colour(kIdleColourB, 0xF6));
      kit.sprite(kIdleSpriteC, 0xA3, 0x210, y - 0x16, 0xFFFFFF, 1, kit.colour(kIdleColourC, 0xF6));
    }
    y += 0x3C;
  }
  kit.sprite(kCursorSprite, 0xA4, 0x210, selected * 0x3C + 0x80, 0xFFFFFF, 1, kit.colour(kCursorColour, 0xF6));
  kit.directPacket(kTailPacket, 1, {0x15, 0xA0000, 0, 0});
}

// 0x276738: the lattice, then the scan lines.
void drawLattice(MenuKit& kit) {
  kit.dotLattice(kLatticeCall);          // 0x275AA8, which fetches one colour inside
  kit.colour(kLatticeColour, 0x7D);
  for (int line = 0; line < 0x1C0; line += 4) {
    const std::uint32_t a0 = kit.colour(kLineColourA0, 0x7F);
    const std::uint32_t a1 = kit.colour(kLineColourA1, 0x7F);
    kit.linePacket(kLinePacketA, 0, line, 0x280, line, a0, a1, 1);
    const std::uint32_t b0 = kit.colour(kLineColourB0, 0x7E);
    const std::uint32_t b1 = kit.colour(kLineColourB1, 0x7E);
    kit.linePacket(kLinePacketB, 0, line + 2, 0x280, line + 2, b0, b1, 1);
  }
  kit.drawState(kLatticeEndDrawState, {1, 6, 0x40, 1, 0, 0, 1, 2});
}

}  // namespace

MenuResult stepMainMenu(MenuKit& kit, std::size_t row) {   // the screen's words are the block's; its pool holds the silhouette's clock
  std::uint32_t& subMode = kit.word(word::kSubMode);
  std::uint32_t& selection = kit.word(word::kSelV);
  const bool noticeUp = readPool<MainMenuPool>(kit.state(), row).notice.open != 0;   // Kamata's VS notice: the list is not polled while it is up

  if (!noticeUp && subMode == kSubModeFadeIn) {
    const int fade = kit.fadeInStep(kFadeIn);
    if (fade == 1) {
      subMode = kSubModeWait;
    } else if (fade == 2) {
      silhouetteSetup(kit, row);
      kit.word(word::kCounter) = 0;
      if (kit.sound(kMusicQuery, SoundFn::MusicQuery, {}) != 4) kit.sound(kMusicStart, SoundFn::MusicStart, {4, 0});
      if (entryExists(kit.record())) selection = 1;
    }
  }
  if (!noticeUp && subMode == kSubModeWait && kit.listNav(kListNav, 5, 0, 0, 0)) kit.word(word::kTimer24) = 0;

  bool leaving = !noticeUp && (subMode == kSubModeFadeOut || (subMode == kSubModeWait && kit.listConfirm(kListConfirm, 0) != 0));
  if (leaving && subMode == kSubModeWait && selection == kItemVs) {   // the first version leaves VS out (D2009): a notice over the menu instead of the fade and screen 0x0D
    MainMenuPool pool = readPool<MainMenuPool>(kit.state(), row);
    openComingSoon(pool.notice);
    writePool(kit.state(), row, pool);
    leaving = false;
  }
  if (leaving) {
    if (!entryExists(kit.record()) && selection == 1) {
      kit.sound(kRefusedCue, SoundFn::Cue, {0x235, 0xFFFF, 3});
      selection = 0;
    } else if (!kit.fadeOutStep(kFadeOut)) {
      subMode = kSubModeFadeOut;
    } else {
      switch (selection) {
        case 0:
          kit.enterScreen(kEnterNewEntry, 0x11, 3, 1);
          kit.word(word::kCounter) = static_cast<std::uint32_t>(-0x3C);
          kit.word(word::kPrelude) = kPreludeNone;
          subMode = kSubModeFadeIn;
          break;
        case 1:
          kit.enterScreen(kEnterStatus, 0x14, 3, 1);
          kit.word(word::kPrelude) = kPreludeHelpStrip;
          break;
        case 3:
          kit.enterScreen(kEnterVersus, 0xC, -1, 1);
          break;
        case 4:
          kit.enterScreen(kEnterOptions, 5, -1, 1);
          kit.word(word::kReturnFlag) = 2;
          kit.word(word::kPrelude) = kPreludeNone;
          break;
        default:
          break;
      }
    }
  }

  drawLettering(kit);
  silhouetteDraw(kit, row);
  drawLattice(kit);
  MainMenuPool pool = readPool<MainMenuPool>(kit.state(), row);
  if (pool.notice.open != 0) {
    stepComingSoon(kit, pool.notice, "VS MODE", kComingSoonDarkText);
    writePool(kit.state(), row, pool);
  }
  return MenuResult{};
}

}  // namespace kamata::ui::menu

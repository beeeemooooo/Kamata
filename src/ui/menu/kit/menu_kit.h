#pragma once
// The kit: one function per primitive of the game's menu drawing and shared helpers (docs/behaviour/menus.md 4, docs/K8_PLAN.md 3.1). A screen's machine calls them where the original's code makes the calls; each
// appends the call to the frame (K2) with the call's site, and does the primitive's arithmetic where a later step uses a result (the colour table, the gauge, the text width, the list cursor, the fades). A primitive that calls
// others inside the game appends those too, with the original's inner call sites, in the original's order. Sounds, random draws and the loader's polls go through `MenuServices` (K3). Nothing here keeps state: what
// persists is in `MenuState`.
//
// Where a call lives: `MenuKit` below holds the colour table, the gauge, text, sprites, fills, the fades, the list helpers, entering a screen, sound and loader calls, the picture and the button-hint strip. Added by
// U1a under `kit/ext/` and kept there while the screens that use them are in flight (free functions over `MenuKit&`, building their call through `MenuKit::append`):
//   ext/draw_primitives.h  gradientLine (0x259920), letters3d (0x259420), arrow (0x274810), hintSet (0x2C09A8, the strip's wanted set)
//   ext/resource_load.h    resourceLoad (0x274120, the loader poll), scratchText and scratchTextWidth (text from the scratchpad)
//   ext/prelude.h          drawPrelude (the dispatcher's prelude word, cases 1 to 4: the picture, the help-strip packet, the profile strip)
//   ext/u1b_primitives.h   (U1b's, kit::ext::u1b) bufferText (format records of the text pool), menuBackdrop, pictureRequest
// The strip's own sources are `kit/hint_strip.cpp` (not in ext).
#include <array>
#include <cstdint>
#include <initializer_list>
#include <unordered_map>
#include <vector>

#include "career/record.h"
#include "core/live_pad_setups.h"
#include "career/save_store.h"
#include "career/slot_scan.h"
#include "ui/menu/kit/menu_pads.h"
#include "ui/menu/kit/menu_services.h"
#include "ui/menu/kit/menu_state.h"
#include "view/menu_calls.h"
#include "view/menu_scene_kinds.h"

namespace kamata::ui::menu {

namespace kit::ext::exe {
struct ExeTables;
}

// The font's text width, which positions what follows a string (`0x250788`): it reads the string and the font's advances, both from the user's executable. Production reads them from its own readers; the test
// module from the executable by address.
class TextMetrics {
 public:
  virtual ~TextMetrics() = default;
  virtual std::int32_t width(std::uint32_t font, std::uint32_t textRef) const = 0;
};

// The text bank the information line reads (the game's text archive file, loaded into RAM at the pointer word `0x335014`): a count of texts and, per text id, a string of 16-bit codes that ends with 0. The bank is the
// user's own data (production: a reader of the archive, request docs/status/k8/requests/k5-text-bank.md; the test module: the trace's block). `half` is 0 past the end of a text and for an id the bank does not hold.
class TextBank {
 public:
  virtual ~TextBank() = default;
  virtual std::uint32_t count() const = 0;
  virtual std::uint16_t half(std::uint32_t id, std::uint32_t index) const = 0;
};

// The tables the kit reads (the game keeps them in its executable or archive): the gauge's 20 steps with the divisor of its interpolation, the text metrics and the hint strip's sprite ids.
struct KitTables {
  std::array<std::int32_t, 20> gauge{};
  float gaugeDivisor = 0.0f;   // the divisor of the interpolation (a constant of the game's code): the reader of the tables sets it
  const TextMetrics* metrics = nullptr;
  // The strip's sprite ids: the game's table at 0x316B00, two rows of nine words (row 0 while the flow's handler word is 0x50001, else row 1). Read from the user's executable (a request for the assets lane asks for a
  // reader in `src/assets/menu`: docs/status/k8/requests/k3-hint-sprite-table.md); the test module reads it by address.
  std::array<std::array<std::uint32_t, 9>, 2> hintSprites{};
  // The profile strip's 3D-letter advances (`0x2596B8`): the game's float table at 0x309134 (95 floats a font; the strip uses font 0) indexed by the character minus 0x21 as a signed byte, kept here by that byte's
  // value (so a terminator reads the entry 33 floats before the table, as the game does), and the letters' scale (the float at 0x33370C).
  std::array<float, 256> profileAdvance{};
  float profileScale = 0.0f;
  // The tables of the user's executable that single screens read (kit/ext/exe_tables.h: the name entry's keyboard and presets, the status report's car table, the new record's defaults); null where no reader ran.
  const kit::ext::exe::ExeTables* exe = nullptr;
  // The text bank of the information line; null where no reader ran (the line then draws nothing and changes nothing).
  const TextBank* textBank = nullptr;
  // K8 U6: the camera path's point count of each course card scene (`assets::CourseCardScene`, slot course + 7 * reverse): what the card's loader `0x27DA68` installs as `0x334D44`, the ring the card's
  // camera turns round. Read from the user's disc by the host; 0 where no reader ran (the camera then stays where it starts). The walks leave it 0: the test module may not use the product's readers, and
  // they do not compare the camera's scene words.
  std::array<std::uint32_t, view::kCourseCardScenes> courseCardPoints{};
  // K8 U6: each scene's visibility rows' first two bytes (the near cut and the fade the card's view eases toward, `0x27E0B8`) and the camera points a row covers. Read by the host with the points; empty where
  // no reader ran (the eased values then stay where they are).
  struct CourseCardRows {
    std::uint32_t pointsPerRow = 0;
    std::vector<std::array<std::uint8_t, 2>> cutAndFade;
  };
  std::array<CourseCardRows, view::kCourseCardScenes> courseCardRows{};
  // The main menu's silhouette: each of the five motions' frame count (the figure pack's rotation tracks, sections 5 to 9: the count `0x2302C8` stores at work + 0xA750 and the frame wraps at). Read from the
  // user's disc by the host; 0 where no reader ran (the clock then wraps every tick and the figure's fade stays 0, main_menu/silhouette_clock.h). The walks leave them 0: they do not compare the scene's words.
  std::array<std::uint32_t, view::silhouette_word::kMotions> silhouetteFrames{};
};

// The count per (primitive, site) within a tick, which makes K2's `index`. Reset at the start of each tick.
class CallRecorder {
 public:
  void reset() { counts_.clear(); }
  std::uint16_t next(view::MenuPrimitive primitive, Site site) {
    return counts_[(static_cast<std::uint64_t>(primitive) << 32) | site]++;
  }

 private:
  std::unordered_map<std::uint64_t, std::uint16_t> counts_;
};

// Whether the record holds an entry: its long name is not empty (the game's `0x2D6844(0x1E2D160) != 0`), so Continue is possible.
inline bool entryExists(const career::Record& record) { return record.name_long[0] != 0; }

// Whether the card holds a save: any of its slots is not empty (an unreadable file counts, as the load screen's listing counts it). The menus' loader (`0x24C838`, the state that calls the card scan `0x2AB070`)
// puts the main menu's cursor on Load (item 3) when the scan finds files and on New Entry (item 0) when it finds none (observed: W7, whose card holds a save, starts on Load; the walks with no card start on item 0).
// Kamata's career file is the card; a null store is a card with nothing on it.
// (The game's folder counts, with a save in it or made empty: the listing finds its files either way, D1642.)
inline bool cardHoldsSave(const career::SaveStore* store) { return store != nullptr && store->hasFolder(); }

struct MenuContext {
  view::MenuCallFrame& frame;
  MenuServices& services;
  const KitTables& tables;
  CallRecorder& calls;
  career::Record& record;   // the one record the host owns and lends
  // Contract K1 (additive, K8 K4): the player's saved careers, for the screens that write a save (the name entry's YES path) or list the card (`load_game`, `memory_card`). Null where no store is lent: a screen then
  // behaves as if nothing could be saved.
  career::SaveStore* store = nullptr;
  // Contract K1 (additive, K8 K5): the two pads' live configuration (the 0xB8 bytes at `0x1DBFAF0`: the game's pad set-up), which the menus' first tick copies into the record (`0x27A1A8`). The host lends it; null
  // leaves the record's pad configuration as it is. K8 U4d: the controller pages write it back (the game's pages edit the memory itself), so the lend is mutable: the host keeps the set-up and its races read it.
  core::LivePadSetups* livePadConfig = nullptr;
  // Contract K1 (additive, D2009): the card in port 1, which the VS players' load reads (player 2's LOAD: `0x2B03A8(2)`). `store` is port 0's. Null: no card in port 1 (the listing finds nothing).
  career::SaveStore* storePort1 = nullptr;
};

// The card of a port (0 or 1): `MenuContext::store` or `storePort1`.
inline career::SaveStore* storeOf(const MenuContext& context, std::uint32_t port) { return port == 0 ? context.store : context.storePort1; }

class MenuKit {
 public:
  MenuKit(MenuState& state, const MenuPads& pads, MenuContext& context) : state_(state), pads_(pads), context_(context) {}

  // The colour table. `colour` returns the entry's word (byte 0 low); `colourFade` lowers the entry's alpha by `step`, clamped to 0..255.
  std::uint32_t colour(Site site, int id);
  void colourSave(Site site, int slot, int id);
  void colourRestore(Site site, int slot, int id);
  void colourFade(Site site, int id, int step);

  // The alpha gauge `0x2583F0` and its eased form `0x2585D8` (which calls it at 0x258630).
  float gauge(Site site, int value, int maximum, int scale);
  float gaugeEased(Site site, int value, int a, int b, int c, int scale);

  // Text, from a tagged word (view::text_ref).
  void text(Site site, int font, int x, int y, std::uint32_t textRef, std::uint32_t colour);
  void textShadow(Site site, int font, int x, int y, std::uint32_t textRef, std::uint32_t shadowColour, std::uint32_t colour);
  int textWidth(Site site, int font, std::uint32_t textRef);

  // Sprites and fills.
  // `0x24C0D8(sprite, x, y, depth, flag, colour)`.
  void sprite(Site site, int id, int x, int y, std::uint32_t depth, int flag, std::uint32_t colour);
  void spriteWidth(Site site, int id, int x, int y, int width, std::uint32_t colour);
  void fill(Site site, std::uint32_t rectAddress, int x, int y, int width, int height, std::uint32_t colour, std::uint32_t tint, int flag);

  // The two fades: each steps its counter, fills the screen with the alpha and says whether it is done (see `0x259EF0`: 1 done, 2 on the first step, else 0; `0x259E30`: true when it reaches 0x80).
  int fadeInStep(Site site);
  bool fadeOutStep(Site site);

  // The uncompared drawing: the GS state (`0x258080`) and a gradient line packet.
  void drawState(Site site, std::initializer_list<std::uint32_t> values);
  void linePacket(Site site, int x0, int y0, int x1, int y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint);

  // More uncompared drawing: a packet a screen writes itself (a kind and up to four values for the builder), the main menu's dot lattice, and a request for a 3D scene (K6: placeholder fields).
  void directPacket(Site site, std::uint32_t kind, std::array<std::uint32_t, view::kMenuCallExtra> values);
  void dotLattice(Site site);
  void sceneRequest(std::uint16_t kind, Site site);

  // The list helpers: the cursor (`0x24D460`), the decision and cancel words (`0x24D3C0`, `0x24D410`) with their cues, and entering a screen (`0x24D388`).
  bool listNav(Site site, int count, int axis, int pad, int sound);
  std::uint16_t listConfirm(Site site, int pad);
  std::uint16_t listCancel(Site site, int pad);
  void enterScreen(Site site, int screen, int group, int reset);

  // The sound and random services at a site, and the loader's polls (K3: `LoaderFn`).
  std::int32_t sound(Site site, SoundFn fn, std::initializer_list<std::int32_t> args);
  std::int32_t loader(Site site, LoaderFn fn, std::initializer_list<std::int32_t> args);

  // The picture the dispatcher draws before a screen with a prelude word (`0x24C5A8`, sites inside it): the button-hint strip (`hintStrip`), then the backdrop sprite. The strip's set is the screen's `hintSet(...)`
  // (kit/ext/draw_primitives.h, `0x2C09A8`); a screen never draws the strip itself.
  void picture();
  // K8 R7: the flow's handler is a race-side one (not the menus' 0x50001, and lent: 0 is a test's kit): the kit then records the game's texture sends (`0x21F980`) the layer builder reads (docs/status/k8/r7.md 2).
  bool raceSide() const;
  // The button-hint strip `0x2C09B8` (kit/hint_strip.cpp): steps its fade, draws the glyphs, labels and separator lines of the set on screen. Called by `picture` only; public for the unit test and for the callers of the
  // game's other pictures (`0x26B3B0` and its neighbours).
  void hintStrip();
  // The step of the whole animation table (`0x2B6AC0`) steps the strip's entry 0 as well: the race side's step of its own entry (`race::animationStep`) calls this.
  void hintStripTableStep();
  // True once the strip has run in this tick (a kit lives one tick): the strip calls `0x2B6AC0` on every path (jal at 0x2C0AF4), so the whole animation table moved, which the strip does not model for the
  // other entries. The pause keeps its entry 5 in its own pool and advances it when this is set (register D1771, extended).
  bool stripRanThisTick() const { return stripRan_; }
  // The status report's two primitives (kit/status_primitives.cpp). `textFaded` is `0x276A18(font, x, y, colour id, alpha)`: the text in the shared buffer (`text` is the pool word of what it holds) drawn through a
  // lowered alpha of one colour entry; it saves the entry in slot 0, lowers its alpha, fetches it, draws and restores it (a tail call, so with the caller's `site`). `tiledBackdrop` is `0x290350`, shared by
  // `0x24D978`, `0x28F580` and `0x280920`: 112 gradient lines from colour 0x80, one fill from 0x81 and 10 by 8 dim sprites cycling with the frame counter; its call sites are its own.
  // The game's tables by address (kit/ext/exe_tables.h, `ExeReader`): a word, an unsigned halfword, a byte and a float of the executable's image at a RAM address of the game; 0 where no reader is wired.
  // A table of pointers to strings is read with `exeWord` and the pointer used as the executable text reference (`exeText`).
  std::uint32_t exeWord(std::uint32_t address) const;
  std::uint32_t exeHalf(std::uint32_t address) const;
  std::uint32_t exeByte(std::uint32_t address) const;
  float exeReal(std::uint32_t address) const;
  void textFaded(Site site, int font, int x, int y, std::uint32_t text, int colourId, int alpha);
  void tiledBackdrop();
  // The player's profile strip `0x274588` (prelude cases 3 and 4, kit/profile_strip.cpp): the name in 3D letters, "no.NN", three team-colour lines and the distance driven, from the record. Called by the prelude.
  void profileStrip();
  // `0x2596B8(name, 0)`: the half width of a name in the 3D letters' own advance, negated (the strip and the status report's car panel centre their letters with it). `length` characters, then the terminator.
  float lettersHalfWidth(const std::uint8_t* name, std::size_t length, float scale) const;   // `scale`: the letters' scale (the cursor block's third float)
  // The information box's typed line `0x250F28(text id)` (kit/info_line.cpp), called by the prelude (words 2 and 4) and by the screens that draw their own box: it expands the text into the glyph buffer, types it a
  // glyph per 16 counts and makes one `InfoGlyph` call (`0x2508A8`) per glyph typed. `site` is the call's own (`0x24EFAC` in the prelude).
  void infoLine(Site site, std::uint32_t textId);
  // `0x250848(block)`: the screen's layout block, which is also the text bank the information line reads (the game stores the pointer at gp - 0x565C, relocates the block's entries and restarts the line:
  // `0x1E30AD0` = 0). `pointer` is the block's address as the loader gave it (a host value; the trace holds it in a block of 4 bytes where a row needs it).
  void layoutBlock(Site site, std::uint32_t pointer);
  // What the menus' loader `0x24C838` does to the information line and the hint strip when it has loaded (its `0x250848` call on the layout entry restarts the line, `info.state` = 0, and the strip is left as the
  // menu reset leaves it), and puts its handle in the round models' word `0x1E30880`: the runner's leave applies it when the poll answers done [observed: k8-end-c, tick 20488; the line and strip are then as the status report's first tick finds them].
  void loaderResets();
  // What a screen does with a text of more than one page: when the page just typed ends with its end code (`0x1E30AD6` is 1) the next page is wanted (`0x1E30AD4` + 1). True when it turned.
  bool infoNextPage();
  // The pad port the strip reads the controller type of (`0x2C0998`), taken up when the strip's fade reaches its middle.
  void hintPort(int port);

  // What the kit's helpers append and what the free functions of kit/ext append: one call of a primitive as the game makes it, `ints` in the original's order (the trace's), `intCount` what the decompile says it takes.
  view::MenuCall& append(view::MenuPrimitive primitive, Site site, std::initializer_list<std::uint32_t> ints);

  MenuState& state() { return state_; }
  const MenuPads& pads() const { return pads_; }
  MenuContext& context() { return context_; }
  const MenuContext& context() const { return context_; }
  // The career record the screens read and write.
  career::Record& record() { return context_.record; }
  std::uint32_t& word(std::size_t index) { return state_.block[index]; }

 private:
  // The colour table's word of `id` (the table's 256, then the words past it, `KitState::pastTable`), null beyond both.
  std::uint32_t* colourWord(int id);

  MenuState& state_;
  const MenuPads& pads_;
  MenuContext& context_;
  bool stripRan_ = false;   // see `stripRanThisTick`
};

}  // namespace kamata::ui::menu

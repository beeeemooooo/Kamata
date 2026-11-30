#pragma once
// The tables the menus' kit reads (`ui::menu::KitTables`) and the text the menus draw, from the user's executable (K8 H0; docs/K8_PLAN.md 3.3 decision 11: no string and no table of the game is in the source).
//
// `assets::readMenuTables` (K8 R2) reads the kit's own tables from the executable at the addresses of the release row: the gauge's 20 steps and its divisor, the button-hint strip's sprite ids, the 3D letters'
// advances and scale, the text routine's advance and narrow-mode tables (which give a string's width), the name entry's keyboard and names, the presets, the car rows and the spinner. This file copies them into
// the kit's own types (`assets` cannot include `ui`); it holds no address of the executable's tables itself (K8 H2, closes register row D1393).
//
// Text: a string argument of a menu call is a tagged word (`view::text_ref`): an address of the executable, an inline literal of a function's code, or runtime text of the frame's pool, which is either plain or
// a format record of the kit (`bufferText`: kind 1, a format string and arguments; `joinText`: kind 2, parts). The kit's `TextMetrics` needs a string's width while the tick runs; the layer builder needs the
// words. Both are made here from the frame's pool (K2 does not carry the records' meaning: register D1343, the test module evaluates them the same way).
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/executable_image.h"
#include "assets/menu/menu_tables.h"
#include "assets/release.h"
#include "core/outcome.h"
#include "render/menu/menu_layer.h"
#include "ui/menu/kit/ext/exe_tables.h"
#include "ui/menu/kit/menu_kit.h"
#include "view/menu_calls.h"

namespace kamata::host {

// The kit's reader of the executable by the game's address (`ui::menu::kit::ext::exe::ExeReader`): the tables a screen reads by address and stride (the runner's courses, captions, music and sound entries). A read the image
// cannot answer returns 0 and is counted (`misses`): the first is a run that is showing something wrong. Reads only; no game code is run (H1, docs/status/k8/h1.md).
class ImageExeReader final : public ui::menu::kit::ext::exe::ExeReader {
 public:
  explicit ImageExeReader(const assets::ExecutableImage& image) : image_(image) {}
  std::uint8_t byte(std::uint32_t address) const override;
  std::uint16_t half(std::uint32_t address) const override;
  std::uint32_t word(std::uint32_t address) const override;
  float real(std::uint32_t address) const override;
  int misses() const { return misses_; }
  std::uint32_t firstMiss() const { return firstMiss_; }   // the address of the first read the image could not answer

 private:
  void missed(std::uint32_t address) const {
    if (misses_++ == 0) firstMiss_ = address;
  }
  const assets::ExecutableImage& image_;
  mutable int misses_ = 0;
  mutable std::uint32_t firstMiss_ = 0;
};

class MenuTables final : public ui::menu::TextMetrics {
 public:
  // The tables from `image` (which outlives this) at the addresses of `release.menu.tables`, through `assets::readMenuTables`. Fails, saying which address, when the executable does not hold one.
  static core::Outcome<std::unique_ptr<MenuTables>> make(const assets::ExecutableImage& image, const assets::ReleaseInfo& release);

  MenuTables(const MenuTables&) = delete;   // the kit's tables point at this object
  MenuTables& operator=(const MenuTables&) = delete;
  const ui::menu::KitTables& kit() const { return kit_; }
  // The text bank of the information line (null: the line draws nothing). The bank must outlive this; the data that owns both makes the bank after the tables.
  void useTextBank(const ui::menu::TextBank* bank) { kit_.textBank = bank; }
  // The tables of the executable the screens read (the name entry's keyboard, names and presets, the status report's car table); the new record's defaults are set by `useRecordDefaults` (K8 C3).
  const ui::menu::kit::ext::exe::ExeTables& exe() const { return exe_; }
  void useRecordDefaults(std::shared_ptr<const career::RecordDefaults> defaults) { exe_.recordDefaults = std::move(defaults); }
  // K8 U6: the course card scenes' camera path lengths and visibility rows (`KitTables::courseCardPoints`, `courseCardRows`), read from the disc by the menu data.
  void useCourseCards(const std::array<std::uint32_t, view::kCourseCardScenes>& points, std::array<ui::menu::KitTables::CourseCardRows, view::kCourseCardScenes> rows) {
    kit_.courseCardPoints = points;
    kit_.courseCardRows = std::move(rows);
  }

  // The main menu's silhouette: its five motions' frame counts (`KitTables::silhouetteFrames`), read from the figure pack by the menu data.
  void useSilhouetteFrames(const std::array<std::uint32_t, view::silhouette_word::kMotions>& frames) { kit_.silhouetteFrames = frames; }

  // The pool the width of a runtime string is looked up in: the frame of the tick being stepped. Null between ticks.
  void bindPool(const std::vector<char>* pool) const { pool_ = pool; }
  std::int32_t width(std::uint32_t font, std::uint32_t textRef) const override;

  // The text of a tagged word (an address, an inline literal, or runtime text of `pool`); empty when the word names none (a stack copy of a trace, an address the executable does not hold).
  std::string textOf(std::uint32_t word, const std::vector<char>& pool) const;

  // `frame` with every runtime text that is a record of the kit made into plain text of the pool, so that the layer builder (which reads plain runtime strings) draws it. Other calls are copied as they are.
  view::MenuCallFrame resolved(const view::MenuCallFrame& frame) const;

  // The lookup the layer builder takes for the words that are not in the pool (an address, an inline literal).
  render::menu::MenuTextLookup lookup() const;

  // Reads that the executable could not answer, and strings asked of it that it does not hold: a run that has any is showing something wrong.
  int misses() const { return misses_ + access_.misses(); }
  // What the first miss was (empty: none), for the log.
  std::string firstMiss() const {
    if (!firstMiss_.empty()) return firstMiss_;
    return access_.misses() != 0 ? "the executable's word at 0x" + [&] { char b[16]; std::snprintf(b, sizeof b, "%X", access_.firstMiss()); return std::string(b); }() : std::string();
  }

 private:
  MenuTables(const assets::ExecutableImage& image, assets::MenuTableData data) : image_(image), access_(image), data_(std::move(data)) {}
  std::string exeString(std::uint32_t address) const;
  std::string evaluate(std::uint32_t offset, const std::vector<char>& pool) const;

  const assets::ExecutableImage& image_;
  assets::MenuTableData data_;   // what `assets::readMenuTables` read: the text routine's advances answer `width`
  ImageExeReader access_;
  ui::menu::kit::ext::exe::ExeTables exe_;
  ui::menu::KitTables kit_;
  mutable const std::vector<char>* pool_ = nullptr;   // the tick's pool (`bindPool`): the tables are read through a const reference and the pool is the tick's, not the tables'
  mutable int misses_ = 0;
  mutable std::string firstMiss_;
  mutable int depth_ = 0;
};

}  // namespace kamata::host

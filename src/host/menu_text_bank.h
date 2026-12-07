#pragma once
// The text bank of the information line (K8 H1, `ui::menu::TextBank`; docs/status/k8/k5.md item 1, request k5-text-bank.md) read from the user's archive, and the layout words the menus' screens pass to `layoutBlock`.
//
// What the game does: the layout and animation file (archive entry `MenuRelease::layoutEntry`, an R5 pack of 15 sections) is loaded at the menus' start and each section's offsets are made absolute (`0x250848`); a screen
// installs a section as the current layout block by its loader pointer (`*0x1E306E8 + 4 * k` for section k), and the information line reads its texts from it. A section begins with a halfword count, a halfword the loader
// overwrites with it, and one offset a text; a text is 16-bit codes ending with 0. In the file the offsets are relative to the section (the game's relocation adds the section's address); the bank here reads them so.
//
// Which section a screen installs is the host's input to the machine: the pointer words (`MenuState::outside[kLayoutPage]` and the like) are the loader's addresses in the game and any distinct nonzero word to the kit, so the
// host writes a *handle*, `layoutHandle(section)`, and this bank maps the handle the kit last installed (`MenuState::kit.layoutBlock`) back to the section. A handle of 0 (nothing installed yet: the loader's own call
// installs section 0 before any screen runs) is section 0. Register row D1415 of k5.md, D1412 of the kit lane.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/game_files.h"
#include "core/outcome.h"
#include "ui/menu/kit/menu_kit.h"

namespace kamata::host {

// The handle of layout section `section` (0 to 14), a nonzero word that is not an address.
inline constexpr std::uint32_t kLayoutHandleBase = 0x4C415900;   // "LAY"
constexpr std::uint32_t layoutHandle(std::uint32_t section) { return kLayoutHandleBase + section; }

// The section the pointer word `0x1E306E8 + 4 * section` names: the screens' layout words are these (the kit's `outside` inputs): the page (`0x1E306E8`), the runner (`0x1E306EC`), the car select (`0x1E3070C`) and
// the status report's intro (`0x1E30710`).
inline constexpr std::uint32_t kLayoutSectionOfPointerWord(std::uint32_t address) { return (address - 0x1E306E8u) / 4u; }
inline constexpr std::uint32_t kSectionPage = kLayoutSectionOfPointerWord(0x1E306E8), kSectionRunner = kLayoutSectionOfPointerWord(0x1E306EC), kSectionCarSelect = kLayoutSectionOfPointerWord(0x1E3070C),
                               kSectionIntro = kLayoutSectionOfPointerWord(0x1E30710);
inline constexpr std::uint32_t kSectionDuel = kLayoutSectionOfPointerWord(0x1E306F0), kSectionTimeAttack = kLayoutSectionOfPointerWord(0x1E306F4), kSectionFreeRun = kLayoutSectionOfPointerWord(0x1E306F8),
                               kSectionTrial99 = kLayoutSectionOfPointerWord(0x1E306FC), kSectionEatIt = kLayoutSectionOfPointerWord(0x1E30700);   // K8 U6: the mode runners' own layout sections
inline constexpr std::uint32_t kSectionOptions = kLayoutSectionOfPointerWord(0x1E30708);   // K8 U4: the options menu's (`0x290FF0` installs it when it opens)
inline constexpr std::uint32_t kSectionGarage = kLayoutSectionOfPointerWord(0x1E30714);    // K8 G2: the garage's (section 11; `0x27B138` installs it at its first fade step)
inline constexpr std::uint32_t kSectionRecords = kLayoutSectionOfPointerWord(0x1E30720);   // K8 U5: the records screen's (section 14; `0x28B440` installs it at its first fade step)
inline constexpr std::uint32_t kSectionFactory = kLayoutSectionOfPointerWord(0x1E30718);   // K8 U5: the factory's (section 12; `0x28F580` installs it at its first fade step)
inline constexpr std::uint32_t kSectionVs = kLayoutSectionOfPointerWord(0x1E30704);        // D2009: the VS menu's (the set-up `0x2B1C88` and the player step `0x2B3838` install it)
inline constexpr std::uint32_t kSectionCard = kLayoutSectionOfPointerWord(0x1E3071C);     // K8 U3b: the card UI's (section 13; the load screen `0x2B03A8` and the save step `0x2ADFD8` install it at their first tick)

class MenuTextBank final : public ui::menu::TextBank {
 public:
  // The sections of the layout entry, read from the archive. Fails, saying why, for an entry that is not a pack.
  static core::Outcome<MenuTextBank> read(assets::GameFiles& game);
  MenuTextBank() = default;   // no sections: no text (an `Outcome` holds a default value on failure)
  explicit MenuTextBank(std::vector<std::vector<std::uint8_t>> sections) : sections_(std::move(sections)) {}

  // The word the kit last installed (`MenuState::kit.layoutBlock`), read at each lookup; null: section 0. The screen that steps the machine binds it.
  void follow(const std::uint32_t* installed) const { installed_ = installed; }

  std::uint32_t count() const override;
  std::uint16_t half(std::uint32_t id, std::uint32_t index) const override;

  // The section by number (for the tests and the log): empty for one the pack does not have.
  const std::vector<std::uint8_t>& section(std::uint32_t k) const;
  std::size_t sections() const { return sections_.size(); }
  const std::vector<std::uint8_t>& current() const;

  // K8 R7: the race's text files (`MenuRaceRelease::textFile*`, by race mode). On a race-side page (the results) the race's loader has installed the file of the race's mode as the layout block (`0x25AA78` state 7,
  // `0x250848`): `useRace(mode)` makes it the current block until `useMenus()`. A mode with no file: no text.
  void useRace(std::uint32_t mode) const { raceMode_ = mode; }
  void useMenus() const { raceMode_ = kNoRace; }
  void addRaceFile(std::vector<std::uint8_t> file) { raceFiles_.push_back(std::move(file)); }

 private:
  static constexpr std::uint32_t kNoRace = ~0u;
  std::vector<std::vector<std::uint8_t>> sections_;
  std::vector<std::vector<std::uint8_t>> raceFiles_;
  mutable const std::uint32_t* installed_ = nullptr;
  mutable std::uint32_t raceMode_ = kNoRace;
};

}  // namespace kamata::host

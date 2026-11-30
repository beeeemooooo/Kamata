#pragma once
// The controller page's parts shared by its sources (internal to kit/ext/controller_page*.cpp): the pool's words as the game's record, the live set-up the pages edit, a handler's context, the settings pages'
// handlers (controller_settings.cpp) and the drawings (controller_page_draw.cpp).
#include <array>
#include <cstddef>
#include <cstdint>

#include "ui/menu/kit/ext/controller_page.h"
#include "ui/menu/kit/ext/race_helpers.h"

namespace kamata::ui::menu::controller_page::detail {

namespace race = kit::ext::race;

// The record's words (index into the record at 0x1E49A70).
enum Rec : std::size_t {
  kPad = 0,            // +0x00: the pad record's address
  kPadType = 2,        // +0x08: the pad's type as the set-up found it
  kAlpha = 3,          // +0x0C: the page's alpha
  kFlags = 4,          // +0x10: bit 0 the digital type's leader lines, bit 1 the analog type's
  kPort = 5,           // +0x14
  kChosen = 6,         // +0x18: the analog type kept
  kEdited = 7,         // +0x1C: the port's set-up as the page edits it (0x5C bytes)
  kDigitalSetting = 0x11,   // +0x44: the digital type in the edited set-up
  kVariant = 0x12,     // +0x48: the analog type's variant (shown + 8 * type), kept twice
  kAnalogSetting = 0x13,    // +0x4C: the same: the analog type in the edited set-up, times 8
  kEditedVibration = 0x17,  // +0x5C: the vibration switch in the edited set-up
  kEditedModes = 0x18,      // +0x60: bytes the pages keep (+0x60 the steering mode, +0x61 the throttle's pressure row, +0x62 the brake's)
  kFound = 0x1E,       // +0x78: the port's set-up as the page found it (0x5C bytes)
  kSavedMode = 0x35,   // +0xD4: the steering mode (then the vibration switch) as the page found it: the pages put it back when they keep a setting
  kSavedPreset = 0x36, // +0xD8: the value the type page's set-up reads for the presets
  kRestored = 0x37,    // +0xDC
  kShown = 0x38,       // +0xE0: the type shown (-1 none)
  kBlock = 0x3B,       // +0xEC: the menu block's address
};
inline constexpr std::uint32_t kFlagDigital = 1, kFlagAnalog = 2;
inline constexpr int kFirstEntry = 2, kLeftArrowEntry = 2, kRightArrowEntry = 3, kVibrationEntry = 4, kTimerEntry = 5, kLinesEntry = 7;
inline constexpr std::size_t kSetUpBytes = 0x5C;

// The screen's pool as the game's words.
struct Page {
  std::uint32_t* w;
  std::uint32_t& rec(std::size_t i) const { return w[kRecord + i]; }
  // A byte of the record (the record is little endian words in the pool).
  std::uint8_t& recByte(std::size_t offset) const { return reinterpret_cast<std::uint8_t*>(w + kRecord)[offset]; }
  std::size_t port() const { return rec(kPort) == 1 ? 1 : 0; }
  race::Animation animation(int entry) const { return race::animationOf(w + kAnimations + static_cast<std::size_t>(entry - kFirstEntry) * race::kAnimationWords); }
  void store(int entry, const race::Animation& a) const { race::storeAnimation(a, w + kAnimations + static_cast<std::size_t>(entry - kFirstEntry) * race::kAnimationWords); }
};

// The port's live set-up (`0x1DBFAF0 + port * 0x5C`), which the host lends; a host that lends none leaves the pages a set-up of zeros that they cannot keep (`scratch`).
class SetUp {
 public:
  SetUp(const SetUp&) = delete;   // `bytes_` may point into the object
  SetUp& operator=(const SetUp&) = delete;
  SetUp(MenuKit& kit, std::size_t port) : bytes_(kit.context().livePadConfig != nullptr ? kit.context().livePadConfig->data() + port * kSetUpBytes : scratch_.data()) {}
  std::uint8_t* data() const { return bytes_; }
  std::uint8_t& byte(std::size_t at) const { return bytes_[at]; }
  std::uint32_t word(std::size_t at) const { return static_cast<std::uint32_t>(bytes_[at]) | (static_cast<std::uint32_t>(bytes_[at + 1]) << 8) | (static_cast<std::uint32_t>(bytes_[at + 2]) << 16) | (static_cast<std::uint32_t>(bytes_[at + 3]) << 24); }
  void setWord(std::size_t at, std::uint32_t v) const { for (std::size_t i = 0; i < 4; ++i) bytes_[at + i] = static_cast<std::uint8_t>(v >> (8 * i)); }

 private:
  std::array<std::uint8_t, kSetUpBytes> scratch_{};
  std::uint8_t* bytes_;
};

// What a state's handler is given: the kit, the page, the port's pad as the step presents it (port 0's cancel word or-ed in: `0x2BA538` does that around the call) and the live set-up.
struct Context {
  MenuKit& kit;
  const Page& page;
  const MenuPad& pad;
  const SetUp& live;
};
// A state's handler (both of its handlers: the page's handler word picks), answering as `0x2BA538` reads it.
using StateHandler = std::uint32_t (*)(const Context&);

std::int32_t status(MenuKit& kit, const Page& p, Site site, int entry);
void restart(MenuKit& kit, const Page& p, Site site, int entry);
void cue(MenuKit& kit, Site site, std::int32_t number);

// 0x20EBF8(port, kind, value): the preset `value` of the table `kind` written into the live set-up's row `kind` (a helper call the oracle logs).
void applyPreset(MenuKit& kit, Site site, std::size_t port, std::uint32_t kind, std::uint32_t value);
// The live set-up copied to the record's saved copy (`0x1E2F338 + port * 0x5C`, the career record's pad configuration).
void keepSetUp(MenuKit& kit, std::size_t port, const SetUp& live);

// The settings pages of the analog pads (states 4 to 9) and the saving of the digital pads' page (state 2): controller_settings.cpp.
std::uint32_t saveDigitalState(const Context& c);   // state 2: 0x2BD1C0
std::uint32_t variantState(const Context& c);       // state 4: 0x2BD610, 0x2BD698
std::uint32_t steeringState(const Context& c);      // state 5: 0x2BD9D0, 0x2BDAA0
std::uint32_t throttleState(const Context& c);      // state 6: 0x2BDDF0, 0x2BDE68
std::uint32_t brakeState(const Context& c);         // state 7: 0x2BE098, 0x2BE130
std::uint32_t vibrationState(const Context& c);     // state 8: 0x2BE360, 0x2BE3F8
std::uint32_t saveAnalogState(const Context& c);    // state 9: 0x2BE838

// 0x2BB0A0(variant): the two arrows of a page (variant 0 the type pages', 1 the steering, throttle and brake pages' ones; 2 and 3 are the pages' not yet ported).
void arrows(MenuKit& kit, const Page& p, int variant = 0);
// 0x2BADB8(x, y, colour, kind) then the packet `0x258350(0x17)`, which the caller's site names (the call is a tail call).
void padGlyph(MenuKit& kit, Site packetSite, int x, int y, std::uint32_t colour, int kind);
// 0x2BB278(value, -1, 0): the pressure bar of the throttle's and the brake's pages.
void pressureBar(MenuKit& kit, int value);
// 0x2BAA18: the leader lines of the type shown.
void leaderLines(MenuKit& kit, const Page& p);
// 0x2BAEF8(type, 0x80808080, alpha): the titles, the scan lines, the pad's picture.
void page(MenuKit& kit, const Page& p);

}  // namespace kamata::ui::menu::controller_page::detail

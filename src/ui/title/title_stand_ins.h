#pragma once
// Kamata's own answers to the calls the title's handler makes outside the screen (docs/behaviour/title-screen.md 5): the sound driver's bank load (`0x29A018`, K4's: a number of calls measured on the
// oracle until K4 is ported) and the leaving fade (`0x259E30`, whose word the game keeps in its globals: it grows by 4 on each call and starts again after the 32nd, so it persists across entries).
#include <cstdint>

#include "ui/title/title_machine.h"

namespace kamata::ui {

inline constexpr std::uint32_t kTitleBankLoadCalls = 8;   // `0x29A018` returns 1 on its 8th call of an entry: attract records 3517 to 3524 and `r2b` records 733 to 740 [measured]

class TitleStandIns final : public TitleServices {
 public:
  explicit TitleStandIns(std::uint32_t bankLoadCalls = kTitleBankLoadCalls) : bankLoadCalls_(bankLoadCalls) {}

  bool bankReady() override;
  bool fadeDone() override;

  void beginTick() { fadeRan_ = false; }                 // before a call of the machine
  bool fadeRan() const { return fadeRan_; }               // the fade took a step in this tick: its quad is drawn
  std::uint8_t fadeAlpha() const { return fadeAlpha_; }   // the step's alpha: 4 a call up to 0x80
  void restartBank() { bankCalls_ = 0; }                  // a new entry into the title loads the bank again

 private:
  std::uint32_t bankLoadCalls_;
  std::uint32_t bankCalls_ = 0;
  std::uint32_t fadeCounter_ = 0;   // `iGpffff971c`
  bool fadeRan_ = false;
  std::uint8_t fadeAlpha_ = 0;
};

}  // namespace kamata::ui

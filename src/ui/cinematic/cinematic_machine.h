#pragma once
// The cinematic's state machine: the game's set-up `0x23DF50` and its per-tick step `0x23E3C8` with the 3D shot's tick `0x233240` and the card counter `0x235F00` (docs/behaviour/cinematic.md 2), one call a tick. It keeps
// the words the game keeps (the script's read pointer `0x334BA4`, the step's state `0x334EA0`, the flags `0x334EC0`, the shot's number `0x334E94`, the pre-roll `0x334EB8`, the camera's row counter, the card counter
// `0x334EB4`, the view `0x333BF0`, the flash's level `0x334F54` and step `0x334F24`) and the calls it makes put behind `CinematicServices` (the stream's readiness, `0x2A1340`). It does not draw and does not pose the camera for the picture:
// it says which shot and row the tick is, and `CinematicScreen` makes the picture's facts from that (the pose, the depth of field, the grade, the flare). What it does compute itself are the effects that keep state and take
// draws from the program's `rand` stream (the rings, the particles: the particles' projection takes the previous row's lens, eye and heading from the plan's rows).
#include <cstdint>

#include "core/library_random.h"
#include "ui/cinematic/cinematic_particles.h"
#include "ui/cinematic/cinematic_plan.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

class CinematicServices {
 public:
  virtual ~CinematicServices() = default;
  virtual bool streamReady() = 0;   // `0x2A1340` == 1: the music stream prepared by the set-up is ready (polled every tick of the set-up's last case until it says so)
  virtual core::LibraryRandomStream& random() = 0;   // the C library's `rand` (`0x2D5F40`): shot 37's rings draw 1,728 values a tick from it
};

// What the player did in the tick. Start is `0x800` of the pad word `0x3683A0`, tested as a level at the top of every script tick. The view's keys are `0x4` and `0x8` of the same word, also levels: in the layout of the
// pad record's halfword (the first report byte high: Start 0x800, left 0x8000, right 0x2000 agree with the steering's) they are L1 and R1, which is **inferred** (docs/behaviour/cinematic.md 2.4).
struct CinematicInput {
  bool start = false;
  bool viewBack = false;   // bit 0x4 (L1): the view goes back one
  bool viewNext = false;   // bit 0x8 (R1): the view goes on one
  std::uint8_t fieldOffset = 0;   // the chip's offset of the field the bars of a card read, 0 or 8 (`0x346EC4`: the game alternates it with the buffer it shows): the caller's, which knows the field of the tick (docs/behaviour/cinematic.md 4.6)
};

// What one call did: the frame's facts that are the machine's (everything but the camera's pose, the depth of field and the grade, which the screen makes), and the camera row the tick consumed (-1: none).
struct CinematicTick {
  view::CinematicFrame frame;
  std::int32_t row = -1;
};

class CinematicMachine {
 public:
  explicit CinematicMachine(const CinematicPlan& plan) : plan_(plan) {}

  CinematicTick step(const CinematicInput& input, CinematicServices& services);

  // The machine's words after a call, for the lockstep check against the oracle's.
  std::uint8_t view() const { return view_; }
  std::uint64_t randomDraws() const { return draws_; }   // the values taken from the stream so far
  const CinematicParticles& particles() const { return particles_; }
  std::uint32_t preroll() const { return preroll_; }
  std::uint32_t rowCounter() const { return row_; }
  std::uint32_t cardCounter() const { return card_; }
  bool shotRunning() const { return shotRunning_; }
  float flashLevel() const { return flashLevel_; }
  float flashStep() const { return flashStep_; }

 private:
  void runScript(view::CinematicFrame& frame);
  void startShot(std::uint8_t shot);
  void threeDTick(const CinematicInput& input, CinematicServices& services, CinematicTick& tick);
  void cardTick();
  void finish(view::CinematicFrame& frame);

  const CinematicPlan& plan_;
  std::uint32_t ticks_ = 0;           // the calls so far
  std::uint8_t setupCase_ = 0;        // `0x23DF50`'s switch: 0 to 5, then the script
  bool scripting_ = false;
  bool ended_ = false;
  std::uint32_t position_ = 0;        // the script's read pointer, in steps
  bool shotRunning_ = false;          // the step's state is 1 (a shot has been started and not ended); false: the script runs next
  std::uint16_t flags_ = 0;
  std::uint8_t scene_ = 0;
  std::uint8_t shot_ = 0;
  view::CinematicShot kind_ = view::CinematicShot::None;
  std::uint32_t shotTick_ = 0;
  std::uint32_t preroll_ = 0;
  std::uint32_t row_ = 0;             // the camera's row counter
  std::uint32_t card_ = 0;            // the card counter
  std::uint8_t cars_ = 0;
  std::uint8_t cardNumber_ = 0;
  std::uint8_t view_ = 0;
  float flashLevel_ = 0.0f, flashStep_ = 0.0f;
  bool shotEnded_ = false;
  std::uint64_t draws_ = 0;
  CinematicParticles particles_;      // shots 13 and 36's emitters
};

}  // namespace kamata::ui

#pragma once
// The particle system of shots 13 and 36 (`0x2A2C18`, `0x2A2CD8`, `0x2A2EF0`, `0x2A3920` and the tick's case of `0x235BA8`; docs/behaviour/cinematic.md 4.4). Eight emitters of 96 particles. Each tick of the two shots a new
// emitter starts at the point of the first car's bone 9 once the shot's counter allows (10 and 30), and every live emitter ages, draws its particles that are on the screen, and updates all of them.
//
// What matters beyond the picture is the C library's `rand`: the particles draw from the program's one stream, and **whether a particle draws depends on where it is on the screen** (`0x2A2EF0` tests the projected
// positions before it draws for a respawn). So the projection is ported: the clip matrix is the game's own `0x220E10` for the cinematic (a turn about y by the camera's heading and the eye, then the projection of
// `0x220A90`), the points are projected by the vector unit's routine `0x2A2E98` (divide by w, convert to 12.4 fixed point) and the tests are on those integers. No state of the machine (cycles, memory) is kept.
#include <array>
#include <cstdint>
#include <vector>

#include "core/library_random.h"
#include "core/vec4.h"
#include "ui/cinematic/cinematic_plan.h"
#include "view/cinematic_frame.h"

namespace kamata::ui {

inline constexpr std::uint32_t kParticleEmitters = 8;
inline constexpr std::uint32_t kParticleSlots = 96;
inline constexpr std::uint32_t kParticleStartCount = 72;   // the particles of a new emitter (the other 24 slots are free for respawns)
inline constexpr std::uint32_t kParticleShotA = 13;        // `0x235BA8`'s cases `0xD` and `0x24`
inline constexpr std::uint32_t kParticleShotB = 36;

struct Particle {
  std::array<float, 3> head{}, middle{}, tail{};   // the newest, the middle and the oldest position (the game's arrays at 0x1D9CB20, 0x1D9D120 and 0x1D9D720: w is one)
  std::array<float, 3> velocity{};                 // 0x1D9DD20 (w zero)
  std::uint8_t alpha = 0;                          // 0x1D9CAB4
  std::uint8_t state = 0;                          // 0x1D9E320: 0 free, 1 alive, 2 born this tick (skipped once)
};

struct Emitter {
  bool active = false;       // 0x1D9CAB0
  std::uint8_t age = 0;      // +1: counts ticks, ends the emitter at 60
  std::uint8_t count = 0;    // +2: the particles alive
  std::array<Particle, kParticleSlots> particles{};
};

// What the tick's case of `0x235BA8` is given: which of the two shots, the shot's counter (`0x334EC4` before its increment), the point of the car's bone 9, and the camera of the tick.
struct ParticleFeed {
  std::uint32_t shot = 0;
  std::int32_t counter = 0;
  std::array<float, 3> point{};
  float lens = 0.0f;
  std::array<float, 3> eye{};
  float heading = 0.0f;
};

// The tick's clip matrix: the camera turned about y by minus the heading, with the eye at the origin, then the projection of `0x220A90` from the lens, the particles' scales, the screen's centre (2048, 2048), the depth range
// and the near and far planes. Public for the tests.
core::Mat4 particleClipMatrix(const ParticleFeed& feed, const CinematicConstants& constants);

// The vector unit's `0x2A2E98` for one point: x and y and w converted to 12.4 fixed point after the divide by w, z to an integer (the lanes the game keeps).
struct ProjectedPoint {
  std::int32_t x = 0, y = 0, z = 0, w = 0;   // w is `w * 16`, the depth the size class and the near cut read
};
ProjectedPoint projectParticle(const core::Mat4& clip, const std::array<float, 3>& position);

class CinematicParticles {
 public:
  // `0x2A2C18`: every emitter off. The game calls it where shots 13 and 36 start (`0x234300`).
  void reset();

  // One tick: start an emitter if the shot's counter allows, then `0x2A2EF0`. The draws taken from `random` are added to `draws`; the particles drawn are appended to `out` in the game's order.
  void step(const ParticleFeed& feed, const CinematicConstants& constants, core::LibraryRandomStream& random, std::uint64_t& draws, std::vector<view::CinematicParticle>& out);

  const std::array<Emitter, kParticleEmitters>& emitters() const { return emitters_; }

 private:
  struct Draw;   // the tick's random source, with its count
  void start(const std::array<float, 3>& position, const core::Vec4& direction, const CinematicConstants& constants, Draw& draw);
  void spawn(Emitter& emitter, std::uint32_t slot, const std::array<float, 3>& position, const core::Vec4& direction, const CinematicConstants& constants, Draw& draw);
  void update(std::uint32_t index, const core::Mat4& clip, const ParticleFeed& feed, const CinematicConstants& constants, Draw& draw, std::vector<view::CinematicParticle>& out);

  std::array<Emitter, kParticleEmitters> emitters_{};
  std::array<float, 3> previous_{};   // the point of the last tick (`0x1E24BE0`)
};

}  // namespace kamata::ui

#include "ui/cinematic/cinematic_particles.h"

#include <cfloat>
#include <cmath>

#include "core/convert.h"
#include "core/rotation.h"

namespace kamata::ui {
namespace {

constexpr float kScreenCentre = 2048.0f;          // the projection block's words 3 and 4 (observed 2048)
constexpr float kDepthLow = 1.0f;                 // ... words 5 and 6 (observed 1.0 and 16,777,215)
constexpr float kDepthHigh = 16777215.0f;
constexpr float kNearCut = 340.0f;                // `0x2A2EF0`: a point nearer than this over the lens is not drawn
constexpr float kFarSizeFactor = 6.0f;            // the size class 2 beyond the lens over `lodFocal` times this
constexpr std::int32_t kScreenLeft = 0x6C01, kScreenWidth = 0x27FF, kScreenTop = 0x7901, kScreenHeight = 0xDFF;   // the tests of `0x2A2EF0` (12.4 positions in the chip's window)
constexpr std::int32_t kWindowLeft = 0x6C00, kWindowTop = 0x7900;
constexpr std::uint8_t kLifeTicks = 60;
constexpr std::uint8_t kRespawnAgeLimit = 46;
constexpr std::uint32_t kRespawnChance = 0x2000;  // of 0x8000
constexpr std::uint32_t kDeathChance = 0x4AF;     // a particle drawing this or less of 0x8000 dies in a tick
constexpr std::uint32_t kRespawnsPerTick = 4;
constexpr std::uint8_t kBirthAlpha = 0x80;
constexpr int kAlphaStep = 8, kAlphaFloor = 0x10;
constexpr float kQuantum = 0.000244140625f;       // 2^-12: the scale of a 15-bit draw into 0 to 8
constexpr float kStartSpread = 4.0f;              // the start places a particle within this of the point in x and z
constexpr float kXZBias = 0.25f;

// The game's unsigned compare of `value - low` (a wrapping subtraction: a saturated point must not overflow).
bool unsignedBelow(std::int32_t value, std::int32_t low, std::int32_t limit) { return static_cast<std::uint32_t>(value) - static_cast<std::uint32_t>(low) < static_cast<std::uint32_t>(limit); }

core::Vec4 point4(const std::array<float, 3>& p) { return {p[0], p[1], p[2], 1.0f}; }
std::array<float, 3> xyz(const core::Vec4& v) { return {v.x, v.y, v.z}; }

// The vector unit's divide: a zero divisor gives the largest float of the sign of the divisor.
float reciprocal(float w) {
  if (w == 0.0f) return std::signbit(w) ? -FLT_MAX : FLT_MAX;
  return 1.0f / w;
}

// A vertex as the game packs it: one 64-bit sum `x + (y + offset) << 16 + z << 32` of the projected 12.4 words, of which the chip reads x and y as 16-bit words (an x outside 0 to 0xFFFF carries into y, a negative one borrows).
view::CinematicParticleVertex vertex(const ProjectedPoint& p, std::int32_t lineOffset, std::array<std::uint8_t, 4> colour) {
  const std::uint64_t word = static_cast<std::uint64_t>(static_cast<std::int64_t>(p.x)) + (static_cast<std::uint64_t>(static_cast<std::int64_t>(p.y) + lineOffset) << 16) + (static_cast<std::uint64_t>(static_cast<std::int64_t>(p.z)) << 32);
  view::CinematicParticleVertex v;
  v.x = static_cast<float>(static_cast<std::int32_t>(word & 0xFFFFu) - kWindowLeft) / 16.0f;
  v.y = static_cast<float>(static_cast<std::int32_t>((word >> 16) & 0xFFFFu) - kWindowTop) / 8.0f;   // a line of the chip's field is two of ours
  v.depth = static_cast<std::int32_t>(word >> 32);
  v.colour = colour;
  return v;
}

}  // namespace

struct CinematicParticles::Draw {
  core::LibraryRandomStream& random;
  std::uint64_t& count;
  std::uint32_t next() {   // `rand() & 0x7FFF`
    ++count;
    return random.value() & 0x7FFFu;
  }
  std::uint32_t nextByte() {   // `rand()` taken as a byte
    ++count;
    return random.value() & 0xFFu;
  }
};

core::Mat4 particleClipMatrix(const ParticleFeed& feed, const CinematicConstants& constants) {
  // `0x220C88`: the identity turned about y, x and z by minus the angles (0, heading, 0), the translation row the minus eye through that turn.
  core::Mat4 view = core::identity();
  view = core::rotateRows(core::rotationY(-feed.heading), view);
  view = core::rotateRows(core::rotationX(-0.0f), view);
  view = core::rotateRows(core::rotationZ(-0.0f), view);
  view.row[3] = core::transform(view, {-feed.eye[0], -feed.eye[1], -feed.eye[2], 1.0f});
  // `0x220A90`: the projection from the block (lens, x scale, y scale, centre, centre, depth low, depth high, near, far).
  const CinematicParticleWords& w = constants.particles;
  const float lens = feed.lens, nearPlane = constants.nearDistance, farPlane = constants.farDistance;
  const float span = -nearPlane + farPlane;
  core::Mat4 p{};
  p.row[0].x = w.projectionXScale;
  p.row[1].y = w.projectionYScale;
  p.row[2].x = kScreenCentre / lens;
  p.row[2].y = kScreenCentre / lens;
  p.row[2].z = (((-nearPlane) * kDepthHigh + farPlane * kDepthLow) / span) / lens;
  p.row[2].w = 1.0f / lens;
  p.row[3].z = ((farPlane * nearPlane * (-kDepthLow + kDepthHigh)) / span) / lens;
  return core::rotateRows(p, view);   // `0x2CA250`: the view's rows through the projection
}

ProjectedPoint projectParticle(const core::Mat4& clip, const std::array<float, 3>& position) {
  const core::Vec4 c = core::transform(clip, point4(position));
  const float q = reciprocal(c.w);
  ProjectedPoint out;
  out.x = core::truncateToInt32((c.x * q) * 16.0f);
  out.y = core::truncateToInt32((c.y * q) * 16.0f);
  out.z = core::truncateToInt32(c.z * q);
  out.w = core::truncateToInt32(c.w * 16.0f);
  return out;
}

void CinematicParticles::reset() { emitters_ = {}; }

void CinematicParticles::spawn(Emitter& emitter, std::uint32_t slot, const std::array<float, 3>& position, const core::Vec4& direction, const CinematicConstants& constants, Draw& draw) {
  const CinematicParticleWords& w = constants.particles;
  Particle& p = emitter.particles[slot];
  p.tail = position;
  core::Vec4 d = direction;
  d.x = d.x + (static_cast<float>(draw.next()) / w.spreadXZ - kXZBias);
  d.y = d.y + (static_cast<float>(draw.next()) / w.spreadY - w.spreadYBase);
  if (0.0f < d.y) d.y = -d.y;
  d.z = d.z + (static_cast<float>(draw.next()) / w.spreadXZ - kXZBias);
  d = core::scale(d, static_cast<float>(draw.next()) * kQuantum);
  p.velocity = xyz(d);
  const core::Vec4 middle = core::offsetPoint(point4(p.tail), d);
  p.middle = xyz(middle);
  p.head = xyz(core::offsetPoint(middle, d));
  p.alpha = static_cast<std::uint8_t>((draw.nextByte() & 0x7Fu) + 0x20u);
  ++emitter.count;
  p.state = 1;
}

void CinematicParticles::start(const std::array<float, 3>& position, const core::Vec4& direction, const CinematicConstants& constants, Draw& draw) {
  std::uint32_t index = 0;
  while (index < kParticleEmitters && emitters_[index].active) ++index;
  if (index == kParticleEmitters) return;
  Emitter& e = emitters_[index];
  e.active = true;
  e.age = 0;
  e.count = 0;
  const core::Vec4 d = core::normalize(direction);
  for (std::uint32_t j = 0; j < kParticleStartCount; ++j) {
    std::array<float, 3> at = position;
    at[0] = (position[0] + static_cast<float>(draw.next()) * kQuantum) - kStartSpread;
    at[2] = (position[2] + static_cast<float>(draw.next()) * kQuantum) - kStartSpread;
    spawn(e, j, at, d, constants, draw);
  }
  for (std::uint32_t j = kParticleStartCount; j < kParticleSlots; ++j) e.particles[j].state = 0;
}

void CinematicParticles::update(std::uint32_t index, const core::Mat4& clip, const ParticleFeed& feed, const CinematicConstants& constants, Draw& draw, std::vector<view::CinematicParticle>& out) {
  Emitter& e = emitters_[index];
  std::array<ProjectedPoint, kParticleSlots> head, middle, tail;
  for (std::uint32_t j = 0; j < kParticleSlots; ++j) {
    head[j] = projectParticle(clip, e.particles[j].head);
    middle[j] = projectParticle(clip, e.particles[j].middle);
    tail[j] = projectParticle(clip, e.particles[j].tail);
  }
  const float nearCut = kNearCut / feed.lens;
  std::uint32_t respawned = 0;
  for (std::uint32_t j = 0; j < kParticleSlots; ++j) {
    Particle& p = e.particles[j];
    if (p.state == 0) continue;
    if (p.state == 2) {   // born in this tick's respawn: it is first seen in the next pass
      p.state = 1;
      continue;
    }
    const ProjectedPoint& a = head[j];
    const ProjectedPoint& c = tail[j];
    if (!(static_cast<float>(a.w) < nearCut) && !(static_cast<float>(c.w) < nearCut)) {
      const bool headOn = unsignedBelow(a.x, kScreenLeft, kScreenWidth) && unsignedBelow(a.y, kScreenTop, kScreenHeight);
      const bool tailOn = unsignedBelow(c.x, kScreenLeft, kScreenWidth) && unsignedBelow(c.y, kScreenTop, kScreenHeight);
      if (headOn || tailOn) {
        const std::uint32_t far = (feed.lens / constants.particles.lodFocal) * kFarSizeFactor < static_cast<float>(a.w) ? 2u : 0u;
        const std::uint32_t alpha = p.alpha;
        const std::array<std::uint8_t, 4> edge = {0x62, static_cast<std::uint8_t>(alpha >> 2), 0, static_cast<std::uint8_t>(alpha >> (far + 1))};
        const std::array<std::uint8_t, 4> dark = {0x10, 0, 0, 0};
        view::CinematicParticle d;
        d.vertices = {vertex(a, 16, edge), vertex(c, 8, dark), vertex(a, -16, edge), vertex(c, -8, dark),
                      vertex(a, 0, {0x80, 0x80, 0x62, static_cast<std::uint8_t>(alpha >> far)}), vertex(middle[j], 0, {0x80, static_cast<std::uint8_t>(alpha), 0, 0})};
        d.head = p.head;
        d.middle = p.middle;
        d.tail = p.tail;
        d.alpha = p.alpha;
        out.push_back(d);
        // A visible particle may breed: four a tick at most, on one draw in four, while the emitter is young and has room.
        if (respawned < kRespawnsPerTick && draw.next() < kRespawnChance && e.age < kRespawnAgeLimit && e.count < kParticleSlots) {
          std::uint32_t slot = kParticleSlots;
          for (std::uint32_t k = kParticleSlots; k-- > 0;) {
            if (e.particles[k].state == 0) {
              slot = k;
              break;
            }
          }
          if (slot != kParticleSlots) {
            p.velocity[1] = -p.velocity[1];
            const core::Vec4 mirrored = core::normalize({p.velocity[0], p.velocity[1], p.velocity[2], 0.0f});
            spawn(e, slot, p.head, mirrored, constants, draw);
            e.particles[slot].state = 2;
            p.velocity[1] = -p.velocity[1];
            if (e.particles[slot].velocity[1] < constants.particles.fallFloor) e.particles[slot].velocity[1] = constants.particles.fallFloor;
            ++respawned;
            p.alpha = kBirthAlpha;
          }
        }
      }
    }
    if (((e.age + index) & 1u) == 0) {   // every other tick the trail shifts: tail from middle, middle from head
      p.tail = p.middle;
      p.middle = p.head;
    }
    p.head = {p.head[0] + p.velocity[0], p.head[1] + p.velocity[1], p.head[2] + p.velocity[2]};
    const int fading = static_cast<int>(p.alpha) - kAlphaStep;
    p.alpha = static_cast<std::uint8_t>(fading < kAlphaFloor ? kAlphaFloor : fading);
    p.velocity[1] = p.velocity[1] + constants.particles.gravity;
    if (draw.next() <= kDeathChance) {
      p.state = 0;
      --e.count;
      if (static_cast<std::int8_t>(e.count) < 1) e.active = false;
    }
  }
}

void CinematicParticles::step(const ParticleFeed& feed, const CinematicConstants& constants, core::LibraryRandomStream& random, std::uint64_t& draws, std::vector<view::CinematicParticle>& out) {
  Draw draw{random, draws};
  const std::int32_t threshold = feed.shot == kParticleShotA ? 10 : 30;
  if (feed.counter >= threshold) {
    core::Vec4 direction{previous_[0] - feed.point[0], previous_[1] - feed.point[1], previous_[2] - feed.point[2], 0.0f};
    // Shot 36 adds 10.0 to the vertical part through the game's soft double routines (`0x2D2DD0`, `0x2D11D8`, `0x2D1A70`), [measured]: the start's y is 10.0 when the car's y does not change.
    if (feed.shot == kParticleShotB) direction.y = static_cast<float>(static_cast<double>(direction.y) + 10.0);
    start(feed.point, direction, constants, draw);
  }
  previous_ = feed.point;
  const core::Mat4 clip = particleClipMatrix(feed, constants);
  for (std::uint32_t i = 0; i < kParticleEmitters; ++i) {
    Emitter& e = emitters_[i];
    if (!e.active) continue;
    ++e.age;
    if (e.age == kLifeTicks) {
      e.active = false;
      continue;
    }
    update(i, clip, feed, constants, draw, out);
  }
}

}  // namespace kamata::ui

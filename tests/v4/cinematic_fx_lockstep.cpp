// The opening cinematic's effects against the oracle's effects capture (docs/behaviour/cinematic.md 4.4, 5.2): the C library's `rand` stream and the particle system of shots 13 and 36. The capture is `fx.bin` of the
// oracle's `RRV_ORACLE_CINE_FX` run (branch kamata/oracle-cine; format at the top of src/oracle/cine_dump.cpp there): every draw of `rand` with its caller (kind 5), the library's state at each entry of `0x235BA8`
// (kind 9), and at each entry of `0x2A2EF0` the eight emitters, the emitter point (the car rig's bone 9) and the camera's blocks (kind 6). The screen is stepped from the set-up over the disc's plan with the stream
// starting at 1 (the C library's initial seed; the capture's first state at the game's tick 366 is 1), and at each tick:
//   exact: the stream's state before the tick's effects equals the library's state at the entry of `0x235BA8` (so the count of draws of every earlier tick is right, rings included);
//          the emitters' bytes (active, age, count, each slot's state and alpha) equal the capture's at the next tick's entry of `0x2A2EF0`;
//   to a tolerance: the car rig's bone 9 against the record's `+0x2870` and the particles' positions and velocities against the emitters' floats (plain float against the vector unit's).
//
//   cinematic_fx_lockstep <fx.bin> <disc folder or CHD> [--show K]
//   exit 0 when everything agrees, 1 when something differs, 2 on an error, 77 skipped
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "assets/cinematic_pictures.h"
#include "assets/cinematic_textures.h"
#include "assets/game_files.h"
#include "assets/hud/hud_sheets.h"
#include "assets/texture/cpu_texture.h"
#include "host/cinematic_plan.h"
#include "ui/cinematic/car_rig.h"
#include "ui/cinematic/cinematic_camera.h"
#include "ui/cinematic/cinematic_flare.h"
#include "core/convert.h"
#include "ui/cinematic/cinematic_screen.h"

namespace {

namespace ui = kamata::ui;
using Bytes = std::vector<std::uint8_t>;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kFirstGameTick = 360;   // the set-up's first tick: the screen's tick 0
constexpr std::uint32_t kEmitterBytes = 0x18D0, kEmitterBlock = 0xC680;
constexpr std::uint32_t kHead = 0x70, kMiddle = 0x670, kTail = 0xC70, kVelocity = 0x1270, kStates = 0x1870, kAlphas = 4;   // inside an emitter (0x1D9CAB0 + ...)

class ReadyStream : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  kamata::core::LibraryRandomStream& random() override { return stream; }
  kamata::core::LibraryRandomStream stream{1};
};

struct Event {
  std::uint32_t kind = 0, tick = 0;
  const std::uint8_t* data = nullptr;
  std::uint32_t bytes = 0;
};

std::uint32_t u32(const std::uint8_t* p) {
  std::uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
float f32(const std::uint8_t* p) { return std::bit_cast<float>(u32(p)); }

struct Totals {
  unsigned mismatches = 0, show = 5;
  unsigned long long compared = 0;
  double worstPosition = 0, worstPoint = 0, worstClip = 0, worstFlareClip = 0;
  void bad(std::uint32_t tick, const char* what, double oracle, double ours) {
    ++mismatches;
    if (mismatches <= show) std::printf("DIFFERS tick %u: %s: oracle %.9g, ours %.9g\n", tick, what, oracle, ours);
  }
  void exact(std::uint32_t tick, const char* what, std::uint32_t oracle, std::uint32_t ours) {
    ++compared;
    if (oracle != ours) bad(tick, what, oracle, ours);
  }
};

// The tolerance of a particle's coordinates: the world is in units of 1/16 and a particle moves about 10 a tick.
bool near(float oracle, float ours, double tolerance, double& worst) {
  const double d = std::fabs(static_cast<double>(oracle) - static_cast<double>(ours));
  worst = std::max(worst, d);
  return d <= tolerance;
}

void compareEmitters(Totals& t, std::uint32_t tick, const std::uint8_t* oracle, const std::array<ui::Emitter, ui::kParticleEmitters>& ours) {
  for (std::uint32_t e = 0; e < ui::kParticleEmitters; ++e) {
    const std::uint8_t* base = oracle + e * kEmitterBytes;
    const bool active = base[0] != 0;
    if (active && base[1] == 0) continue;   // started in this very tick (its start precedes the capture): not in our state yet
    t.exact(tick, "emitter active", active, ours[e].active);
    if (!active || !ours[e].active) continue;
    t.exact(tick, "emitter age", base[1], ours[e].age);
    t.exact(tick, "emitter count", base[2], ours[e].count);
    for (std::uint32_t j = 0; j < ui::kParticleSlots; ++j) {
      const ui::Particle& p = ours[e].particles[j];
      const std::uint8_t state = base[kStates + j];
      t.exact(tick, "particle state", state, p.state);
      if (state == 0 || p.state == 0) continue;
      t.exact(tick, "particle alpha", base[kAlphas + j], p.alpha);
      for (int lane = 0; lane < 3; ++lane) {
        const std::size_t l = 4u * static_cast<std::size_t>(lane);
        ++t.compared;
        if (!near(f32(base + kHead + 16 * j + l), p.head[static_cast<std::size_t>(lane)], 0.5, t.worstPosition) || !near(f32(base + kMiddle + 16 * j + l), p.middle[static_cast<std::size_t>(lane)], 0.5, t.worstPosition) ||
            !near(f32(base + kTail + 16 * j + l), p.tail[static_cast<std::size_t>(lane)], 0.5, t.worstPosition) || !near(f32(base + kVelocity + 16 * j + l), p.velocity[static_cast<std::size_t>(lane)], 0.05, t.worstPosition)) {
          t.bad(tick, "particle position or velocity", f32(base + kHead + 16 * j + l), p.head[static_cast<std::size_t>(lane)]);
        }
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: cinematic_fx_lockstep <fx.bin> <disc folder or CHD> [--show K]\n");
    return 2;
  }
  Totals t;
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--show") == 0) t.show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  Bytes file;
  {
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
      std::printf("SKIP: no capture at %s\n", argv[1]);
      return kExitSkip;
    }
    file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  auto game = kamata::assets::GameFiles::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  const auto loaded = kamata::host::cinematicLoadOf(*game.value);
  if (!loaded.ok()) {
    std::printf("ERROR: %s\n", loaded.error.c_str());
    return 2;
  }
  const ui::CinematicPlan& plan = loaded.value.plan;
  const auto& pictures = loaded.value.pictures.pictures;
  // The flare's registers as the chip reads them: the flare's chain played into memory, the texture each oracle register names read out of it. The plan's picture must equal it, texel for texel.
  const auto pack = game.value->archive().readUnpacked(game.value->release().cinematic.characterEntry);
  kamata::assets::gs::ImageMemory flareMemory;
  if (!pack.ok() || !kamata::assets::playCinematicFlare(pack.value, flareMemory).ok()) {
    std::printf("ERROR: the flare's chain does not play\n");
    return 2;
  }
  std::map<std::uint64_t, kamata::assets::CinematicTexture> flareTextures;
  if (const auto checked = ui::checkCinematicPlan(plan); !checked.ok()) {
    std::printf("ERROR: %s\n", checked.error.c_str());
    return 2;
  }

  std::map<std::uint32_t, std::uint32_t> stateAtEntry;          // kind 9
  std::map<std::uint32_t, const std::uint8_t*> emittersAtEntry;   // kind 6: the block at the entry of 0x2A2EF0
  std::map<std::uint32_t, std::vector<const std::uint8_t*>> flareQuads;   // kind 10: the eight argument registers of each call of 0x23C728
  std::map<std::uint32_t, const std::uint8_t*> flareClip;                   // kind 11: the matrices at the entry of 0x23C078
  std::map<std::uint32_t, const std::uint8_t*> clipAtEntry;       // kind 7: the clip matrix of the first 0x2A2E98 of the tick
  std::uint64_t oracleDraws = 0;
  for (std::size_t at = 0; at + 12 <= file.size();) {
    Event e;
    e.kind = u32(&file[at]);
    e.tick = u32(&file[at + 4]);
    e.bytes = u32(&file[at + 8]);
    e.data = &file[at + 12];
    if (at + 12 + e.bytes > file.size()) {
      std::printf("ERROR: fx.bin is cut\n");
      return 2;
    }
    if (e.kind == 5) ++oracleDraws;
    if (e.kind == 9) stateAtEntry[e.tick] = u32(e.data);
    if (e.kind == 6) emittersAtEntry[e.tick] = e.data;
    if (e.kind == 7) clipAtEntry[e.tick] = e.data;
    if (e.kind == 10) flareQuads[e.tick].push_back(e.data);
    if (e.kind == 11) flareClip[e.tick] = e.data;
    at += 12 + e.bytes;
  }

  ui::CinematicScreen screen(plan);
  ReadyStream stream;
  unsigned long long ticks = 0, effectTicks = 0, particles = 0, flareTicks = 0;
  std::uint32_t tick = kFirstGameTick;
  for (; tick < 3520; ++tick) {
    if (const auto s = stateAtEntry.find(tick); s != stateAtEntry.end()) {
      t.exact(tick, "library state at the effects", s->second, stream.stream.state);
      ++effectTicks;
    }
    const auto& frame = screen.step({}, stream);
    ++ticks;
    particles += frame.particles.size();
    if (const auto m = emittersAtEntry.find(tick); m != emittersAtEntry.end()) {
      // The emitter point: the record's +0x2870 is bone 9 of the first car's rig at the shot's counter.
      const std::uint8_t* point = m->second + kEmitterBlock;
      const std::uint32_t animation = static_cast<std::uint32_t>(plan.characters[frame.shot].cars[0]);
      const kamata::core::Vec4 ours = ui::carRigBonePosition(plan.carRig, animation, frame.shotTick, ui::kRigEmitterBone);
      ++t.compared;
      if (!near(f32(point), ours.x, 0.02, t.worstPoint) || !near(f32(point + 4), ours.y, 0.02, t.worstPoint) || !near(f32(point + 8), ours.z, 0.02, t.worstPoint)) t.bad(tick, "emitter point x", f32(point), ours.x);
    }
    if (const auto q = flareQuads.find(tick); q != flareQuads.end()) {   // shot 2's flare: the arguments of each picture, as the game's code makes them
      ++flareTicks;
      const auto& sprites = frame.flare;
      t.exact(tick, "flare pictures", static_cast<std::uint32_t>(q->second.size()), static_cast<std::uint32_t>(sprites.size()));
      for (std::size_t i = 0; i < q->second.size() && i < sprites.size(); ++i) {
        const std::uint8_t* r = q->second[i];
        const kamata::view::CinematicFlareSprite& sp = sprites[i];
        const float size = f32(r);   // $f12; then the registers $a0 to $t3 of 8 bytes: x, y, red, green, blue, the texture, the strength, the depth word
        const std::uint16_t gx = static_cast<std::uint16_t>(u32(r + 4)), gy = static_cast<std::uint16_t>(u32(r + 12));
        t.exact(tick, "flare half width", static_cast<std::uint32_t>(kamata::core::softFloatToInt32(size)), static_cast<std::uint32_t>(sp.halfWidth));
        t.exact(tick, "flare half height", static_cast<std::uint32_t>(static_cast<std::int32_t>((static_cast<double>(size) * 0.94) * 0.5)) * 2u, static_cast<std::uint32_t>(sp.halfHeight));
        t.exact(tick, "flare x", gx, static_cast<std::uint16_t>(static_cast<std::int32_t>(sp.x * 16.0f) + 0x6C00));
        t.exact(tick, "flare y", gy, static_cast<std::uint16_t>(static_cast<std::int32_t>(sp.y * 8.0f) + 0x7900));
        t.exact(tick, "flare red", u32(r + 20) & 0xFFFF, sp.colour[0]);
        t.exact(tick, "flare green", u32(r + 28) & 0xFFFF, sp.colour[1]);
        t.exact(tick, "flare blue", u32(r + 36) & 0xFFFF, sp.colour[2]);
        const std::uint64_t reg = std::uint64_t{u32(r + 44)} | (std::uint64_t{u32(r + 48)} << 32);
        auto known = flareTextures.find(reg);
        if (known == flareTextures.end()) {
          const auto read = kamata::assets::readHudTexture(flareMemory, reg);
          kamata::assets::CinematicTexture texture;
          if (read.ok()) texture = {read.value.width, read.value.height, kamata::assets::toRgba8(read.value)};
          known = flareTextures.emplace(reg, std::move(texture)).first;
        }
        const bool same = known->second.width != 0 && sp.picture < pictures.size() && pictures[sp.picture].width == known->second.width && pictures[sp.picture].height == known->second.height && pictures[sp.picture].rgba == known->second.rgba;
        t.exact(tick, "flare picture's texels", 1, same ? 1u : 0u);
        t.exact(tick, "flare strength", u32(r + 52) & 0xFFFF, sp.strength);
      }
      const std::uint8_t* m = flareClip.at(tick);
      const ui::CinematicCameraRow& row = plan.shots[frame.shot].rows[frame.shotTick];
      const kamata::core::Mat4 ours = ui::flareClipMatrix(row.lens, plan.constants);
      const float* o = &ours.row[0].x;
      for (int i = 0; i < 16; ++i) {
        ++t.compared;
        const double d = std::fabs(static_cast<double>(f32(m + 4 * i)) - static_cast<double>(o[i]));
        t.worstFlareClip = std::max(t.worstFlareClip, d / std::max(1.0, std::fabs(static_cast<double>(o[i]))));
        if (d / std::max(1.0, std::fabs(static_cast<double>(o[i]))) > 1e-5) t.bad(tick, "flare clip matrix word", f32(m + 4 * i), o[i]);
      }
    }
    if (const auto clip = clipAtEntry.find(tick); clip != clipAtEntry.end()) {   // the clip matrix of the tick: lens, eye and heading of the tick's camera row
      const ui::CinematicCameraRow& row = plan.shots[frame.shot].rows[frame.shotTick > 0 ? frame.shotTick - 1 : 0];   // the block of the previous tick's camera
      ui::ParticleFeed feed;
      feed.lens = row.lens;
      feed.eye = row.eye;
      feed.heading = ui::cinematicHeading(row);
      const kamata::core::Mat4 ours = ui::particleClipMatrix(feed, plan.constants);
      const float* o = &ours.row[0].x;
      for (int i = 0; i < 16; ++i) {
        ++t.compared;
        const double d = std::fabs(static_cast<double>(f32(clip->second + 4 * i)) - static_cast<double>(o[i]));
        const double scale = std::max(1.0, std::fabs(static_cast<double>(o[i])));
        t.worstClip = std::max(t.worstClip, d / scale);
        if (d / scale > 1e-4) t.bad(tick, "clip matrix word", f32(clip->second + 4 * i), o[i]);
      }
    }
    if (const auto next = emittersAtEntry.find(tick + 1); next != emittersAtEntry.end() && emittersAtEntry.count(tick) != 0) compareEmitters(t, tick + 1, next->second, screen.machine().particles().emitters());
    if (frame.done()) break;
  }
  t.exact(tick, "total draws", static_cast<std::uint32_t>(oracleDraws), static_cast<std::uint32_t>(screen.machine().randomDraws()));
  std::printf("%llu ticks, %llu with the effects, %llu particles drawn, %llu values compared; draws oracle %llu, ours %llu; worst position %.4g, worst emitter point %.4g, worst clip word %.3g (relative); %llu flare ticks, worst flare clip %.3g\n", ticks, effectTicks, particles, t.compared,
              static_cast<unsigned long long>(oracleDraws), static_cast<unsigned long long>(screen.machine().randomDraws()), t.worstPosition, t.worstPoint, t.worstClip, flareTicks, t.worstFlareClip);
  std::printf("%s: %u differences\n", t.mismatches == 0 ? "OK" : "FAIL", t.mismatches);
  return t.mismatches == 0 ? 0 : 1;
}

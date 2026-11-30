#include "commands/scenery_facts_command.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <memory>
#include <optional>
#include <string>

#include "command.h"
#include "parse_number.h"
#include "core/vec4.h"
#include "host/hash_chain.h"
#include "host/prepared_race.h"
#include "host/steady_clock.h"
#include "sim/scenery_types.h"
#include "host/tick_step.h"
#include "view/interpolate.h"
#include "render/frontend/command_stream.h"
#include "render/frontend/projection.h"

namespace kamata::tool {
namespace {

constexpr const char* kUsage = "usage: kamatatool scenery-facts <disc: CHD or folder> <replay.krpl> --tick T [--types | --jumps] [--threads N]\n";

struct Options {
  std::string disc, replay;
  std::uint64_t tick = 0;
  unsigned threads = 8;
  bool jumps = false;   // print every tick-to-tick step of an object the interpolation would blend (same slot and generation) that moved more than kJumpMetres, and stop
  bool types = false;   // print, for each type of object, the ticks up to T that had one alive (and a lamp showing), and stop
};

bool parseOptions(std::span<const std::string_view> args, Options& options) {
  bool haveTick = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    std::uint64_t value = 0;
    if (args[i] == "--tick" && i + 1 < args.size() && parseWholeNumber(args[i + 1], value)) {
      options.tick = value;
      haveTick = true;
      ++i;
    } else if (args[i] == "--jumps") {
      options.jumps = true;
    } else if (args[i] == "--types") {
      options.types = true;
    } else if (args[i] == "--threads" && i + 1 < args.size() && parseWholeNumber(args[i + 1], value) && value >= 1 && value <= 64) {
      options.threads = static_cast<unsigned>(value);
      ++i;
    } else if (options.disc.empty() && args[i].substr(0, 2) != "--") {
      options.disc = std::string(args[i]);
    } else if (options.replay.empty() && args[i].substr(0, 2) != "--") {
      options.replay = std::string(args[i]);
    } else {
      std::fprintf(stderr, "kamatatool: unknown or incomplete argument '%s'\n%s", std::string(args[i]).c_str(), kUsage);
      return false;
    }
  }
  if (options.disc.empty() || options.replay.empty() || !haveTick) {
    std::fprintf(stderr, "%s", kUsage);
    return false;
  }
  return true;
}

// A point of the world in the game's picture: columns 0 to 640 across, lines 0 to 448 down, and the clip's w (the depth along the view).
struct Screen {
  float x = 0, y = 0, w = 0;
};

Screen project(const core::Mat4& viewProjection, const float* position, const core::Mat4& world) {
  const core::Vec4 placed = core::transform(world, {position[0], position[1], position[2], 1.0f});
  const core::Vec4 clip = core::transform(viewProjection, placed);
  return {(clip.x / clip.w * 0.5f + 0.5f) * render::kReferenceColumns, (0.5f - clip.y / clip.w * 0.5f) * render::kReferenceRows, clip.w};
}

// What a type of object was seen doing: the first and last tick it had an object alive, the ticks it had one, and the ticks it had a lamp showing.
struct Seen {
  std::uint64_t first = 0, last = 0, ticks = 0, lamps = 0;
};
using Census = std::array<std::optional<Seen>, sim::kSceneryTypeCount>;

// Adds the objects of one tick to the census.
void countTypes(const view::SceneryFacts& live, std::uint64_t tick, Census& census) {
  std::array<bool, sim::kSceneryTypeCount> present{}, lit{};
  for (std::size_t i = 0; i < live.count; ++i) {
    present[live.objects[i].type] = true;
    lit[live.objects[i].type] = lit[live.objects[i].type] || live.objects[i].lampCount != 0;
  }
  for (std::size_t type = 0; type < present.size(); ++type) {
    if (!present[type]) continue;
    if (!census[type]) census[type] = Seen{tick, tick, 0, 0};
    census[type]->last = tick;
    census[type]->ticks += 1;
    census[type]->lamps += lit[type] ? 1 : 0;
  }
}

void printTypes(const Census& census) {
  for (std::size_t type = 0; type < census.size(); ++type) {
    if (!census[type]) continue;
    std::printf("type %zu first %llu last %llu ticks %llu with lamps %llu\n", type, static_cast<unsigned long long>(census[type]->first), static_cast<unsigned long long>(census[type]->last),
                static_cast<unsigned long long>(census[type]->ticks), static_cast<unsigned long long>(census[type]->lamps));
  }
}

constexpr float kJumpMetres = 8.0f;   // a scenery vehicle moves a metre or two a tick; more between two ticks of one object is a teleport the interpolation would blend across

// Prints the objects of this tick that the interpolation would blend with the tick before (view::sameSceneryObject) and whose bone 0 moved more than kJumpMetres.
void printJumps(const view::SceneryFacts& before, const view::SceneryFacts& now, std::uint64_t tick) {
  for (std::size_t i = 0; i < now.count; ++i) {
    const view::SceneryObjectFacts* same = view::sameSceneryObject(before, now.objects[i]);
    if (same == nullptr) continue;
    const core::Vec4& a = same->parts[0].row[3];
    const core::Vec4& b = now.objects[i].parts[0].row[3];
    const float dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance > kJumpMetres) {
      std::printf("jump tick %llu type %u slot %u generation %u distance %.2f from %.2f %.2f %.2f to %.2f %.2f %.2f\n", static_cast<unsigned long long>(tick), now.objects[i].type, now.objects[i].slot, now.objects[i].generation, distance,
                  a.x, a.y, a.z, b.x, b.y, b.z);
    }
  }
}

// Steps the replay through tick `options.tick`, filling the census of the types when it is asked for. False (after saying why) when a tick does not step.
bool runToTick(host::PreparedRace& prepared, const Options& options, Census& census) {
  host::HashChain chain;
  auto before = std::make_unique<view::SceneryFacts>();
  for (std::uint64_t tick = 0; tick <= options.tick; ++tick) {
    const host::TickResult stepped = host::stepTick(*prepared.session, prepared.source, tick, chain, std::nullopt);
    if (stepped.kind == host::TickKind::Ended) break;   // the race ended: the census is of the ticks it had
    if (stepped.kind != host::TickKind::Stepped) {
      std::fprintf(stderr, "kamatatool: tick %llu: %s\n", static_cast<unsigned long long>(tick), stepped.message.c_str());
      return false;
    }
    if (options.jumps) {
      printJumps(*before, prepared.session->current().views[0].scenery, tick);
      *before = prepared.session->current().views[0].scenery;
    }
    if (options.types) countTypes(prepared.session->current().views[0].scenery, tick, census);
  }
  return true;
}

// The objects, lamps and beacon of the tick the run ended at, with the draws of the two scenery passes projected the way the picture is.
int printFacts(host::PreparedRace& prepared, const Options& options) {
  const view::ViewFacts& facts = prepared.session->current().views[0];
  const auto built = prepared.frames->build(prepared.session->previous().views[0], facts, 1.0f);
  if (!built.ok() || built.value == nullptr) {
    std::fprintf(stderr, "kamatatool: %s\n", built.ok() ? "the tick has no camera" : built.error.c_str());
    return kExitError;
  }
  const render::CommandStream& stream = *built.value;
  const render::Scene& scene = prepared.frames->scene();
  const core::Mat4 viewProjection = render::cameraMatrices(facts.camera, render::kReferenceAspect, 0.0f, 0.0f).viewProjection;

  std::printf("tick %llu raceTicks %u objects %u\n", static_cast<unsigned long long>(options.tick), facts.raceTicks, static_cast<unsigned>(facts.scenery.count));
  const float origin[3] = {0.0f, 0.0f, 0.0f};
  for (std::size_t i = 0; i < facts.scenery.count; ++i) {
    const view::SceneryObjectFacts& object = facts.scenery.objects[i];
    std::printf("object %zu type %u slot %u generation %u parts %u\n", i, object.type, object.slot, object.generation, object.partCount);
    for (std::size_t part = 0; part < object.partCount; ++part) {
      const core::Vec4& place = object.parts[part].row[3];
      const Screen at = project(viewProjection, origin, object.parts[part]);
      std::printf("  part %zu at %.2f %.2f %.2f screen %.1f %.1f depth %.1f\n", part, place.x, place.y, place.z, at.x, at.y, at.w);
    }
    for (std::size_t k = 0; k < object.lampCount; ++k) {
      const view::SceneryLampFacts& lamp = object.lamps[k];
      const Screen at = project(viewProjection, lamp.place.data(), object.parts[0]);
      std::printf("  lamp %zu screen %.1f %.1f depth %.1f %s levels %u %u sizes %.2f %.2f colour %u %u %u\n", k, at.x, at.y, at.w, lamp.facing ? "facing" : "plain", lamp.levelA, lamp.levelB, lamp.sizeMin, lamp.sizeMul,
                  lamp.colour[0], lamp.colour[1], lamp.colour[2]);
    }
  }
  if (facts.scenery.beacon.lit) {
    const Screen at = project(viewProjection, origin, facts.scenery.beacon.world);
    std::printf("beacon screen %.1f %.1f depth %.1f\n", at.x, at.y, at.w);
  }
  for (const render::PassKind pass : {render::PassKind::SceneObjects, render::PassKind::SceneObjectEnvironment}) {
    const std::vector<render::Draw>& draws = stream.draws[static_cast<std::size_t>(pass)];
    std::printf("pass %s: %zu draws\n", render::kPassInfo[static_cast<std::size_t>(pass)].name, draws.size());
    for (std::size_t d = 0; d < draws.size(); ++d) {
      const render::Draw& draw = draws[d];
      const render::SceneMesh& mesh = scene.meshes[static_cast<std::size_t>(draw.mesh)];
      std::printf("draw %zu transform %u triangles %u\n", d, draw.transform, draw.indexCount / 3);
      for (unsigned t = 0; t < draw.indexCount / 3; ++t) {
        std::printf("tri %zu %u", d, t);
        for (unsigned k = 0; k < 3; ++k) {
          const Screen at = project(viewProjection, mesh.vertices[mesh.indices[draw.firstIndex + 3 * t + k]].position, stream.transforms[draw.transform].world);
          std::printf(" %.2f %.2f %.1f", at.x, at.y, at.w);
        }
        std::printf("\n");
      }
    }
  }
  return kExitOk;
}

}  // namespace

int runSceneryFacts(std::span<const std::string_view> args) {
  Options options;
  if (!parseOptions(args, options)) return kExitError;
  host::RaceOptions race;
  race.replay = options.replay;
  race.threads = options.threads;
  const host::SteadyClock clock;
  auto prepared = host::prepareRace(race, options.disc, clock);
  if (!prepared.ok()) {
    std::fprintf(stderr, "kamatatool: %s\n", prepared.error.c_str());
    return kExitError;
  }
  if (options.tick >= prepared.value.source.ticks()) {
    std::fprintf(stderr, "kamatatool: the replay has %llu ticks, not %llu\n", static_cast<unsigned long long>(prepared.value.source.ticks()), static_cast<unsigned long long>(options.tick + 1));
    return kExitError;
  }
  Census census;
  if (!runToTick(prepared.value, options, census)) return kExitError;
  if (options.jumps) return kExitOk;
  if (options.types) {
    printTypes(census);
    return kExitOk;
  }
  return printFacts(prepared.value, options);
}

}  // namespace kamata::tool

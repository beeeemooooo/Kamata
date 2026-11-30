// The cinematic character against the oracle (capture C3, docs/formats/CINEMATIC.md 7.5): at each captured tick the bones' skin matrices the evaluator makes from the disc's tracks equal the record's (the game's +0x60 of each
// bone record at the entry of 0x22D390), and for every part drawn the skinned positions, lit colours and environment coordinates equal the vector unit's results in the buffers (0x1E24FE0, 0x1E1C5F0, 0x1DE84A0). The
// vertex animations' clocks are replayed from the shot's start: the record's morph weights must equal the clocks'.
// The car rigs' records (events of kind 4, made at the entry of 0x235BA8) are from the same folder or from KAMATA_CINE_C3_CARS (a second capture: the character's shots and the cars' do not overlap): the rigs' skin matrices equal
// the record's too. The capture is made by the oracle's cine hook (oracle branch kamata/oracle-cine, `RRV_ORACLE_CINE`): events.bin and ram.bin in the folder KAMATA_CINE_C3. Exit 77 (skipped, never passed) without it or without the disc.
//
//   kamata_cinematic_character_lockstep_tests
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
#include <set>
#include <span>
#include <string>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "assets/detail/character_mode_registers.h"
#include "assets/cinematic_character_shots.h"
#include "assets/game_files.h"
#include "assets/r5_pack.h"
#include "check.h"
#include "host/cinematic_plan.h"
#include "ui/cinematic/character_rig.h"
#include "ui/cinematic/character_shadow.h"
#include "ui/cinematic/character_shot.h"
#include "view/cinematic_character_facts.h"
#include "ui/cinematic/character_skin.h"

int g_failures = 0;

namespace {

namespace assets = kamata::assets;
namespace ui = kamata::ui;
namespace core = kamata::core;
using Bytes = std::vector<std::uint8_t>;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kRecordBytes = 0xA900;
constexpr std::uint32_t kBoneBase = 0x1AF0, kBoneStride = 0x170;

struct Event {
  std::uint32_t kind = 0, counter = 0;
  std::span<const std::uint8_t> payload;
};

bool readAll(const std::string& path, Bytes& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
  return true;
}

std::uint32_t u32(std::span<const std::uint8_t> b, std::size_t at) {
  std::uint32_t v = 0;
  std::memcpy(&v, b.data() + at, 4);
  return v;
}
std::uint16_t u16(std::span<const std::uint8_t> b, std::size_t at) {
  std::uint16_t v = 0;
  std::memcpy(&v, b.data() + at, 2);
  return v;
}
float f32(std::span<const std::uint8_t> b, std::size_t at) { return std::bit_cast<float>(u32(b, at)); }
core::Mat4 mat(std::span<const std::uint8_t> b, std::size_t at) {
  core::Mat4 m;
  std::memcpy(&m, b.data() + at, sizeof m);
  return m;
}

struct Capture {
  Bytes events, ram, carEvents;
  std::vector<Event> list, carList;
};

bool listEvents(const Bytes& bytes, std::vector<Event>& out) {
  for (std::size_t at = 0; at + 12 <= bytes.size();) {
    Event e;
    e.kind = u32(bytes, at);
    e.counter = u32(bytes, at + 4);
    const std::uint32_t length = u32(bytes, at + 8);
    if (at + 12 + length > bytes.size()) return false;
    e.payload = std::span<const std::uint8_t>(bytes).subspan(at + 12, length);
    out.push_back(e);
    at += 12 + length;
  }
  return true;
}

// The matrices the record's tick had at the entry of 0x22D390 live in blocks after the record: {address, length, bytes}.
struct Tick {
  std::span<const std::uint8_t> record;
  std::map<std::uint32_t, std::span<const std::uint8_t>> blocks;
  std::span<const std::uint8_t> at(std::uint32_t address, std::size_t bytes) const {
    for (const auto& [base, data] : blocks) {
      if (address >= base && address - base + bytes <= data.size()) return data.subspan(address - base, bytes);
    }
    return {};
  }
};

Tick tickOf(const Event& e) {
  Tick t;
  t.record = e.payload.subspan(4, kRecordBytes);
  std::size_t at = 4 + kRecordBytes;
  while (at + 8 <= e.payload.size()) {
    const std::uint32_t base = u32(e.payload, at), length = u32(e.payload, at + 4);
    t.blocks[base] = e.payload.subspan(at + 8, length);
    at += 8 + length;
  }
  return t;
}

struct Stats {
  double worst = 0.0;
  std::uint64_t counted = 0, off = 0, aboveOne = 0, aboveFour = 0;
  void note(double d, double tolerance) {
    worst = std::max(worst, d);
    ++counted;
    if (d > 1.0) ++aboveOne;
    if (d > 4.0) ++aboveFour;
    if (d > tolerance) ++off;
  }
};

}  // namespace

int main() {
  const char* folder = std::getenv("KAMATA_DISC_FOLDER");
  const char* chd = std::getenv("KAMATA_DISC_CHD");
  const char* captureDir = std::getenv("KAMATA_CINE_C3");
  const std::string disc = folder && *folder ? folder : (chd && *chd ? chd : "");
  if (disc.empty() || !captureDir || !*captureDir) {
    std::printf("SKIP: set KAMATA_DISC_FOLDER (or KAMATA_DISC_CHD) and KAMATA_CINE_C3 (the folder with events.bin and ram.bin)\n");
    return kExitSkip;
  }
  Capture cap;
  if (!readAll(std::string(captureDir) + "/events.bin", cap.events) || !readAll(std::string(captureDir) + "/ram.bin", cap.ram)) {
    std::printf("ERROR: no events.bin and ram.bin in %s\n", captureDir);
    return 2;
  }
  if (!listEvents(cap.events, cap.list)) {
    std::printf("ERROR: events.bin ends inside an event\n");
    return 2;
  }
  if (const char* cars = std::getenv("KAMATA_CINE_C3_CARS"); cars && *cars) {
    if (!readAll(std::string(cars) + "/events.bin", cap.carEvents) || !listEvents(cap.carEvents, cap.carList)) {
      std::printf("ERROR: no readable events.bin in %s\n", cars);
      return 2;
    }
  }
  auto game = assets::GameFiles::open(disc);
  if (!game.ok()) {
    std::printf("ERROR: %s\n", game.error.c_str());
    return 2;
  }
  const auto pack = game.value->archive().readUnpacked(game.value->release().cinematic.characterEntry);
  if (!pack.ok()) {
    std::printf("ERROR: %s\n", pack.error.c_str());
    return 2;
  }
  const auto read = assets::readCinematicCharacter(pack.value);
  if (!read.ok()) {
    std::printf("ERROR: %s\n", read.error.c_str());
    return 2;
  }
  const assets::CinematicCharacter& character = read.value;
  const std::span<const std::uint8_t> packBytes = pack.value;
  const auto sectionOffset = [&](std::uint32_t index) { return static_cast<std::size_t>(assets::r5PackSection(packBytes, index).value.data() - packBytes.data()); };
  const auto sectionSize = [&](std::uint32_t index) { return assets::r5PackSection(packBytes, index).value.size(); };

  ui::CharacterSkeleton skeleton;
  skeleton.parent = character.hierarchy.parent;
  skeleton.offsetFromTrack = character.hierarchy.offsetFromTrack;
  for (const auto& o : character.restOffsets) skeleton.restOffset.push_back({o[0], o[1], o[2], o[3]});
  for (const auto& o : character.restOffsetsSecond) skeleton.restPosition.push_back({o[0], o[1], o[2], o[3]});
  // The per-shot facts (docs/formats/CINEMATIC.md 5.3) from the executable's tables, converted as the plan's conversion does (src/host/cinematic_plan.cpp).
  auto exeBytes = assets::readWholeFile(game.value->files(), game.value->release().bootExecutable);
  auto image = exeBytes.ok() ? assets::ExecutableImage::parse(std::move(exeBytes.value)) : core::Outcome<assets::ExecutableImage>::failure(exeBytes.error);
  if (!image.ok()) {
    std::printf("ERROR: %s\n", image.error.c_str());
    return 2;
  }
  // The per-shot facts (docs/formats/CINEMATIC.md 5.3) come through the plan's one conversion (src/host/cinematic_plan.cpp), the function the tool and the screen's caller use.
  const auto plan = kamata::host::cinematicPlanOf(*game.value);
  if (!plan.ok()) {
    std::printf("ERROR: %s\n", plan.error.c_str());
    return 2;
  }
  const std::array<ui::CharacterShotPlan, assets::kCinematicShotSlots>& plans = plan.value.characters;
  const auto drawFacts = assets::readCinematicCharacterDraw(pack.value, character, image.value, game.value->release());
  if (!drawFacts.ok()) {
    std::printf("ERROR: %s\n", drawFacts.error.c_str());
    return 2;
  }
  std::uint64_t extraChecked = 0, extraOff = 0, registerListsChecked = 0, registerListsOff = 0, modesOff = 0;
  // A record's register list for a part (`0x232328`): the entries after the GIF tag's slot, as (value, register); the count is the halfword `+0xA788 + 2 * part`.
  const auto checkRegisters = [&](std::span<const std::uint8_t> bytes, std::size_t record, std::uint32_t part, std::uint32_t mode, std::uint64_t tex0) {
    const std::size_t listAt = record + std::size_t{part} * 0x100 + 0x76F0;
    const std::span<const assets::CharacterRegisterWrite> block = assets::characterModeRegisters(mode);
    const auto entry = [&](std::size_t k) { return std::pair<std::uint64_t, std::uint64_t>{std::uint64_t{u32(bytes, listAt + 16 * k)} | std::uint64_t{u32(bytes, listAt + 16 * k + 4)} << 32,
                                                                                            std::uint64_t{u32(bytes, listAt + 16 * k + 8)} | std::uint64_t{u32(bytes, listAt + 16 * k + 12)} << 32}; };
    ++registerListsChecked;
    bool same = u16(bytes, record + 0xA788 + 2 * part) == 4 + block.size() && entry(1) == std::pair<std::uint64_t, std::uint64_t>{tex0, 7} && entry(2) == std::pair<std::uint64_t, std::uint64_t>{0x60, 0x15} &&
                entry(3) == std::pair<std::uint64_t, std::uint64_t>{0, 9};
    for (std::size_t k = 0; k < block.size() && same; ++k) same = entry(4 + k) == std::pair<std::uint64_t, std::uint64_t>{block[k].value, block[k].reg};
    if (!same) ++registerListsOff;
  };
  std::uint64_t maskTicks = 0, maskOff = 0, placementOff = 0, flagOff = 0, shadowOff = 0, phaseOff = 0;
  std::set<std::uint32_t> shotsSeen;
  Stats lightBasisStats, lightColourStats;
  Stats shadowXY, shadowZ;
  std::uint64_t shadowParts = 0;
  Stats bones, rigs, positionsXY, positionsZ, colours, environment, morphWeights;
  std::uint64_t ticks = 0, parts = 0, byType[4] = {0, 0, 0, 0};
  Tick tick;
  std::vector<core::Mat4> skin;
  std::vector<ui::BoneMatrices> composed;
  kamata::view::CinematicLight portedLight{};   // the light the shot's table gives (ui::characterLight), used for the skinned colours in place of the captured blocks
  for (const Event& e : cap.list) {
    if (e.kind == 1) {
      ++ticks;
      tick = tickOf(e);
      const std::uint32_t k = u32(tick.record, 0xA740), post = u32(tick.record, 0xA74C);
      if (k >= character.rotations.size()) {
        CHECK(false);
        continue;
      }
      const assets::RotationTrack& rot = character.rotations[k];
      const assets::TranslationTrack& tra = character.translations[k];
      const std::uint32_t frame = post == 0 ? rot.frames - 1 : post - 1;
      ui::CharacterFrame f;
      f.angles = std::span<const std::array<std::int16_t, 3>>(rot.angles).subspan(std::size_t{frame} * rot.bones, rot.bones);
      f.offsets = std::span<const std::array<float, 4>>(tra.offsets).subspan(std::size_t{frame} * tra.entries, tra.entries);
      // The per-shot facts at the shot's counter (the record's `post` less one): hide masks, flags, placement, light, shadow.
      {
        std::uint32_t shot = assets::kCinematicShotSlots;
        for (std::uint32_t n = 0; n < assets::kCinematicShotSlots; ++n) {
          if (plans[n].character && plans[n].animation == k) shot = n;
        }
        CHECK(shot < assets::kCinematicShotSlots);
        if (shot < assets::kCinematicShotSlots) {
          shotsSeen.insert(shot);
          if (ticks == 1) {
            // The draw facts against the first record: each part's mode and texture register, and its whole register list (docs/formats/CINEMATIC.md 7.7).
            for (std::uint32_t i = 0; i < 44; ++i) {
              if (u16(tick.record, std::size_t{i} * 0x88 + 0x84) != drawFacts.value.parts[i].mode) ++modesOff;
              const std::uint64_t tex0 = std::uint64_t{u32(tick.record, std::size_t{i} * 0x88)} | std::uint64_t{u32(tick.record, std::size_t{i} * 0x88 + 4)} << 32;
              if (tex0 != character.parts[i].tex0) ++modesOff;
              checkRegisters(tick.record, 0, i, drawFacts.value.parts[i].mode, tex0);
            }
            // The extra records (`0x233AF0`): each one's register list and sizes in the RAM image, and which part points at which (`+8` the prelude, `+0xC` the reflection).
            for (const assets::CharacterExtraRecord& r : assets::characterExtraRecords()) {
              ++extraChecked;
              bool same = u32(cap.ram, r.address + 0x100) == r.entries.size() + 1 && f32(cap.ram, r.address + 0x104) == r.width && f32(cap.ram, r.address + 0x108) == r.height;
              for (std::size_t k = 0; k < r.entries.size() && same; ++k) {
                const std::size_t at = r.address + 0x10 + 16 * k;
                same = (std::uint64_t{u32(cap.ram, at)} | std::uint64_t{u32(cap.ram, at + 4)} << 32) == r.entries[k].value && u32(cap.ram, at + 8) == r.entries[k].reg;
              }
              if (!same) ++extraOff;
            }
            for (std::uint32_t i = 0; i < 44; ++i) {
              const assets::CharacterPartRecords want = assets::characterPartRecords(i);
              if (u32(tick.record, std::size_t{i} * 0x88 + 8) != want.prelude || u32(tick.record, std::size_t{i} * 0x88 + 0xC) != want.environment) ++extraOff;
              if (drawFacts.value.parts[i].prelude.present != (want.prelude != 0) || drawFacts.value.parts[i].environment.present != (want.environment != 0)) ++extraOff;
            }
            // The shadow's record (`0x334ED4`, made once at the start: `0x2334B0`) is in the RAM image.
            const std::size_t shadowRecord = u32(cap.ram, 0x334ED4) & 0x1FFFFFF;
            if (u16(cap.ram, shadowRecord + 0x84) != 5) ++modesOff;
            checkRegisters(cap.ram, shadowRecord, 0, 5, character.extraParts[0].tex0);
          }
          const kamata::view::CinematicCharacterFacts facts = ui::characterFacts(plans[shot], post == 0 ? 0 : post - 1);
          ++maskTicks;
          for (std::uint32_t i = 0; i < 44; ++i) {
            if (facts.hidden[i] != u16(tick.record, std::size_t{i} * 0x88 + 0x82)) ++maskOff;
            if ((facts.extraPassesOff ? 1u : 0u) != u16(tick.record, std::size_t{i} * 0x88 + 0x86)) ++flagOff;
          }
          for (std::size_t axis = 0; axis < 3; ++axis) {
            if (std::bit_cast<std::uint32_t>(facts.placement[axis]) != u32(tick.record, 0x1990 + axis * 4)) ++placementOff;
          }
          if (facts.shadow != (u32(tick.record, 0xA774) != 0)) ++shadowOff;
          const auto matrixError = [&](const core::Mat4& got, std::uint32_t address, Stats& stats) {
            const core::Mat4 want = mat(tick.at(address, 64), 0);
            double worst = 0.0;
            for (int i = 0; i < 16; ++i) worst = std::max(worst, static_cast<double>(std::fabs((&got.row[0].x)[i] - (&want.row[0].x)[i])));
            stats.note(worst, 1e-6);
          };
          portedLight = facts.light;
          matrixError(facts.light.basis, 0x1DE6F80, lightBasisStats);
          matrixError(facts.light.colours, 0x1E24700, lightColourStats);
          if (facts.hasPhases) {
            std::array<std::int32_t, 16> ramTable{};
            std::memcpy(ramTable.data(), cap.ram.data() + u32(tick.record, 0xA734), sizeof ramTable);
            if (ramTable != facts.phases) ++phaseOff;
          }
        }
      }
      const core::Mat4 placement = ui::characterPlacement({f32(tick.record, 0x1990), f32(tick.record, 0x1994), f32(tick.record, 0x1998), 0.0f});
      skin = ui::evaluateBones(skeleton, f, placement);
      CHECK(skin.size() == 64);
      composed.clear();
      const core::Mat4 view = mat(tick.at(0x1E24E80, 64), 0), clip = mat(tick.at(0x1DF06F0, 64), 0), lightBasis = portedLight.basis;
      for (const core::Mat4& m : skin) composed.push_back(ui::composeBoneMatrices(m, view, clip, lightBasis));
      for (std::size_t b = 0; b < skin.size(); ++b) {
        const core::Mat4 want = mat(tick.record, kBoneBase + b * kBoneStride + 0x60);
        const float* a = &skin[b].row[0].x;
        const float* w = &want.row[0].x;
        double worst = 0.0;
        for (int i = 0; i < 16; ++i) worst = std::max(worst, static_cast<double>(std::fabs(a[i] - w[i])));
        bones.note(worst, 0.01);
      }
      continue;
    }
    if (e.kind == 3 && !skin.empty()) {
      // The shadow part (`0x22E1B0`'s entry): section 1's skinned part through the position program, with the character's bones flattened along the light (`0x230FF8`): the positions in the buffer.
      const std::uint32_t count = u32(e.payload, 4);
      const assets::CharacterPart& part = character.extraParts[0];
      ui::PartVertices v;
      v.positions = part.positions;
      v.normals = part.normals;
      v.positionScale = character.extraPartSetHeader.positionScale;
      std::vector<ui::SkinGroup> groups;
      for (const auto& g : part.groups) groups.push_back({g.bones, g.vertexCount});
      v.groups = groups;
      v.weights = part.weights;
      const core::Vec4 lightDirection{f32(tick.at(0x1E2CFE0, 16), 0), f32(tick.at(0x1E2CFE0, 16), 4), f32(tick.at(0x1E2CFE0, 16), 8), 0.0f};
      const std::vector<core::Mat4> matrices = ui::shadowPositionMatrices(skin, f32(tick.record, 0x1994), lightDirection, mat(tick.at(0x1E24E80, 64), 0), mat(tick.at(0x1DF06F0, 64), 0));
      std::vector<core::Vec4> got;
      ui::skinPositions(v, matrices, got);
      CHECK(got.size() == count);
      if (got.size() != count) continue;
      ++shadowParts;
      const std::span<const std::uint8_t> buffer = e.payload.subspan(12, std::size_t{count} * 16);
      for (std::uint32_t i = 0; i < count; ++i) {
        const auto s = ui::screenPosition(got[i]);
        for (int lane = 0; lane < 3; ++lane) {
          const double d = std::abs(static_cast<double>(s[static_cast<std::size_t>(lane)]) - static_cast<std::int32_t>(u32(buffer, std::size_t{i} * 16 + static_cast<std::size_t>(lane) * 4)));
          (lane < 2 ? shadowXY : shadowZ).note(d, lane < 2 ? 2.0 : 32.0);
        }
      }
      continue;
    }
    if (e.kind != 2 || skin.empty()) continue;
    ++parts;
    const std::uint32_t index = u32(e.payload, 0), count = u32(e.payload, 4);
    const std::span<const std::uint8_t> record = tick.record.subspan(std::size_t{index} * 0x88, 0x88);
    const std::uint32_t type = u16(record, 0x68);
    if (type < 4) ++byType[type];
    const assets::CharacterPart& part = character.parts[index];
    ui::PartVertices v;
    v.positions = part.positions;
    v.normals = part.normals;
    v.positionScale = character.partSetHeader.positionScale;
    std::vector<ui::SkinGroup> groups;
    for (const auto& g : part.groups) groups.push_back({g.bones, g.vertexCount});
    v.groups = groups;
    v.weights = part.weights;
    v.rigidBone = u16(record, 0x78);
    std::vector<std::array<std::int16_t, 3>> positionsB;
    std::vector<std::array<float, 3>> normalsA, normalsB;
    const std::uint32_t post = u32(tick.record, 0xA74C);
    const auto frameOf = [](const assets::VertexAnimationPart& p, std::uint32_t frame, std::vector<std::array<std::int16_t, 3>>& pos, std::vector<std::array<float, 3>>& nrm) {
      pos.assign(p.positions.begin() + std::size_t{frame} * p.vertexCount, p.positions.begin() + std::size_t{frame + 1} * p.vertexCount);
      nrm.clear();
      for (std::size_t i = std::size_t{frame} * p.vertexCount; i < std::size_t{frame + 1} * p.vertexCount; ++i) nrm.push_back({p.normals[i][0] / 4096.0f, p.normals[i][1] / 4096.0f, p.normals[i][2] / 4096.0f});
    };
    std::vector<std::array<std::int16_t, 3>> positionsA;
    if (type == 2) {
      // The set the part's frames are in, by the record's pointer into the pack in memory; the clock replayed from the shot's start (one step a tick, `post` ticks).
      const std::uint32_t pointer = u32(record, 0x38);
      const std::uint32_t base = u32(tick.record, 0x1C) - static_cast<std::uint32_t>(sectionOffset(0));
      const assets::VertexAnimationSet* set = nullptr;
      for (std::uint32_t s = assets::kVertexAnimationFirst; s < assets::kVertexAnimationFirst + assets::kVertexAnimationSets && !set; ++s) {
        if (pointer >= base + sectionOffset(s) && pointer < base + sectionOffset(s) + sectionSize(s)) set = &character.vertexAnimations[s - assets::kMorphTargetFirst];
      }
      const assets::VertexAnimationPart* entry = nullptr;
      if (set) {
        for (const auto& p : set->parts) {
          if (p.part == index) entry = &p;
        }
      }
      CHECK(entry != nullptr);
      if (!entry) continue;
      ui::KeyClock clock = ui::startKeyClock(set->firstCounter);
      ui::KeyStep step;
      for (std::uint32_t i = 0; i < post; ++i) step = ui::stepKeyClock(clock, entry->keys, set->lastCounter, set->firstCounter);
      morphWeights.note(std::fabs(static_cast<double>(step.weightA) - f32(record, 0x50)), 1e-6);
      frameOf(*entry, step.frameA, positionsA, normalsA);
      frameOf(*entry, step.frameB, positionsB, normalsB);
      v.positions = positionsA;
      v.normals = normalsA;
      v.morphPositions = positionsB;
      v.morphNormals = normalsB;
      v.weightA = step.weightA;
      v.weightB = 1.0f - step.weightA;
      v.positionScale = set->scale;
    } else if (type == 3) {
      std::array<std::int32_t, 16> table{};
      const std::uint32_t tableAt = u32(tick.record, 0xA734);
      std::memcpy(table.data(), cap.ram.data() + tableAt, sizeof table);
      ui::PhaseClock clock = ui::startPhaseClock();
      for (std::uint32_t i = 0; i < post; ++i) CHECK(ui::stepPhaseClock(clock, table, i));
      morphWeights.note(std::fabs(static_cast<double>(clock.weightB) - f32(tick.record, 0xA728)), 1e-6);
      const auto entryOf = [&](std::uint32_t section) -> const assets::VertexAnimationPart* {
        for (const auto& p : character.vertexAnimations[section - assets::kMorphTargetFirst].parts) {
          if (p.part == index) return &p;
        }
        return nullptr;
      };
      const assets::VertexAnimationPart *a = entryOf(clock.setA), *b = entryOf(clock.setB);
      CHECK(a && b);
      if (!a || !b) continue;
      frameOf(*a, 0, positionsA, normalsA);
      frameOf(*b, 0, positionsB, normalsB);
      v.positions = positionsA;
      v.normals = normalsA;
      v.morphPositions = positionsB;
      v.morphNormals = normalsB;
      v.weightA = static_cast<float>(1.0 - static_cast<double>(clock.weightB));
      v.weightB = clock.weightB;
    }
    std::vector<core::Mat4> position, light, env;
    for (const ui::BoneMatrices& m : composed) {
      position.push_back(m.position);
      light.push_back(m.light);
      env.push_back(m.environment);
    }
    std::vector<core::Vec4> gotP;
    std::vector<std::array<std::int32_t, 4>> gotC;
    ui::skinPositions(v, position, gotP);
    ui::skinColours(v, light, portedLight.colours, gotC);
    const std::span<const std::uint8_t> bufferP = e.payload.subspan(12, std::size_t{count} * 16), bufferC = e.payload.subspan(12 + std::size_t{count} * 16, std::size_t{count} * 16),
                                         bufferU = e.payload.subspan(12 + std::size_t{count} * 32, std::size_t{count} * 16);
    CHECK(gotP.size() == count);
    if (gotP.size() != count) continue;
    for (std::uint32_t i = 0; i < count; ++i) {
      const auto s = ui::screenPosition(gotP[i]);
      for (int lane = 0; lane < 3; ++lane) {
        const double d = std::abs(static_cast<double>(s[static_cast<std::size_t>(lane)]) - static_cast<std::int32_t>(u32(bufferP, std::size_t{i} * 16 + static_cast<std::size_t>(lane) * 4)));
        (lane < 2 ? positionsXY : positionsZ).note(d, lane < 2 ? 2.0 : 32.0);
      }
      for (int lane = 0; lane < 4; ++lane) colours.note(std::abs(static_cast<double>(gotC[i][static_cast<std::size_t>(lane)]) - static_cast<std::int32_t>(u32(bufferC, std::size_t{i} * 16 + static_cast<std::size_t>(lane) * 4))), 1.0);
    }
    const std::uint32_t environmentRecord = u32(record, 0x0C);
    if (environmentRecord != 0) {
      const float half = f32(cap.ram, environmentRecord + 0x104) * 0.5f;
      std::vector<std::array<float, 2>> gotU;
      ui::skinEnvironment(v, type == 1 ? std::span<const core::Mat4>(skin) : std::span<const core::Mat4>(env), half, f32(cap.ram, environmentRecord + 0x108) * 0.5f, gotU);
      for (std::uint32_t i = 0; i < count; ++i) {
        const auto fixed = ui::environmentFixed(gotU[i]);
        for (int lane = 0; lane < 2; ++lane) environment.note(std::abs(static_cast<double>(fixed[static_cast<std::size_t>(lane)]) - static_cast<std::int32_t>(u32(bufferU, std::size_t{i} * 16 + static_cast<std::size_t>(lane) * 4))), 1.0);
      }
    }
  }
  // The car rigs: the records of kind 4 whose flag +0xA748 is set (0x230CC0 evaluates them: the same skeleton function without the rest positions, 10 bones).
  ui::CharacterSkeleton rigSkeleton;
  rigSkeleton.parent = character.carHierarchy.parent;
  rigSkeleton.offsetFromTrack = character.carHierarchy.offsetFromTrack;
  for (const auto& o : character.carRestOffsets) {
    rigSkeleton.restOffset.push_back({o[0], o[1], o[2], o[3]});
    rigSkeleton.restPosition.push_back({});
  }
  std::uint64_t rigRecords = 0;
  for (const std::vector<Event>* list : {&cap.list, &cap.carList}) {
    for (const Event& e : *list) {
      if (e.kind != 4) continue;
      const std::span<const std::uint8_t> record = e.payload.subspan(8, kRecordBytes);
      if (u32(record, 0xA748) == 0) continue;   // the character's record
      const std::uint32_t k = u32(record, 0xA740), post = u32(record, 0xA74C);
      if (k >= character.carRotations.size()) {
        CHECK(false);
        continue;
      }
      ++rigRecords;
      const assets::RotationTrack& rot = character.carRotations[k];
      const assets::TranslationTrack& tra = character.carTranslations[k];
      const std::uint32_t frame = post == 0 ? rot.frames - 1 : post - 1;
      ui::CharacterFrame f;
      f.angles = std::span<const std::array<std::int16_t, 3>>(rot.angles).subspan(std::size_t{frame} * rot.bones, rot.bones);
      f.offsets = std::span<const std::array<float, 4>>(tra.offsets).subspan(std::size_t{frame} * tra.entries, tra.entries);
      const auto matrices = ui::evaluateBones(rigSkeleton, f, ui::characterPlacement({f32(record, 0x1990), f32(record, 0x1994), f32(record, 0x1998), 0.0f}));
      CHECK(matrices.size() == 10);
      for (std::size_t b = 0; b < matrices.size(); ++b) {
        const core::Mat4 want = mat(record, kBoneBase + b * kBoneStride + 0x60);
        const float* a = &matrices[b].row[0].x;
        const float* w = &want.row[0].x;
        double worst = 0.0;
        for (int i = 0; i < 16; ++i) worst = std::max(worst, static_cast<double>(std::fabs(a[i] - w[i])));
        rigs.note(worst, 0.01);
      }
    }
  }
  std::printf("car rig records %llu\n", static_cast<unsigned long long>(rigRecords));
  std::printf("ticks %llu, parts %llu (rigid %llu, skinned %llu, morph %llu, morph+skin %llu)\n", static_cast<unsigned long long>(ticks), static_cast<unsigned long long>(parts), static_cast<unsigned long long>(byType[0]),
              static_cast<unsigned long long>(byType[1]), static_cast<unsigned long long>(byType[2]), static_cast<unsigned long long>(byType[3]));
  const auto line = [](const char* what, const Stats& s) {
    std::printf("%-26s worst %.6g over %llu values, %llu beyond the tolerance\n", what, s.worst, static_cast<unsigned long long>(s.counted), static_cast<unsigned long long>(s.off));
  };
  line("skin matrices (abs)", bones);
  line("morph weights (abs)", morphWeights);
  line("screen x and y (1/16 px)", positionsXY);
  line("screen z (1/16, depth)", positionsZ);
  line("car rig skin matrices", rigs);
  line("lit colours", colours);
  line("environment coordinates", environment);
  std::printf("per-shot facts: %llu ticks of %zu shots; hide mask words off %llu, environment flag %llu, placement bits %llu, shadow %llu, phase tables %llu\n", static_cast<unsigned long long>(maskTicks), shotsSeen.size(),
              static_cast<unsigned long long>(maskOff), static_cast<unsigned long long>(flagOff), static_cast<unsigned long long>(placementOff), static_cast<unsigned long long>(shadowOff), static_cast<unsigned long long>(phaseOff));
  line("shadow x and y (1/16 px)", shadowXY);
  line("shadow z (1/16, depth)", shadowZ);
  std::printf("shadow parts %llu\n", static_cast<unsigned long long>(shadowParts));
  line("light basis (abs)", lightBasisStats);
  line("light colours (abs)", lightColourStats);
  std::printf("draw facts: %llu register lists (44 parts, the shadow) with %llu differences, part modes and texture registers with %llu\n", static_cast<unsigned long long>(registerListsChecked), static_cast<unsigned long long>(registerListsOff),
              static_cast<unsigned long long>(modesOff));
  std::printf("extra passes: %llu records and 44 parts compared with the RAM image, %llu differences\n", static_cast<unsigned long long>(extraChecked), static_cast<unsigned long long>(extraOff));
  CHECK(extraChecked == 8 && extraOff == 0);
  CHECK(registerListsChecked == 45 && registerListsOff == 0 && modesOff == 0);
  CHECK(shadowParts > 0 && shadowXY.off == 0 && shadowZ.off == 0);
  CHECK(maskOff == 0 && flagOff == 0 && placementOff == 0 && shadowOff == 0 && phaseOff == 0 && lightBasisStats.off == 0 && lightColourStats.off == 0);
  CHECK(ticks > 0 && parts > 0);
  CHECK(bones.off == 0 && rigs.off == 0 && morphWeights.off == 0 && positionsXY.off == 0 && positionsZ.off == 0 && colours.off == 0 && environment.off == 0);
  if (g_failures == 0) std::printf("cinematic_character_lockstep: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

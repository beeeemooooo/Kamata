// The opening cinematic's character skinned on the GPU equals the CPU's bit for bit (D875, reversed on 2026-11-24): a character made here (rigid parts, skinned parts of three skin groups with a bone that is none,
// morphing parts of a baked animation, the shadow's part; random vertices, normals, weights and bone angles) is posed on the CPU and as GPU parts for several ticks (the baked animations' and the expression sets' morphs), the skin pass (`render::CharacterSkinPass`) skins
// them, and every float of the two tables is compared (`host::live::compareCharacterTick`), on every hardware adapter with the debug layer on. Also: the pass's `check` refuses what it cannot skin, the division is the
// IEEE one for every kind of w (from zero and the denormals to infinity), the start-up choice (`chooseCharacterSkinning`) takes the GPU when it is exact and the CPU when it is forced or the geometry refuses the GPU
// (a reflection size that is not a power of two, vertices no skin group covers), and a verdict is kept. Exit 77 when no adapter can run the renderer.
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "assets/cinematic_character.h"
#include "assets/cinematic_character_draw.h"
#include "check.h"
#include "host/character_skin_data.h"
#include "host/cinematic_character.h"
#include "host/live/character_skin_check.h"
#include "ui/cinematic/character_skin.h"
#include "render/execute/character_skin_pass.h"
#include "render/frontend/character_geometry.h"
#include "rhi/error.h"

int g_failures = 0;

namespace {

using namespace kamata;

struct Lcg {
  std::uint32_t state;
  std::uint32_t next() { return state = state * 1664525u + 1013904223u; }
  std::int32_t between(std::int32_t low, std::int32_t high) { return low + static_cast<std::int32_t>((next() >> 8) % static_cast<std::uint32_t>(high - low + 1)); }
};

assets::CharacterPart makePart(Lcg& random, std::uint32_t vertices, bool skinned) {
  assets::CharacterPart part;
  part.skinned = skinned;
  for (std::uint32_t v = 0; v < vertices; ++v) {
    part.positions.push_back({static_cast<std::int16_t>(random.between(-3000, 3000)), static_cast<std::int16_t>(random.between(-3000, 3000)), static_cast<std::int16_t>(random.between(-3000, 3000))});
    part.normals.push_back({random.between(-4096, 4096) / 4096.0f, random.between(-4096, 4096) / 4096.0f, random.between(-4096, 4096) / 4096.0f});
  }
  if (skinned) {
    const std::uint32_t third = vertices / 3;
    const std::uint32_t counts[3] = {third, third, vertices - 2 * third};
    for (std::uint32_t g = 0; g < 3; ++g) {
      assets::CharacterSkinGroup group;
      group.vertexCount = counts[g];
      for (std::size_t k = 0; k < 4; ++k) group.bones[k] = k == 3 && g == 1 ? std::uint16_t{0xFFFF} : static_cast<std::uint16_t>(random.between(0, 63));   // (a group may name no fourth bone)
      part.groups.push_back(group);
    }
    for (std::uint32_t v = 0; v < vertices; ++v) {   // four bytes that sum to 252 to 255
      std::array<std::uint8_t, 4> w{};
      int left = 252 + random.between(0, 3);
      for (std::size_t k = 0; k < 3; ++k) {
        w[k] = static_cast<std::uint8_t>(random.between(0, left));
        left -= w[k];
      }
      w[3] = static_cast<std::uint8_t>(left);
      part.weights.push_back(w);
    }
  }
  assets::CharacterStrip strip;   // one strip over every vertex, ending a batch
  for (std::uint32_t v = 0; v < vertices; ++v) strip.records.push_back({0, static_cast<std::uint16_t>(v), static_cast<std::uint16_t>(v), 0});
  strip.endsBatch = true;
  part.strips.push_back(strip);
  part.texcoords.push_back({16, 32});
  return part;
}

assets::VertexAnimationPart framesOf(Lcg& random, std::uint16_t part, std::uint32_t vertices, std::uint32_t frames) {
  assets::VertexAnimationPart entry;
  entry.part = part;
  entry.vertexCount = vertices;
  entry.frames = frames;
  for (std::uint32_t f = 0; f < frames; ++f) {
    for (std::uint32_t v = 0; v < vertices; ++v) {
      entry.positions.push_back({static_cast<std::int16_t>(random.between(-3000, 3000)), static_cast<std::int16_t>(random.between(-3000, 3000)), static_cast<std::int16_t>(random.between(-3000, 3000))});
      entry.normals.push_back({static_cast<std::int16_t>(random.between(-4096, 4096)), static_cast<std::int16_t>(random.between(-4096, 4096)), static_cast<std::int16_t>(random.between(-4096, 4096))});
    }
  }
  entry.keys = {0, 3, 6, 9};
  return entry;
}

assets::CinematicCharacter makeCharacter(Lcg& random) {
  assets::CinematicCharacter c;
  for (std::uint32_t i = 0; i < assets::kCharacterDrawParts; ++i) c.parts.push_back(makePart(random, 37 + i, i < 34));
  c.extraParts.push_back(makePart(random, 52, true));
  c.partSetHeader.positionScale = 1.0f / 16.0f;
  c.extraPartSetHeader.positionScale = 1.0f / 16.0f;
  c.hierarchy.parent.assign(assets::kCharacterBones, -1);
  c.hierarchy.offsetFromTrack.assign(assets::kCharacterBones, 0);
  c.restOffsets.assign(assets::kCharacterBones, {0.0f, 0.0f, 0.0f, 1.0f});
  c.restOffsetsSecond.assign(assets::kCharacterBones, {0.0f, 0.0f, 0.0f, 1.0f});
  for (int track = 0; track < 2; ++track) {
    assets::RotationTrack rotation;
    rotation.bones = assets::kCharacterBones;
    rotation.frames = 100;
    for (std::uint32_t f = 0; f < rotation.frames; ++f) {
      for (std::uint32_t b = 0; b < assets::kCharacterBones; ++b) rotation.angles.push_back({static_cast<std::int16_t>(random.between(-20000, 20000)), static_cast<std::int16_t>(random.between(-20000, 20000)), static_cast<std::int16_t>(random.between(-20000, 20000))});
    }
    c.rotations.push_back(rotation);
    assets::TranslationTrack translation;
    translation.frames = rotation.frames;
    c.translations.push_back(translation);
  }
  c.vertexAnimations.assign(assets::kVertexAnimationFirst - assets::kMorphTargetFirst + assets::kVertexAnimationSets, assets::VertexAnimationSet{});
  for (std::uint32_t k = 0; k < 4; ++k) {   // the baked animations the check's four frames name: a skinned part (2), a rigid one (40) and a part of two frames' morph (5)
    assets::VertexAnimationSet& set = c.vertexAnimations[assets::kVertexAnimationFirst - assets::kMorphTargetFirst + k];
    set.scale = 1.0f / 8.0f;
    set.firstCounter = 0;
    set.lastCounter = 9;
    for (const std::uint16_t part : {2, 5, 40}) set.parts.push_back(framesOf(random, part, 37 + part, 4));
  }
  for (const std::size_t set : {0u, 1u}) c.vertexAnimations[set].parts.push_back(framesOf(random, 0, 37, 1));   // sections 4 and 5, the expression sets the check's phase table morphs between (part 0)
  return c;
}

assets::CinematicCharacterDraw makeDraw() {
  assets::CinematicCharacterDraw draw;
  for (std::uint32_t i = 0; i < assets::kCharacterDrawParts; ++i) {
    draw.parts[i].width = draw.parts[i].height = 8;
    if (i % 3 == 0) {   // a reflection pass for every third part
      draw.parts[i].environment.present = true;
      draw.parts[i].environment.width = 64.0f;
      draw.parts[i].environment.height = 64.0f;
    }
  }
  return draw;
}

struct Rig {
  std::shared_ptr<const assets::CinematicCharacter> character;
  assets::CinematicCharacterDraw draw;
  render::SceneCharacter materials;
  std::shared_ptr<const render::SceneCharacterGeometry> geometry;
  std::unique_ptr<host::CinematicCharacterPoser> poser;
  render::CharacterSkinData data;   // (empty when the GPU is refused)
};

// `reflectionWidth`: the reflection pictures' width (a power of two is the GPU's). `uncovered`: a skinned part whose last two vertices no skin group covers.
bool makeRig(Rig& rig, float reflectionWidth, bool uncovered = false, bool shortWeights = false) {
  Lcg random{12345};
  assets::CinematicCharacter character = makeCharacter(random);
  if (uncovered) character.parts[3].groups.back().vertexCount -= 2;
  if (shortWeights) character.parts[3].weights.resize(character.parts[3].weights.size() - 2);
  rig.character = std::make_shared<const assets::CinematicCharacter>(std::move(character));
  rig.draw = makeDraw();
  for (std::uint32_t i = 0; i < assets::kCharacterDrawParts; i += 3) rig.draw.parts[i].environment.width = reflectionWidth;
  auto built = render::buildCharacterGeometry(*rig.character, rig.draw);
  CHECK(built.ok());
  if (!built.ok()) {
    std::printf("%s\n", built.error.c_str());
    return false;
  }
  rig.geometry = std::make_shared<const render::SceneCharacterGeometry>(std::move(built.value.geometry));
  rig.materials.present = true;
  for (std::uint32_t i = 0; i < assets::kCharacterDrawParts; ++i) {
    rig.materials.parts[i] = {render::MaterialId{3 * i}, render::MaterialId{3 * i + 1}, rig.draw.parts[i].environment.present ? render::MaterialId{3 * i + 2} : render::kNoMaterial};
  }
  rig.materials.shadow = render::MaterialId{1000};
  rig.materials.geometry = rig.geometry;
  if (rig.geometry->gpuRefusal.empty()) {
    auto data = host::buildCharacterSkinData(*rig.character, *rig.geometry);
    CHECK(data.ok());
    if (!data.ok()) return false;
    rig.data = std::move(data.value);
  }
  auto made = host::CinematicCharacterPoser::make(*rig.character, rig.draw, rig.materials);   // (the poser keeps its own copy; the rig keeps the character for the data and the checks)
  CHECK(made.ok());
  if (!made.ok()) return false;
  rig.poser = std::move(made.value);
  return true;
}

int run() {
  Rig rig;
  if (!makeRig(rig, 64.0f)) return 1;
  CHECK(rig.geometry->gpuRefusal.empty() && rig.geometry->slotCount == 37 * 44 + 946 + 52);   // (37 + i vertices a part: 44 * 37 + 0 + ... + 43 = 1628 + 946)
  Rig odd;   // a reflection picture that is not a power of two: the GPU is refused, the CPU path is not
  const view::CinematicFrame firstFrame = host::live::characterSkinCheckFrames()[0];
  render::CharacterTick refusedTick;
  CHECK(makeRig(odd, 48.0f) && !odd.geometry->gpuRefusal.empty() && !odd.poser->pose(firstFrame, refusedTick, host::CharacterSkinning::Gpu).ok() && odd.poser->pose(firstFrame, refusedTick, host::CharacterSkinning::Cpu).ok());
  Rig uncovered;   // a skinned part with vertices no skin group covers (a trailing run of weight zero): refused as well
  CHECK(makeRig(uncovered, 64.0f, true) && uncovered.geometry->gpuRefusal.find("uncovered") != std::string::npos && !uncovered.poser->pose(firstFrame, refusedTick, host::CharacterSkinning::Gpu).ok());
  Rig shortWeights;   // a skinned part whose weight table has fewer rows than its skin groups cover: refused up front, with its reason
  CHECK(makeRig(shortWeights, 64.0f, false, true) && shortWeights.geometry->gpuRefusal.find("weights") != std::string::npos);

  const std::vector<std::string> adapters = rhi::Device::adapters();
  bool ran = false;
  for (std::size_t a = 0; a < adapters.size(); ++a) {
    std::unique_ptr<rhi::Device> device;
    try {
      rhi::DeviceOptions options;
      options.adapter = std::to_string(a);
      options.debug = true;
      device = rhi::Device::create(rhi::builtBackend(), options);
    } catch (const rhi::Error& e) {
      std::printf("adapter %zu (%s): %s\n", a, adapters[a].c_str(), e.what());
      continue;
    }
    ran = true;
    std::printf("adapter %zu: %s\n", a, device->adapterName().c_str());
    try {
      render::CharacterSkinPass pass(*device, render::CharacterSkinData(rig.data), 2);
      host::live::CharacterSkinComparison comparison;
      std::uint32_t label = 0;
      for (const view::CinematicFrame& frame : host::live::characterSkinCheckFrames()) {
        const core::Status s = host::live::compareCharacterTick(*rig.poser, *rig.geometry, pass, frame, label++, comparison);
        CHECK(s.ok());
        if (!s.ok()) std::printf("  %s\n", s.error.c_str());
      }
      std::printf("  %llu floats compared, %llu differ%s%s\n", static_cast<unsigned long long>(comparison.floats), static_cast<unsigned long long>(comparison.differing), comparison.first.empty() ? "" : ": ", comparison.first.c_str());
      CHECK(comparison.exact());

      // What the pass may not be given is refused by `check`, before anything is recorded: a part the character has not, vertices a set has not, a frame past an entry's, a reflection that is not a power of two, matrices
      // that are not 64 a set. A tick with no parts is nothing.
      render::CharacterTick bad;
      bad.matrices.skin.assign(render::kCharacterBones, core::Mat4{});
      bad.skinParts.resize(1);
      bad.skinParts[0].part = 99;
      CHECK(!pass.check(bad).ok() && !pass.run(bad).ok());
      bad.skinParts[0].part = 40;
      bad.skinParts[0].a = {0, 0, 0};   // set 0 (section 4) holds an animation of part 0 only: not of part 40
      CHECK(!pass.check(bad).ok());
      bad.skinParts[0].part = 0;
      CHECK(pass.check(bad).ok());      // part 0's own
      bad.skinParts[0].a = {0, 0, 7};   // a frame past the entry's single frame
      CHECK(!pass.check(bad).ok());
      bad.skinParts[0].part = 40;
      bad.skinParts[0].a = {-1, 0, 0};
      bad.skinParts[0].environment = true;
      bad.skinParts[0].passWidth = 48.0f;
      bad.skinParts[0].passHeight = 64.0f;
      CHECK(!pass.check(bad).ok());
      bad.skinParts[0].passWidth = 64.0f;
      bad.matrices.environment.clear();
      CHECK(!pass.check(bad).ok());   // the environment's matrices are not there
      bad.skinParts[0].environmentFromSkin = true;
      CHECK(pass.check(bad).ok());
      bad.matrices.skin.pop_back();
      CHECK(!pass.check(bad).ok());
      render::CharacterTick none;
      CHECK(pass.check(none).ok() && pass.run(none).ok());

      // Division is the one operation that has to be done in integers: the IEEE 1 / w for every kind of w (zero, denormals, the largest and the smallest normals, the weight sums, negatives, infinities), seen through a
      // rigid part whose bone's matrix makes the blended w of every vertex that value; the world position is the CPU's `normalizeByW` bit for bit (a NaN only needs to be a NaN: its payload is the hardware's).
      {
        constexpr float kInf = std::numeric_limits<float>::infinity();
        const float values[] = {0.0f, -0.0f, 1.0e-40f, -1.0e-40f, std::bit_cast<float>(1u), std::bit_cast<float>(0x007FFFFFu), 1.17549435e-38f, 1.0e-10f, 0.5f, 1.0f, 3.0f, 252.0f, 253.0f, 254.0f, 255.0f, 255.5f, -3.0f, -255.0f, 1.0e30f,
                                std::ldexp(1.0f, 126), std::ldexp(1.0f, 127), 3.0e38f, std::numeric_limits<float>::max(), -std::numeric_limits<float>::max(), kInf, -kInf, std::numeric_limits<float>::quiet_NaN()};
        const std::uint32_t partIndex = 40;   // a rigid part (bone 3)
        const assets::CharacterPart& rigid = rig.character->parts[partIndex];
        const render::CharacterSkinPartData& layout = rig.data.parts[partIndex];
        // Apple GPUs flush FP32 denormals: an operand that is one reads as zero and a denormal result is zero (measured with Metal source, fast math off: 0x00400000 * 256 = 0). The reciprocal itself is exact there
        // (`render_reciprocal_sweep_gpu` passes), but the float multiplies flush: the blended w (`m3.w * 1`) of a denormal w becomes a signed zero, so the reciprocal is infinite, and for a finite w past 2^126 the reciprocal
        // is a denormal that the multiply `p.x * inverse` reads as zero. On Metal the expected value is therefore the CPU's formula with every operand and product flushed to a signed zero (`flushed`); a converter that
        // later preserves denormals, or a regression, then shows as a difference. D3D12 keeps the CPU's bits unchanged. Evidence on game data: the start-up check's 99,570 floats of real frames are bit-equal on the M3 Pro (its own
        // frames only). (Debt row D2049.)
        const bool flushesDenormals = device->backend() == rhi::Backend::Metal;
        const auto flushed = [](float f) { return std::fpclassify(f) == FP_SUBNORMAL ? std::copysign(0.0f, f) : f; };
        for (const float w : values) {
          render::CharacterTick tick;
          core::Mat4 bone = core::identity();
          bone.row[3].w = w;   // (the other rows' w are zero: the blended w is this)
          tick.matrices.skin.assign(render::kCharacterBones, core::identity());
          tick.matrices.skin[assets::kCharacterRigidBone] = bone;
          tick.skinParts.resize(1);
          tick.skinParts[0].part = partIndex;
          tick.skinParts[0].positionScale = 1.0f / 16.0f;
          const auto table = pass.run(tick);
          CHECK(table.ok());
          if (!table.ok()) continue;
          ui::PartVertices vertices;
          vertices.positions = rigid.positions;
          vertices.positionScale = 1.0f / 16.0f;
          vertices.rigidBone = static_cast<std::uint16_t>(assets::kCharacterRigidBone);
          std::vector<core::Vec4> want;
          std::vector<core::Mat4> operands = tick.matrices.skin;   // (on Metal the matrices' denormal entries read as zero before the blend: the shader's `m3.w * 1` reads a denormal w as zero)
          if (flushesDenormals) {
            for (core::Mat4& m : operands)
              for (core::Vec4& row : m.row) row = {flushed(row.x), flushed(row.y), flushed(row.z), flushed(row.w)};
          }
          ui::skinPositions(vertices, operands, want);
          std::uint32_t bad = 0;
          for (std::uint32_t v = 0; v < layout.vertexCount; ++v) {
            core::Vec4 expected = ui::normalizeByW(want[v]);
            if (flushesDenormals) {
              const float inverse = flushed(1.0f / flushed(want[v].w));
              expected = {flushed(flushed(want[v].x) * flushed(inverse)), flushed(flushed(want[v].y) * flushed(inverse)), flushed(flushed(want[v].z) * flushed(inverse)), expected.w};
            }
            const float got[3] = {table.value[layout.slotBase + v].world[0], table.value[layout.slotBase + v].world[1], table.value[layout.slotBase + v].world[2]};
            const float exact[3] = {expected.x, expected.y, expected.z};
            for (int k = 0; k < 3; ++k) {
              const bool bothNaN = std::isnan(got[k]) && std::isnan(exact[k]);
              if (!bothNaN && std::bit_cast<std::uint32_t>(got[k]) != std::bit_cast<std::uint32_t>(exact[k])) ++bad;
            }
          }
          if (bad != 0) std::printf("  w = %.9g: %u of the world coordinates differ from the CPU's\n", static_cast<double>(w), bad);
          CHECK(bad == 0);
        }
      }

      // The start-up choice: the GPU when exact, the CPU when forced or refused, and a verdict kept for the process.
      host::live::CharacterSkinCache cache;
      // (a scene's view of the rig: the poser, the geometry, the data the load made and the mode the check sets)
      const auto choose = [&](Rig& r, host::CharacterSkinSource& source, host::CharacterSkinning& mode, host::CharacterSkinPolicy policy, host::live::CharacterSkinCache& into) {
        return host::live::chooseCharacterSkinning(*device, host::CharacterSkinCheckInput{*r.poser, *r.geometry, source, mode}, 2, policy, into);
      };
      host::CharacterSkinning mode = host::CharacterSkinning::Cpu;
      host::CharacterSkinSource source = host::makeCharacterSkinSource(*rig.character, *rig.geometry);   // (what the scene's load makes)
      CHECK(source.data != nullptr && source.error.empty() && source.fingerprint == rig.data.fingerprint);
      const host::live::CharacterSkinChoice chosen = choose(rig, source, mode, host::CharacterSkinPolicy::Auto, cache);
      std::printf("  %s\n", chosen.why.c_str());
      CHECK(chosen.gpu && chosen.pass != nullptr && chosen.pass == cache.pass.get() && cache.known && cache.gpu && source.data == nullptr && mode == host::CharacterSkinning::Gpu);   // (the pass took the data)
      host::CharacterSkinSource later = host::makeCharacterSkinSource(*rig.character, *rig.geometry);
      mode = host::CharacterSkinning::Cpu;
      const host::live::CharacterSkinChoice again = choose(rig, later, mode, host::CharacterSkinPolicy::Auto, cache);   // (the same character: the cache's pass, nothing checked)
      CHECK(again.gpu && again.pass == chosen.pass && again.why.find("kept") != std::string::npos && later.data == nullptr && mode == host::CharacterSkinning::Gpu);
      // The check in steps over a pass made ahead on another thread (the window's: the loader makes the pass, the drawing thread steps the check a frame a tick): the same verdict as the one-call check, one step a
      // frame of the check, the pass's copies submitted by the first of them; a verdict the cache keeps makes no pass and takes none of the source's data.
      {
        host::live::CharacterSkinCache steppedCache;
        host::CharacterSkinSource steppedSource = host::makeCharacterSkinSource(*rig.character, *rig.geometry);
        host::live::CharacterSkinPrepared prepared;
        std::thread loader([&] { prepared = host::live::prepareCharacterSkinPass(*device, steppedSource, 2, host::CharacterSkinPolicy::Auto, host::live::viewOf(steppedCache)); });
        loader.join();
        CHECK(prepared.pass != nullptr && prepared.failure.empty() && steppedSource.data == nullptr);
        host::CharacterSkinning steppedMode = host::CharacterSkinning::Cpu;
        host::live::CharacterSkinCheckRun run(*device, host::CharacterSkinCheckInput{*rig.poser, *rig.geometry, steppedSource, steppedMode}, 2, host::CharacterSkinPolicy::Auto, steppedCache, std::move(prepared));
        CHECK(!run.done() && steppedMode == host::CharacterSkinning::Cpu);   // (the mode is the CPU's until the last frame decides)
        int steps = 0;
        while (!run.done() && steps < 100) {
          run.step();
          ++steps;
        }
        CHECK(steps == static_cast<int>(host::live::characterSkinCheckFrames().size()));
        CHECK(run.choice().gpu && run.choice().pass == steppedCache.pass.get() && steppedMode == host::CharacterSkinning::Gpu && steppedCache.known && steppedCache.gpu);
        host::CharacterSkinSource keptSource = host::makeCharacterSkinSource(*rig.character, *rig.geometry);
        const host::live::CharacterSkinPrepared none = host::live::prepareCharacterSkinPass(*device, keptSource, 2, host::CharacterSkinPolicy::Auto, host::live::viewOf(steppedCache));
        CHECK(none.pass == nullptr && none.failure.empty() && keptSource.data != nullptr);   // (kept: no pass, the data left for the check to release)
        // A pass made ahead and dropped unused (a load that was abandoned) frees nothing of the RHI on the dropping thread: it retires what it made.
        host::live::CharacterSkinCache emptyCache;
        host::CharacterSkinSource droppedSource = host::makeCharacterSkinSource(*rig.character, *rig.geometry);
        std::thread dropper([&] { (void)host::live::prepareCharacterSkinPass(*device, droppedSource, 2, host::CharacterSkinPolicy::Auto, host::live::viewOf(emptyCache)); });
        dropper.join();
        device->flush();
      }
      host::live::CharacterSkinCache none2;
      host::CharacterSkinSource forcedSource = host::makeCharacterSkinSource(*rig.character, *rig.geometry);
      const host::live::CharacterSkinChoice forced = choose(rig, forcedSource, mode, host::CharacterSkinPolicy::Cpu, none2);
      CHECK(!forced.gpu && forced.pass == nullptr && !forced.why.empty() && !none2.known && mode == host::CharacterSkinning::Cpu);
      host::CharacterSkinSource oddSource = host::makeCharacterSkinSource(*odd.character, *odd.geometry);
      const host::live::CharacterSkinChoice refused = choose(odd, oddSource, mode, host::CharacterSkinPolicy::Auto, none2);
      CHECK(!refused.gpu && refused.why.find("power of two") != std::string::npos && !none2.known);
      host::CharacterSkinSource trailingSource = host::makeCharacterSkinSource(*uncovered.character, *uncovered.geometry);
      const host::live::CharacterSkinChoice trailing = choose(uncovered, trailingSource, mode, host::CharacterSkinPolicy::Auto, none2);
      CHECK(!trailing.gpu && trailing.why.find("uncovered") != std::string::npos);
      for (const rhi::DebugMessage& m : device->takeDebugMessages()) CHECK(!m.error);
    } catch (const rhi::Error& e) {
      std::printf("  FAIL: %s\n", e.what());
      ++g_failures;
    }
  }
  if (!ran) {
    std::printf("no adapter could run the renderer\n");
    return 77;
  }
  return g_failures == 0 ? 0 : 1;
}

}  // namespace

int main() {
  const int code = run();
  if (code == 0) std::printf("host_character_skin_gpu: all checks passed\n");
  return code;
}

#include "host/live/character_skin_check.h"

#include <cstdio>
#include <cstring>

#include "rhi/error.h"

namespace kamata::host::live {
namespace {

std::uint32_t bitsOf(float value) {
  std::uint32_t bits;
  std::memcpy(&bits, &value, sizeof bits);
  return bits;
}

void compareFloat(CharacterSkinComparison& into, std::uint32_t label, std::uint32_t slot, const char* channel, float cpu, float gpu) {
  ++into.floats;
  if (bitsOf(cpu) == bitsOf(gpu)) return;
  ++into.differing;
  if (into.first.empty()) {
    char text[160];
    std::snprintf(text, sizeof text, "tick %u, slot %u, %s: cpu %08x (%.9g), gpu %08x (%.9g)", label, slot, channel, bitsOf(cpu), static_cast<double>(cpu), bitsOf(gpu), static_cast<double>(gpu));
    into.first = text;
  }
}

}  // namespace

core::Status compareCharacterTick(CinematicCharacterPoser& poser, const render::SceneCharacterGeometry& geometry, render::CharacterSkinPass& pass, const view::CinematicFrame& frame, std::uint32_t label,
                                  CharacterSkinComparison& into) {
  render::CharacterTick cpu, gpu;
  if (const core::Status s = poser.pose(frame, cpu, CharacterSkinning::Cpu); !s.ok()) return s;
  if (const core::Status s = poser.pose(frame, gpu, CharacterSkinning::Gpu); !s.ok()) return s;
  const auto skinned = pass.run(gpu);
  if (!skinned.ok()) return core::failed(skinned.error);
  std::vector<render::CharacterVertexGpu> expected(pass.slotCount());   // the CPU's table by slot
  std::size_t at = 0;
  for (const render::CharacterSlotRange& range : cpu.written) {
    if (std::size_t{range.first} + range.count > expected.size() || at + range.count > cpu.table.size()) return core::failed("the CPU's tick writes slots the table does not have");
    for (std::uint32_t i = 0; i < range.count; ++i) expected[range.first + i] = cpu.table[at++];
  }
  // The slots of a GPU part are the geometry's for its part; the CPU wrote exactly those ranges for the parts it shows.
  std::vector<bool> compared(cpu.written.size(), false);
  for (const render::CharacterSkinPart& part : gpu.skinParts) {
    if (part.part >= geometry.parts.size()) return core::failed("a GPU part is not one of the character's");
    const render::CharacterPartLayout& layout = geometry.parts[part.part];
    std::size_t found = cpu.written.size();
    for (std::size_t r = 0; r < cpu.written.size(); ++r) {
      if (cpu.written[r].first == layout.slotBase && cpu.written[r].count == layout.slotCount) found = r;
    }
    if (found == cpu.written.size()) return core::failed("a GPU part's slots are not a range the CPU wrote");
    if (compared[found]) return core::failed("two GPU parts name the same range of slots");
    compared[found] = true;
    for (std::uint32_t v = 0; v < layout.slotCount; ++v) {
      const std::uint32_t slot = layout.slotBase + v;
      const render::CharacterVertexGpu& want = expected[slot];
      const render::CharacterVertexGpu& got = skinned.value[slot];
      for (std::size_t k = 0; k < 3; ++k) compareFloat(into, label, slot, "world", want.world[k], got.world[k]);
      if (part.colour) {
        for (std::size_t k = 0; k < 4; ++k) compareFloat(into, label, slot, "colour", want.colour[k], got.colour[k]);
      }
      if (part.environment) {
        for (std::size_t k = 0; k < 2; ++k) compareFloat(into, label, slot, "uv", want.uv[k], got.uv[k]);
      }
    }
  }
  for (const bool done : compared) {
    if (!done) return core::failed("the CPU wrote a range of slots that no GPU part covers");
  }
  return core::done();
}

std::vector<view::CinematicFrame> characterSkinCheckFrames() {
  std::vector<view::CinematicFrame> frames;
  const std::uint32_t ticks[] = {0, 9, 40, 77, 2};
  for (std::size_t i = 0; i < 5; ++i) {
    view::CinematicFrame frame;
    frame.camera.pose = core::identity();
    view::CinematicCharacterFacts& facts = frame.character;
    facts.present = true;
    facts.shadow = true;
    facts.animation = static_cast<std::uint32_t>(i % 2);
    facts.frame = ticks[i];
    facts.keyAnimation = static_cast<std::int8_t>(i < 4 ? i : -1);   // the baked animations of four shots: the parts they hold morph between key frames
    if (i == 4) {   // the expression sets' morph (the game's type 3): from the shot's first tick to its fifth, section 4 towards section 5
      facts.hasPhases = true;
      facts.phases = {0, 5, -1, 0, 0, 0, 0, 0, 4, 5, 0, 0, 0, 0, 0, 0};
    }
    facts.placement = {0.25f * static_cast<float>(i), -3.5f, 1.75f * static_cast<float>(i + 1)};
    facts.light.basis = core::identity();
    facts.light.basis.row[0] = {0.36f, 0.0f, 0.93f, 0.0f};   // a light that comes from above and aside (the shadow is flattened along it: a light with no vertical part flattens to nothing)
    facts.light.basis.row[1] = {0.8f, 0.6f, 0.0f, 0.0f};
    facts.light.basis.row[2] = {-0.48f, 0.0f, 0.88f, 0.0f};
    facts.light.colours = {{{0.9f, 0.1f, 0.2f, 0.3f}, {0.2f, 0.8f, 0.1f, 0.4f}, {0.1f, 0.3f, 0.7f, 0.5f}, {0.05f, 0.04f, 0.03f, 0.9f}}};
    facts.hidden.fill(0);
    frames.push_back(frame);
  }
  return frames;
}

CharacterSkinCacheView viewOf(const CharacterSkinCache& cache) {
  CharacterSkinCacheView view;
  view.known = cache.known;
  view.fingerprint = cache.fingerprint;
  view.gpu = cache.gpu;
  view.passSlots = cache.pass != nullptr ? cache.pass->frameSlots() : 0;
  return view;
}

CharacterSkinPrepared prepareCharacterSkinPass(rhi::Device& device, CharacterSkinSource& source, unsigned frameSlots, CharacterSkinPolicy policy, const CharacterSkinCacheView& cache) {
  CharacterSkinPrepared prepared;
  if (policy == CharacterSkinPolicy::Cpu || !source.error.empty() || cache.keeps(source.fingerprint, frameSlots) || source.data == nullptr) return prepared;   // (the check will not need a pass)
  const std::unique_ptr<render::CharacterSkinData> data = std::move(source.data);   // freed here, on the caller's thread, whichever way this ends
  try {
    prepared.pass = std::make_unique<render::CharacterSkinPass>(device, std::move(*data), frameSlots, render::CharacterSkinPass::Upload::Later);
  } catch (const rhi::Error& e) {
    if (e.deviceLost) throw;   // the stop path's: a lost device is no verdict on the character
    prepared.failure = e.what();
  }
  return prepared;
}

CharacterSkinCheckRun::CharacterSkinCheckRun(rhi::Device& device, CharacterSkinCheckInput scene, unsigned frameSlots, CharacterSkinPolicy policy, CharacterSkinCache& cache, CharacterSkinPrepared prepared)
    : device_(device), scene_(scene), cache_(cache) {
  CharacterSkinSource& source = scene.source;
  const std::unique_ptr<render::CharacterSkinData> data = std::move(source.data);   // released whichever way this ends
  if (policy == CharacterSkinPolicy::Cpu) {
    choice_.why = "character skinning: CPU (KAMATA_CHARACTER_SKIN=cpu)";
    { conclude(); return; }
  }
  if (!source.error.empty()) {
    choice_.why = "character skinning: CPU (" + source.error + ")";
    { conclude(); return; }
  }
  if (viewOf(cache).keeps(source.fingerprint, frameSlots)) {   // the same character on the same device: the verdict stands
    choice_.gpu = cache.gpu;
    choice_.pass = cache.pass.get();
    choice_.why = cache.why + " (kept from the first load)";
    { conclude(); return; }
  }
  if (data == nullptr && prepared.pass == nullptr && prepared.failure.empty()) {
    choice_.why = "character skinning: CPU (the GPU's data is not at hand)";
    { conclude(); return; }
  }
  cache = {};
  if (!prepared.failure.empty()) {   // the pass could not be made ahead: said as the check says it (and not kept, so that the next load tries again)
    choice_.why = "character skinning: CPU (the GPU pass could not be made: " + prepared.failure + ")";
    { conclude(); return; }
  }
  try {
    pass_ = prepared.pass != nullptr ? std::move(prepared.pass) : std::make_unique<render::CharacterSkinPass>(device, std::move(*data), frameSlots);
    cache.known = true;
    cache.fingerprint = source.fingerprint;
    frames_ = characterSkinCheckFrames();
  } catch (const rhi::Error& e) {
    if (e.deviceLost) throw;
    cache = {};   // a failed pass is not kept either: the next load tries again
    choice_.why = std::string("character skinning: CPU (the GPU pass could not be made: ") + e.what() + ")";
    { conclude(); return; }
  }
}

void CharacterSkinCheckRun::conclude() {
  done_ = true;
  scene_.mode = choice_.gpu ? CharacterSkinning::Gpu : CharacterSkinning::Cpu;
}

void CharacterSkinCheckRun::step() {
  if (done_) return;
  try {
    if (const core::Status s = compareCharacterTick(scene_.poser, scene_.geometry, *pass_, frames_[next_], static_cast<std::uint32_t>(next_), comparison_); !s.ok()) {
      cache_.why = choice_.why = "character skinning: CPU (the GPU check could not run: " + s.error + ")";
      return conclude();
    }
    if (++next_ < frames_.size()) return;
    if (!comparison_.exact()) {
      cache_.why = choice_.why = "character skinning: CPU (the GPU's floats differ from the CPU's in " + std::to_string(comparison_.differing) + " of " + std::to_string(comparison_.floats) + ": " + comparison_.first + ")";
      return conclude();
    }
    cache_.gpu = choice_.gpu = true;
    cache_.why = choice_.why = "character skinning: GPU (" + std::to_string(comparison_.floats) + " floats of the check equal the CPU's bit for bit on " + device_.adapterName() + ")";
    cache_.pass = std::move(pass_);
    choice_.pass = cache_.pass.get();
    conclude();
  } catch (const rhi::Error& e) {
    if (e.deviceLost) throw;   // the stop path's: a lost device is no verdict on the character
    cache_ = {};               // a failed pass is not kept either: the next load tries again
    choice_.why = std::string("character skinning: CPU (the GPU pass could not be made: ") + e.what() + ")";
    conclude();
  }
}

CharacterSkinChoice chooseCharacterSkinning(rhi::Device& device, CharacterSkinCheckInput scene, unsigned frameSlots, CharacterSkinPolicy policy, CharacterSkinCache& cache) {
  CharacterSkinCheckRun run(device, scene, frameSlots, policy, cache, {});
  while (!run.done()) run.step();
  return run.choice();
}

}  // namespace kamata::host::live

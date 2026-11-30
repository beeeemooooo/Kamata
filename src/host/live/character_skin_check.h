#pragma once
// Where the opening cinematic's character is skinned (D875, reversed by the owner on 2026-11-24, D2000): on the GPU when the GPU gives the CPU's floats bit for bit, else on the CPU. The GPU's results depend on the
// adapter's driver (a fused multiply-add or a loose divide would change them), so the host checks before it trusts them: it poses a few ticks both ways, skins the GPU's parts with the skin pass and compares every
// float of the table with the CPU's (`compareCharacterTick`). `chooseCharacterSkinning` does it at start-up and says which path to take and why; the tests and `kamatatool character-skin-check` call the comparison over
// the game's own ticks. The verdict, and the pass that earned it, are kept for the process (`CharacterSkinCache`, in `CinematicPictures`, which outlives the scenes and owns the pass; the executor borrows it): a later
// load of the same character on the same device takes them and checks nothing again.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "core/outcome.h"
#include "host/character_skin_check_input.h"
#include "host/character_skin_data.h"
#include "host/character_skin_policy.h"
#include "host/cinematic_character.h"
#include "render/execute/character_skin_pass.h"
#include "render/frontend/character_geometry.h"
#include "rhi/gpu.h"
#include "view/cinematic_frame.h"

namespace kamata::host::live {

// What a comparison found: the floats compared (the world position of every skinned vertex, the lit colour of every part's, the reflection's coordinates of every vertex that has them) and those that differ in a bit.
struct CharacterSkinComparison {
  std::uint64_t floats = 0, differing = 0;
  std::string first;   // the first difference: the tick's number given by the caller, the slot, the channel, the two values' bits
  bool exact() const { return differing == 0 && floats != 0; }
};

// Poses `frame` on the CPU and as GPU parts, skins them with `pass`, and adds the comparison of the two tables to `into`. The slots of each GPU part are those of `geometry` (the static rows' own), and every range the
// CPU wrote must be one a GPU part covers: a part the GPU left out is a failure, not a smaller comparison. Fails for a frame the poser refuses, a character the GPU may not skin (`SceneCharacterGeometry::gpuRefusal`) or a pass
// the parts do not fit. `label` names the frame in `into.first`.
core::Status compareCharacterTick(CinematicCharacterPoser& poser, const render::SceneCharacterGeometry& geometry, render::CharacterSkinPass& pass, const view::CinematicFrame& frame, std::uint32_t label,
                                  CharacterSkinComparison& into);

// A few frames that exercise every part kind with the character's own data (every part shown, rigid, skinned and morphing by the baked animations and by the expression sets' phase table, the shadow, a light with
// distinct rows): facts the start-up check poses.
std::vector<view::CinematicFrame> characterSkinCheckFrames();

struct CharacterSkinChoice {
  bool gpu = false;
  render::CharacterSkinPass* pass = nullptr;   // the pass to lend the recorder when `gpu`: the cache's, which outlives the recorder
  std::string why;                              // one line for the log: the path and, for the CPU, the reason
};

// What was found for a character on a device: kept by whoever outlives the scenes. Only the comparison's verdicts are kept (the GPU's floats equal the CPU's, or they differ, or the check could not compare): a device
// failure is not a verdict (a lost device is thrown on, a failed pass is tried again at the next load).
struct CharacterSkinCache {
  bool known = false;
  std::uint64_t fingerprint = 0;   // of the data the verdict is for (`render::CharacterSkinData::fingerprint`)
  bool gpu = false;
  std::string why;
  std::unique_ptr<render::CharacterSkinPass> pass;   // the pass that was checked (when `gpu`)
};

// What a loader thread needs of the cache to know whether the check will want a pass: a copy taken on the drawing thread (the cache is that thread's, and changes at each check).
struct CharacterSkinCacheView {
  bool known = false;
  std::uint64_t fingerprint = 0;
  bool gpu = false;
  unsigned passSlots = 0;   // the frame slots of the kept pass (0: none)
  // The verdict stands for `fingerprint`'s data and a caller with `frameSlots` slots (the check's own rule).
  bool keeps(std::uint64_t forFingerprint, unsigned frameSlots) const { return known && fingerprint == forFingerprint && (!gpu || passSlots >= frameSlots); }
};
CharacterSkinCacheView viewOf(const CharacterSkinCache& cache);

// The skin pass the check will want, made ahead, on any thread (a loader's: the pass's buffers are 7 ms of packing and copying, not to be paid on the drawing thread, whose copy list the pass makes later, in the first step of
// the check). Takes `source`'s data when it makes the pass, else leaves it. A pass that could not be made says why in `failure` (a lost device is thrown). Nothing is made when the check will not need one (the policy,
// a source with an error or without data, a verdict `cache` keeps).
struct CharacterSkinPrepared {
  std::unique_ptr<render::CharacterSkinPass> pass;
  std::string failure;
};
CharacterSkinPrepared prepareCharacterSkinPass(rhi::Device& device, CharacterSkinSource& source, unsigned frameSlots, CharacterSkinPolicy policy, const CharacterSkinCacheView& cache);

// The check in steps, so that each is a few milliseconds on the drawing thread (one frame of the check: about 1.4 ms) instead of one call of 20: the constructor does what takes no GPU work (the policy, a kept
// verdict, the pass, a made one taken from `prepared`) and is `done` when that decides; `step` compares the next frame, and the last one decides. Submit thread. `scene` and `cache` outlive it. When done the
// scene's mode is set and `choice` says what to do; nothing of the scene's mode changes before.
class CharacterSkinCheckRun {
 public:
  CharacterSkinCheckRun(rhi::Device& device, CharacterSkinCheckInput scene, unsigned frameSlots, CharacterSkinPolicy policy, CharacterSkinCache& cache, CharacterSkinPrepared prepared);
  ~CharacterSkinCheckRun() {
    if (!done_) cache_ = {};   // an aborted check leaves no verdict (its cache entry was made before the frames were compared)
  }
  bool done() const { return done_; }
  void step();
  const CharacterSkinChoice& choice() const { return choice_; }

 private:
  void conclude();

  rhi::Device& device_;
  CharacterSkinCheckInput scene_;
  CharacterSkinCache& cache_;
  std::unique_ptr<render::CharacterSkinPass> pass_;
  std::vector<view::CinematicFrame> frames_;
  std::size_t next_ = 0;
  CharacterSkinComparison comparison_;
  CharacterSkinChoice choice_;
  bool done_ = false;
};

// Unless `cache` holds the verdict for the same data (`scene.source`, the load's `makeCharacterSkinSource` of `scene.poser`'s character), makes the skin pass (with `frameSlots` slots, from the source's data, which it
// takes), runs the check and chooses, and sets `scene.mode` to the choice. The CPU when `policy` is Cpu, when the source has no data (the geometry refuses the GPU or the data could not be made: `source.error`), when
// the device fails to build the pass or when any float differs. A lost device is thrown (`rhi::Error` with `deviceLost`), as everywhere else. The source's data is released either way. Submit thread. The check waits
// for the GPU a few times; a verdict taken from `cache` waits for nothing and takes no work but a comparison of fingerprints.
CharacterSkinChoice chooseCharacterSkinning(rhi::Device& device, CharacterSkinCheckInput scene, unsigned frameSlots, CharacterSkinPolicy policy, CharacterSkinCache& cache);

}  // namespace kamata::host::live

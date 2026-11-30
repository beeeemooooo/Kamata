#pragma once
// The opening cinematic's character skinned on the GPU (D875, reversed by the owner on 2026-11-24, D2000): a compute pass, run before the scene's, that makes the tick's table of skinned vertices (`CharacterTick::table`'s
// entries: the world position, the lit colour and the reflection's coordinates of each slot) from the tick's parts and matrices and the static data (`CharacterSkinData`: the rest vertices, every frame of every vertex
// animation, the weights, the skin groups' runs). The results are bit for bit what the CPU's functions give (`ui::skinPositions`, `skinColours`, `skinEnvironment`; character_skin.hlsl says how); the tests and the start-up
// check compare them (`run`). The pass does all the packing the shader reads: the 16-bit packed vertices at construction, the jobs and matrices each frame.
//
// The static data is made resident when the pass is made (about 5 MiB for the character on the disc), by one copy list that is not waited for. Each frame slot has its own upload buffers for the tick's inputs (about 20 KB)
// and its own table (40 bytes a slot: 0.45 MiB for the disc's character), so a frame's pass never waits for the last frame's vertex reads. The table is the vertex shader's `StructuredBuffer`: `record` leaves it in the state
// the scene's pass reads.
//
// **Whose it is.** The host's cache of the check's verdict (`host::live::CharacterSkinCache`, in `CinematicPictures`) owns the pass; an executor borrows it (`Executor::setCharacterSkin`) and
// the owner outlives the executors that borrow it. Dropping the pass retires every buffer, set and the pipeline at the device's current mark (no wait), so frames of an executor that was replaced may still be in flight.
#include <cstdint>
#include <memory>
#include <vector>

#include "core/outcome.h"
#include "core/status.h"
#include "render/frontend/character_skin_data.h"
#include "render/frontend/character_tick.h"
#include "rhi/gpu.h"

namespace kamata::render {

class CharacterSkinPass {
 public:
  // Makes the pipeline and the static buffers from `data` (moved: its pools are freed once packed and copied) and submits their copies (no wait: the pass's first dispatch follows them on the queue). `frameSlots` is the number
  // of frames the caller keeps in flight. Submit thread. Throws rhi::Error for a device failure.
  CharacterSkinPass(rhi::Device& device, CharacterSkinData&& data, unsigned frameSlots);
  // The same on a loader thread (`createBuffer` and the pipelines are safe from any thread; the packing and the staging of the 5 MiB are what costs, 7 ms): the copy list is not made, and `submitUploads` makes it on
  // the submit thread. A pass dropped before that retires what it made at fence 0, on any thread. `run` submits the copies first if nobody has; `record` needs them submitted (`Executor::setCharacterSkin` does it), as it must not begin a list inside the caller's.
  enum class Upload : bool { Now, Later };
  CharacterSkinPass(rhi::Device& device, CharacterSkinData&& data, unsigned frameSlots, Upload when);
  // Submits the static buffers' copies that an `Upload::Later` pass has not (no wait: the first dispatch follows them on the queue). Submit thread; nothing when they are submitted.
  void submitUploads();
  ~CharacterSkinPass();
  CharacterSkinPass(const CharacterSkinPass&) = delete;
  CharacterSkinPass& operator=(const CharacterSkinPass&) = delete;

  // Whether `tick`'s parts and matrices are what the pass can skin: the parts name vertices, weights and slots the data has, the reflection pictures' sizes are powers of two, and the matrices are the sets the parts
  // read (64 a set), and no more parts and thread groups than a tick holds. A tick with no parts passes. `record` takes only a tick that has passed.
  core::Status check(const CharacterTick& tick) const;

  // Packs the tick's jobs, matrices and thread groups into slot `slot`'s upload buffers (the caller has waited for the slot's last frame) and records the dispatch into `cl`, in a GPU scope named `skin`
  // (pass_names.h), then declares the slot's table readable for the vertex stage. Nothing for a tick with no parts. The tick must have passed `check`; `slot` is below `frameSlots`.
  void record(rhi::CommandList& cl, const CharacterTick& tick, unsigned slot);

  // The table of `slot`, which the scene's descriptor set reads as a structured buffer of `CharacterVertexGpu`.
  rhi::Buffer& table(unsigned slot) const;
  std::uint32_t slotCount() const;
  unsigned frameSlots() const;

  // Skins `tick` on slot 0 alone, submits and waits, and returns the whole table (the entries the parts did not write are whatever the table held). For the tests and the start-up check; never in a frame.
  core::Outcome<std::vector<CharacterVertexGpu>> run(const CharacterTick& tick);

 private:
  struct Bare {};
  CharacterSkinPass(rhi::Device& device, CharacterSkinData&& data, Bare);   // only the impl: a constructor that delegates here has an object to destroy when it throws
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace kamata::render

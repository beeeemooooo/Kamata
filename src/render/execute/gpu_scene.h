#pragma once
// The scene on the GPU (K3 plan 3.6): the meshes in one vertex and one index buffer, the textures with their mip levels, the material table as a
// structured buffer. Made once at load from the prepared scene; the logical ids of the command stream index these tables. Everything is in GPU memory
// and has been copied by the time `uploadScene` returns (it waits for its own copies).
#include <cstdint>
#include <memory>
#include <vector>

#include "render/execute/upload_ring.h"
#include "render/frontend/scene.h"
#include "rhi/gpu.h"

namespace kamata::render {

// The bytes of a material's row in the table (scene.hlsl's MaterialGpu).
constexpr std::uint32_t kMaterialGpuBytes = 48;

// Where a mesh's vertices and indices start in the shared buffers, and how many indices it has (the executor checks a draw against it).
struct MeshPlacement {
  std::int32_t baseVertex = 0;
  std::uint32_t firstIndex = 0;
  std::uint32_t indexCount = 0;
};

struct GpuScene {
  std::shared_ptr<rhi::Buffer> vertices;
  std::shared_ptr<rhi::Buffer> indices;
  std::vector<MeshPlacement> meshes;                       // by MeshId
  std::vector<std::shared_ptr<rhi::Texture>> textures;     // by TextureId: the colour (RGBA8, or BC7 for a compressed texture)
  std::vector<std::shared_ptr<rhi::Texture>> alphaPlanes;  // by TextureId: a compressed texture's alpha (R8); null for an RGBA8 texture (its alpha entry is `opaqueAlpha`)
  std::shared_ptr<rhi::Texture> opaqueAlpha;               // one R8 texel of 255: the alpha entry of every RGBA8 texture (execute_layout.h, SCENE_TEXTURE_ALPHA)
  std::shared_ptr<rhi::Buffer> materials;                  // MaterialGpu per MaterialId (execute_layout.h, scene.hlsl)
  std::uint32_t materialCount = 0;
  std::uint32_t characterSlots = 0;                        // the opening cinematic's character's slots (`SceneCharacterGeometry::slotCount`); 0 for every other scene
};

// A scene's resources made and its small buffers staged, the copies not yet recorded: the part of the upload that needs no submit thread (`createBuffer` and `createTexture` are safe from any thread), so that a scene
// can be made on a loader thread while the frames go on, and only `recordSlice` (and the submit that follows it) is the submit thread's. Throws rhi::Error for a device failure and for a scene that cannot be uploaded: a
// texture whose levels are not the halving chain of the first, or a material that names a texture the scene does not hold.
//
// **The textures go through a ring** (docs/status/k8/memory.md P5): an upload buffer of at most `kTextureRingBytes` (or twice the largest level, if larger) instead of one buffer of the whole scene's texels (1.3 GB for a
// race). Each slice copies its levels' texels from `scene` into free room of the ring and records their copies; room comes back when the GPU passes the fence of the list that used it (`submitted`). So **`scene`'s
// texels are read until the last slice is recorded** (`done`): the scene must outlive the upload and keep its texels until then (a level whose texels are gone is refused, rhi::Error, never copied as garbage).
class StagedUpload {
 public:

  // `ringBytes`: the ring's room (the tests make it small, so that the textures wrap round it and wait for it).
  // `ring`: a ring made for an earlier upload and finished with (the GPU has passed its last copy), used again when it is big enough, so that a caller that loads the same scene again does not pay its free in the driver.
  StagedUpload(rhi::Device& device, const Scene& scene, std::uint64_t ringBytes = kTextureRingBytes, std::shared_ptr<rhi::Buffer> ring = nullptr);
  ~StagedUpload();
  StagedUpload(const StagedUpload&) = delete;
  StagedUpload& operator=(const StagedUpload&) = delete;

  // The next slice of the copies into `cl` (open, the caller's): whole buffers and whole texture levels until `budget` bytes have been recorded, at least one piece unless the ring has no room for the next level
  // (the GPU has not passed the lists that use it: then nothing of the textures is recorded, and the next call goes on). Never waits. True when nothing is left. The caller submits `cl` and says its fence
  // (`submitted`) before the next call.
  bool recordSlice(rhi::CommandList& cl, std::uint64_t budget);
  // The fence value the GPU reaches after the list the last `recordSlice` recorded into: the ring's room it used comes back once the GPU passes it.
  void submitted(std::uint64_t fence);
  // Whether every copy has been recorded.
  bool done() const;
  // Whether the next `recordSlice` would record something: false only when the ring has no room for the next texture level yet (no list need be begun and submitted for nothing). An empty ring always
  // says true: a level that has no room even then is refused by that `recordSlice` (rhi::Error), since no wait would ever make room for it (issue #27).
  bool canRecord();
  // Blocks until the GPU has passed the oldest list that holds room of the ring (nothing when none does): for a caller that must finish the upload now (`uploadScene`, `Executor::replaceScene`).
  void waitForRoom();
  std::uint64_t bytes() const;   // everything the copies move
  std::vector<std::shared_ptr<rhi::Object>> staging() const;
  // The staging buffers, moved out: the upload holds none after. For the caller that retires them: the retire queue must be their last owner, or it cannot park them (`RetireQueue::collect` parks an object only when it
  // holds the only reference), and the one that drops the last reference pays the driver's free of each (about a millisecond for a big buffer, 23 ms for a scene's) on its own thread, which stalls the drawing thread's driver calls.
  std::vector<std::shared_ptr<rhi::Object>> takeStaging();   // (the ring's entry is null when `takeRing` took it)
  std::shared_ptr<rhi::Object> takeRing();                   // the texture ring alone: its free is the one that costs (128 MiB), so a caller may choose when it lands
  const GpuScene& scene() const { return gpu_; }   // the resources while they are still the upload's (their copies recorded, not taken): what a build over the buffers reads before the scene is swapped in
  GpuScene take() { return std::move(gpu_); }   // the resources, once the copies are recorded
  // For a scene that is dropped before it is taken (a failed swap): gives its destination resources to the device's retire queue, so that they are freed after `fence`, the last list that copies into them.
  void retireDestinations(rhi::Device& device, std::uint64_t fence);

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
  GpuScene gpu_;
};

// The whole upload on the submit thread: made, copied through the ring (waiting for its room) and waited for.
GpuScene uploadScene(rhi::Device& device, const Scene& scene);

}  // namespace kamata::render

#include "render/execute/bc7_gpu_encoder.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <stdexcept>

#include "g_bc7_encode_cs.h"
#include "render/execute/bc7_encode_layout.h"
#include "render/frontend/scene.h"

namespace kamata::render {

namespace {

constexpr rhi::Layout kLayout = rhi::makeLayout("bc7-encode", /*graphics*/ false, {rhi::constantsParam(0, BC7_ROOT_WORDS)});

// The blocks one submission encodes at most (a level with more is one submission of its own), so that a load's encode beside the frames shares the GPU in small pieces: about 0.7 ms of the RTX 5070
// Ti and 5 ms of the Deck (a race's 11 million blocks in 116 ms and 844 ms of GPU time). Each submission is also a round of recording and waiting: a race's encode on the PC took 318 ms in pieces of
// 32768 blocks, 203 ms in these, 162 ms in 131072 (whose 10 ms on the Deck could make a menu's picture late while its cars load).
constexpr std::uint64_t kBatchBlocks = 65536;

static_assert(Bc7GpuEncoder::kMaxLevelBlocks == 65535ull * BC7_GROUP_SIZE);

std::uint64_t blocksOf(const SceneTextureLevel& level) { return std::uint64_t{(level.width + 3) / 4} * ((level.height + 3) / 4); }

}  // namespace

struct Bc7GpuEncoder::Impl {
  explicit Impl(rhi::Device& d) : device(d) {}
  rhi::Device& device;
  std::shared_ptr<rhi::Pipeline> pipeline;

  // The buffers of one submission, kept between calls (freeing upload memory costs the driver time) and grown when a level needs more. Two of them: the processor fills one and reads the other's
  // blocks back while the GPU encodes (a race's copies in and out are a quarter of the Deck's encode).
  struct Slot {
    std::uint64_t capacityBlocks = 0;
    std::shared_ptr<rhi::Buffer> source, blocks, readback;
    std::shared_ptr<rhi::DescriptorSet> set;
    std::uint64_t fence = 0;                               // the GPU is done with the slot's last submission at this value
    std::vector<const SceneTextureLevel*> levels;         // that submission's levels, whose blocks are not read back yet (empty: none)
  };
  std::array<Slot, 2> slots;

  void retire(std::shared_ptr<rhi::Object> o, bool teardown) {
    if (teardown) device.retireForTeardown(std::move(o));
    else device.retire(std::move(o));
  }

  // `teardown`: from the destructor, never throwing.
  void release(Slot& slot, bool teardown) {
    for (std::shared_ptr<rhi::Buffer>* b : {&slot.source, &slot.blocks, &slot.readback}) {
      if (*b) retire(std::move(*b), teardown);
    }
    if (slot.set) retire(std::move(slot.set), teardown);
    slot.capacityBlocks = 0;
  }

  // (Called once the GPU is done with the slot: its buffers may go.)
  void reserve(Slot& slot, std::uint64_t needBlocks) {
    if (needBlocks <= slot.capacityBlocks) return;
    release(slot, false);
    const std::uint64_t capacity = std::max(needBlocks, kBatchBlocks);
    rhi::BufferDesc sourceDesc;
    sourceDesc.bytes = capacity * 16 * 4;   // (16 texels a block, a word each; a level smaller than a block uses less)
    sourceDesc.mem = rhi::Memory::Upload;
    sourceDesc.usage = rhi::UseShaderRead;
    sourceDesc.name = "bc7 encode source";
    slot.source = device.createBuffer(sourceDesc);
    rhi::BufferDesc blocksDesc;
    blocksDesc.bytes = capacity * 16;
    blocksDesc.usage = rhi::UseShaderWrite | rhi::UseCopySrc;
    blocksDesc.initial = rhi::UseShaderWrite;
    blocksDesc.name = "bc7 encode blocks";
    slot.blocks = device.createBuffer(blocksDesc);
    rhi::BufferDesc readbackDesc;
    readbackDesc.bytes = capacity * 16;
    readbackDesc.mem = rhi::Memory::Readback;
    readbackDesc.name = "bc7 encode readback";
    slot.readback = device.createBuffer(readbackDesc);
    slot.set = device.createDescriptorSet(BC7_SET_COUNT, "bc7 encode");
    slot.set->setBuffer(BC7_SET_SOURCE, slot.source.get(), static_cast<std::uint32_t>(capacity * 16), 0);
    slot.set->setBuffer(BC7_SET_BLOCKS, slot.blocks.get(), static_cast<std::uint32_t>(capacity * 4), 0, true);
    slot.capacityBlocks = capacity;   // (last: a creation that threw leaves the slot empty, made again by the next call)
  }

  // `levels` into `slot` and submitted, not waited for.
  void submit(Slot& slot, std::span<const SceneTextureLevel* const> levels) {
    std::uint64_t total = 0;
    for (const SceneTextureLevel* level : levels) {
      const std::uint64_t count = blocksOf(*level);
      if (count > kMaxLevelBlocks) throw std::invalid_argument("a texture level too large for one dispatch of the BC7 encoder (kMaxLevelBlocks)");
      total += count;
    }
    reserve(slot, total);
    std::uint8_t* const sourceBytes = slot.source->mapped();
    rhi::CommandList* cl = device.begin();
    cl->beginScope("bc7-encode");
    cl->use(slot.source.get(), rhi::UseShaderRead);
    cl->use(slot.blocks.get(), rhi::UseShaderWrite);
    cl->bindLayout(kLayout);
    cl->setPipeline(pipeline.get());
    std::uint64_t srcWord = 0, dstByte = 0;
    for (const SceneTextureLevel* level : levels) {
      std::memcpy(sourceBytes + srcWord * 4, level->texels.data(), level->texels.size() * 4);
      const std::uint32_t count = static_cast<std::uint32_t>(blocksOf(*level));
      const std::uint32_t constants[BC7_ROOT_WORDS] = {slot.set->baseIndex(), level->width, level->height, static_cast<std::uint32_t>(srcWord), static_cast<std::uint32_t>(dstByte),
                                                       (level->width + 3) / 4, count};
      cl->setConstants(0, constants, BC7_ROOT_WORDS);
      cl->dispatch((count + BC7_GROUP_SIZE - 1) / BC7_GROUP_SIZE, 1, 1);
      srcWord += level->texels.size();
      dstByte += std::uint64_t{count} * 16;
    }
    cl->use(slot.blocks.get(), rhi::UseCopySrc);
    cl->copyBuffer(slot.readback.get(), 0, slot.blocks.get(), 0, dstByte);
    cl->use(slot.blocks.get(), rhi::UseShaderWrite);
    cl->endScope();
    try {
      slot.fence = device.submit(cl);
    } catch (const rhi::Error&) {
      device.flushForTeardown();   // (the list was submitted all the same, its fence not returned: nothing of it is in flight when the slot is next used)
      throw;
    }
    slot.levels.assign(levels.begin(), levels.end());
  }

  // Waits for `slot`'s submission and appends its levels' blocks to `out`; nothing when it holds none.
  void readBack(Slot& slot, std::vector<std::vector<std::uint8_t>>& out) {
    if (slot.levels.empty()) return;
    device.wait(slot.fence);
    const std::uint8_t* const bytes = slot.readback->mapped();
    std::uint64_t at = 0;
    for (const SceneTextureLevel* level : slot.levels) {
      const std::uint64_t n = blocksOf(*level) * 16;
      out.emplace_back(bytes + at, bytes + at + n);
      at += n;
    }
    slot.levels.clear();
  }
};

Bc7GpuEncoder::Bc7GpuEncoder(rhi::Device& device) : impl_(std::make_unique<Impl>(device)) {
  impl_->pipeline = device.computePipeline(kLayout, rhi::ShaderRef{"bc7-encode", rhi::ShaderStage::Compute, g_bc7_encode_cs, sizeof g_bc7_encode_cs});
}

Bc7GpuEncoder::~Bc7GpuEncoder() {
  for (Impl::Slot& slot : impl_->slots) impl_->release(slot, true);   // (retired at the device's last fence: a submission a failed call left in flight is done before they go)
  if (impl_->pipeline) impl_->device.retireForTeardown(std::move(impl_->pipeline));
}

std::vector<std::vector<std::uint8_t>> Bc7GpuEncoder::encodeNow(std::span<const SceneTextureLevel* const> levels) {
  std::vector<std::vector<std::uint8_t>> out;
  out.reserve(levels.size());
  for (Impl::Slot& slot : impl_->slots) slot.levels.clear();   // (a failed call's: never read back)
  // Submission k uses slot k % 2: filled while the GPU runs submission k - 1, whose blocks are read back after k is submitted (so the GPU always has the next one queued).
  std::size_t k = 0;
  for (std::size_t first = 0; first < levels.size(); ++k) {
    std::size_t last = first;
    std::uint64_t blocks = 0;
    while (last < levels.size() && (last == first || blocks + blocksOf(*levels[last]) <= kBatchBlocks)) blocks += blocksOf(*levels[last++]);
    Impl::Slot& slot = impl_->slots[k % 2];
    impl_->device.wait(slot.fence);   // (its blocks were read back after the submission that followed it; this waits only when that one had none)
    impl_->submit(slot, levels.subspan(first, last - first));
    if (k > 0) impl_->readBack(impl_->slots[(k - 1) % 2], out);
    first = last;
  }
  if (k > 0) impl_->readBack(impl_->slots[(k - 1) % 2], out);
  return out;
}

}  // namespace kamata::render

#include "render/execute/character_skin_pass.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <string>

#include "core/contract.h"
#include "core/float_bits.h"
#include "g_character_skin_cs.h"
#include "render/execute/character_skin_layout.h"
#include "render/pass_names.h"
#include "rhi/error.h"

namespace kamata::render {
namespace {

constexpr rhi::Layout kLayout = rhi::makeLayout("character-skin", /*graphics*/ false, {rhi::constantsParam(0, 1)});   // the heap base of the pass's set

static_assert(sizeof(CharacterVertexGpu) == CHARACTER_VERTEX_BYTES);
static_assert(kCharacterBones * 4 + 1 == SKIN_MATRIX_COUNT, "the shader's matrices: four sets of the bones' and the light's rows");

// The matrices' places in the shader's one array: the sets, then the light's four rows (the last).
constexpr std::uint32_t kSkinAt = 0, kLightAt = kCharacterBones, kEnvironmentAt = kCharacterBones * 2, kFlattenedAt = kCharacterBones * 3, kLightRowsAt = kCharacterBones * 4;

// The job as the shader reads it (SKIN_JOB_WORDS words; character_skin.hlsl's `loadJob`).
struct PackedJob {
  std::uint32_t positionA, positionB, normalA, normalB;
  std::uint32_t weightBase, weightCount, runFirst, runCount;
  std::uint32_t vertexCount, flags, worldMatrix, lightMatrix;
  std::uint32_t environmentMatrix, outBase;
  float weightA, weightB;
  float positionScale, environmentHalfWidth, environmentHalfHeight, inverseWidth;
  float inverseHeight;
  std::uint32_t padding[3];
};
static_assert(sizeof(PackedJob) == SKIN_JOB_WORDS * 4);
constexpr std::uint32_t kMorph = 1, kWorld = 2, kColour = 4, kEnvironment = 8;   // the shader's `job.flags`

std::uint32_t pack16(std::int32_t a, std::int32_t b) { return (static_cast<std::uint32_t>(a) & 0xFFFFu) | (static_cast<std::uint32_t>(b) << 16); }

std::vector<std::uint32_t> packVertices(const std::vector<std::array<std::int16_t, 3>>& vertices) {   // x and y as 16 bits each in the first word, z in the second
  std::vector<std::uint32_t> words;
  words.reserve(vertices.size() * 2);
  for (const auto& v : vertices) {
    words.push_back(pack16(v[0], v[1]));
    words.push_back(static_cast<std::uint32_t>(v[2]) & 0xFFFFu);
  }
  return words;
}

}  // namespace

struct CharacterSkinPass::Impl {
  struct Slot {
    std::shared_ptr<rhi::Buffer> jobs, matrices, groups, table;
    std::shared_ptr<rhi::DescriptorSet> set;
  };
  Impl(rhi::Device& d, CharacterSkinData&& skin) : device(d), data(std::move(skin)) {}
  rhi::Device& device;
  CharacterSkinData data;   // the layout of the pools (the vertices themselves are on the GPU: `positions`, `normals` and `weights` are emptied after the copy)
  std::shared_ptr<rhi::Pipeline> pipeline;
  std::shared_ptr<rhi::Buffer> positions, normals, weights, runs;
  std::shared_ptr<rhi::Buffer> staging[4];   // the static buffers' copies, until `submitUploads` has submitted them
  bool uploadPending = false;
  std::vector<Slot> slots;
  std::vector<std::uint32_t> groupScratch;   // the tick's thread groups, kept between frames

  // The vertex index of `source` of part `part`, or false when the data has no such vertices.
  bool vertexBase(std::uint32_t part, const CharacterSource& source, std::uint32_t& base) const {
    const CharacterSkinPartData& p = data.parts[part];
    if (source.set < 0) {
      base = p.restBase;
      return true;
    }
    if (static_cast<std::size_t>(source.set) >= data.animations.size() || source.entry >= data.animations[static_cast<std::size_t>(source.set)].size()) return false;
    const CharacterSkinEntry& entry = data.animations[static_cast<std::size_t>(source.set)][source.entry];
    if (entry.part != part || source.frame >= entry.frames) return false;
    base = entry.base + source.frame * p.vertexCount;
    return true;
  }
};

CharacterSkinPass::CharacterSkinPass(rhi::Device& device, CharacterSkinData&& source, Bare) : impl_(std::make_unique<Impl>(device, std::move(source))) {}

CharacterSkinPass::CharacterSkinPass(rhi::Device& device, CharacterSkinData&& source, unsigned frameSlots) : CharacterSkinPass(device, std::move(source), frameSlots, Upload::Now) {}

CharacterSkinPass::CharacterSkinPass(rhi::Device& device, CharacterSkinData&& source, unsigned frameSlots, Upload when) : CharacterSkinPass(device, std::move(source), Bare{}) {   // (delegating: a throw below runs the destructor, which retires what was made)
  Impl& m = *impl_;
  const CharacterSkinData& data = m.data;
  m.pipeline = device.computePipeline(kLayout, rhi::ShaderRef{"character-skin", rhi::ShaderStage::Compute, g_character_skin_cs, sizeof g_character_skin_cs});
  // The static buffers, resident by one copy list that is not waited for (the staging buffers go to the retire queue at its fence).
  std::vector<std::uint32_t> weightWords, runWords;
  for (const auto& w : data.weights) weightWords.push_back(std::uint32_t{w[0]} | std::uint32_t{w[1]} << 8 | std::uint32_t{w[2]} << 16 | std::uint32_t{w[3]} << 24);
  for (const CharacterSkinRun& r : data.runs) {   // begin, count, bones 0 and 1, bones 2 and 3, flags (1 skinned, 2 weighted)
    runWords.insert(runWords.end(), {r.begin, r.count, r.bone[0] | std::uint32_t{r.bone[1]} << 16, r.bone[2] | std::uint32_t{r.bone[3]} << 16, (r.skinned ? 1u : 0u) | (r.weighted ? 2u : 0u)});
  }
  const std::vector<std::uint32_t> pools[4] = {packVertices(data.positions), packVertices(data.normals), weightWords, runWords};
  const char* const names[4] = {"character positions", "character normals", "character weights", "character runs"};
  std::shared_ptr<rhi::Buffer>* const targets[4] = {&m.positions, &m.normals, &m.weights, &m.runs};
  std::shared_ptr<rhi::Buffer>* const staging = m.staging;
  m.uploadPending = true;   // (from here a throw leaves buffers that nothing reads: the destructor retires them)
  for (int i = 0; i < 4; ++i) {
    std::vector<std::uint32_t> padded = pools[i];
    if (padded.empty()) padded.push_back(0);
    rhi::BufferDesc up;
    up.bytes = padded.size() * 4;
    up.mem = rhi::Memory::Upload;
    up.name = names[i];
    staging[i] = device.createBuffer(up, padded.data(), up.bytes);
    rhi::BufferDesc resident;
    resident.bytes = up.bytes;
    resident.usage = rhi::UseShaderRead | rhi::UseCopyDst;
    resident.initial = rhi::UseCopyDst;
    resident.name = names[i];
    *targets[i] = device.createBuffer(resident);
  }
  m.data.positions = {};   // (the pools are on their way to the GPU: only the layout is kept)
  m.data.normals = {};
  m.data.weights = {};
  const std::uint64_t tableBytes = std::uint64_t{std::max(m.data.slotCount, 1u)} * CHARACTER_VERTEX_BYTES;
  const auto upload = [&](const char* name, std::uint64_t bytes) {
    rhi::BufferDesc d;
    d.bytes = bytes;
    d.mem = rhi::Memory::Upload;
    d.usage = rhi::UseShaderRead;
    d.name = name;
    return device.createBuffer(d);
  };
  for (unsigned i = 0; i < std::max(frameSlots, 1u); ++i) {
    Impl::Slot s;
    s.jobs = upload("character jobs", std::uint64_t{SKIN_MAX_JOBS} * SKIN_JOB_WORDS * 4);
    s.matrices = upload("character matrices", std::uint64_t{SKIN_MATRIX_COUNT} * 64);
    s.groups = upload("character groups", std::uint64_t{SKIN_MAX_GROUPS} * 8);
    rhi::BufferDesc table;
    table.bytes = tableBytes;
    table.usage = rhi::UseShaderWrite | rhi::UseNonPixelRead | rhi::UseCopySrc;
    table.initial = rhi::UseShaderWrite;
    table.name = "character table (skinned)";
    s.table = device.createBuffer(table);
    s.set = device.createDescriptorSet(SKIN_SET_COUNT, "character skin");
    s.set->setBuffer(SKIN_SET_POSITIONS, m.positions.get(), static_cast<std::uint32_t>(m.positions->bytes() / 4), 0);
    s.set->setBuffer(SKIN_SET_NORMALS, m.normals.get(), static_cast<std::uint32_t>(m.normals->bytes() / 4), 0);
    s.set->setBuffer(SKIN_SET_WEIGHTS, m.weights.get(), static_cast<std::uint32_t>(m.weights->bytes() / 4), 0);
    s.set->setBuffer(SKIN_SET_RUNS, m.runs.get(), static_cast<std::uint32_t>(m.runs->bytes() / 4), 0);
    s.set->setBuffer(SKIN_SET_JOBS, s.jobs.get(), SKIN_MAX_JOBS * SKIN_JOB_WORDS, 0);
    s.set->setBuffer(SKIN_SET_MATRICES, s.matrices.get(), SKIN_MATRIX_COUNT * 16, 0);
    s.set->setBuffer(SKIN_SET_GROUPS, s.groups.get(), SKIN_MAX_GROUPS * 2, 0);
    s.set->setBuffer(SKIN_SET_TABLE, s.table.get(), static_cast<std::uint32_t>(tableBytes / 4), 0, true);
    m.slots.push_back(std::move(s));
  }
  if (when == Upload::Now) submitUploads();
}

void CharacterSkinPass::submitUploads() {
  Impl& m = *impl_;
  if (!m.uploadPending) return;
  rhi::CommandList* cl = m.device.begin();
  const std::shared_ptr<rhi::Buffer>* const targets[4] = {&m.positions, &m.normals, &m.weights, &m.runs};
  for (int i = 0; i < 4; ++i) {
    cl->use(targets[i]->get(), rhi::UseCopyDst);
    cl->copyBuffer(targets[i]->get(), 0, m.staging[i].get(), 0, m.staging[i]->bytes());
    cl->use(targets[i]->get(), rhi::UseShaderRead);
  }
  const std::uint64_t fence = m.device.submit(cl);
  for (auto& s : m.staging) {
    m.device.retire(s, fence);
    s = nullptr;
  }
  m.uploadPending = false;
}

// The pass's buffers, sets and pipeline may still be read by frames in flight (an executor that was replaced, a copy list not yet waited for): every one goes to the device's retire queue at the current mark, which
// keeps it alive until the GPU is past it. No wait. A device that cannot give its mark (lost) has nothing in flight to protect.
CharacterSkinPass::~CharacterSkinPass() {
  Impl& m = *impl_;
  std::uint64_t fence = 0;
  if (m.uploadPending) {   // never submitted (a pass made on a loader thread and dropped): no list in flight reads anything, and `mark` is the submit thread's; fence 0 frees at the retire queue's next pass
    for (auto& s : m.staging) {
      if (s != nullptr) m.device.retire(std::move(s), 0);
    }
  } else {
    fence = m.device.markForTeardown();
  }
  const auto retire = [&](const std::shared_ptr<rhi::Object>& o) {
    if (o != nullptr) m.device.retire(o, fence);
  };
  retire(m.pipeline);
  for (const auto& b : {m.positions, m.normals, m.weights, m.runs}) retire(b);
  for (const Impl::Slot& s : m.slots) {
    for (const auto& b : {s.jobs, s.matrices, s.groups, s.table}) retire(b);
    retire(s.set);
  }
}

rhi::Buffer& CharacterSkinPass::table(unsigned slot) const { return *impl_->slots.at(slot).table; }
std::uint32_t CharacterSkinPass::slotCount() const { return impl_->data.slotCount; }
unsigned CharacterSkinPass::frameSlots() const { return static_cast<unsigned>(impl_->slots.size()); }

core::Status CharacterSkinPass::check(const CharacterTick& tick) const {
  const Impl& m = *impl_;
  if (tick.skinParts.empty()) return core::done();
  if (tick.skinParts.size() > SKIN_MAX_JOBS) return core::failed("character skin: " + std::to_string(tick.skinParts.size()) + " parts, over the " + std::to_string(SKIN_MAX_JOBS) + " a tick holds");
  const CharacterMatrices& matrices = tick.matrices;
  bool needLight = false, needEnvironment = false, needFlattened = false;
  std::size_t groups = 0;
  for (std::size_t j = 0; j < tick.skinParts.size(); ++j) {   // (a message is made only for a refusal: this runs every frame)
    const CharacterSkinPart& part = tick.skinParts[j];
    const auto refuse = [&](const char* what) { return core::failed("character skin: part " + std::to_string(j) + " (" + std::to_string(part.part) + ") " + what); };
    if (part.part >= m.data.parts.size()) return refuse("is not one of the character's");
    std::uint32_t base = 0;
    if (!m.vertexBase(part.part, part.a, base) || (part.morph && !m.vertexBase(part.part, part.b, base))) return refuse("names vertices the data does not have");
    if (part.environment && (!core::isPowerOfTwo(part.passWidth) || !core::isPowerOfTwo(part.passHeight))) return refuse("has a reflection picture whose size is not a power of two");
    needLight = needLight || part.colour;
    needEnvironment = needEnvironment || (part.environment && !part.environmentFromSkin);
    needFlattened = needFlattened || part.shadow;
    groups += (m.data.parts[part.part].vertexCount + SKIN_GROUP_SIZE - 1) / SKIN_GROUP_SIZE;
  }
  if (groups > SKIN_MAX_GROUPS) return core::failed("character skin: " + std::to_string(groups) + " thread groups, over the " + std::to_string(SKIN_MAX_GROUPS) + " a tick holds");
  struct Need {
    const std::vector<core::Mat4>& set;
    bool needed;
    const char* name;
  };
  for (const Need& need : {Need{matrices.skin, true, "the skin's"}, Need{matrices.light, needLight, "the light's"}, Need{matrices.environment, needEnvironment, "the environment's"}, Need{matrices.flattened, needFlattened, "the shadow's"}}) {
    if (need.needed && need.set.size() != kCharacterBones) return core::failed(std::string("character skin: ") + need.name + " matrices are " + std::to_string(need.set.size()) + ", not " + std::to_string(kCharacterBones));
  }
  return core::done();
}

void CharacterSkinPass::record(rhi::CommandList& cl, const CharacterTick& tick, unsigned slot) {
  Impl& m = *impl_;
  if (tick.skinParts.empty()) return;
  if (m.uploadPending) core::contractViolation("CharacterSkinPass::record: the static buffers' copies are not submitted (submitUploads, before the list is begun)");
  Impl::Slot& s = m.slots[slot];
  PackedJob* jobs = reinterpret_cast<PackedJob*>(s.jobs->mapped());
  m.groupScratch.clear();
  for (std::uint32_t j = 0; j < tick.skinParts.size(); ++j) {
    const CharacterSkinPart& part = tick.skinParts[j];
    const CharacterSkinPartData& data = m.data.parts[part.part];
    PackedJob job{};
    m.vertexBase(part.part, part.a, job.positionA);
    job.normalA = job.positionA;
    if (part.morph) {
      m.vertexBase(part.part, part.b, job.positionB);
      job.normalB = job.positionB;
    }
    job.weightBase = data.weightBase;
    job.weightCount = data.weightCount;
    job.runFirst = data.runFirst;
    job.runCount = data.runCount;
    job.vertexCount = data.vertexCount;
    job.flags = kWorld | (part.morph ? kMorph : 0u) | (part.colour ? kColour : 0u) | (part.environment ? kEnvironment : 0u);
    job.worldMatrix = part.shadow ? kFlattenedAt : kSkinAt;
    job.lightMatrix = kLightAt;
    job.environmentMatrix = part.environmentFromSkin ? kSkinAt : kEnvironmentAt;
    job.outBase = data.slotBase;
    job.weightA = part.weightA;
    job.weightB = part.weightB;
    job.positionScale = part.positionScale;
    if (part.environment) {
      job.environmentHalfWidth = part.passWidth * 0.5f;
      job.environmentHalfHeight = part.passHeight * 0.5f;
      job.inverseWidth = 1.0f / part.passWidth;   // (a power of two: exact, so the shader's multiply is the CPU's divide)
      job.inverseHeight = 1.0f / part.passHeight;
    }
    jobs[j] = job;
    for (std::uint32_t first = 0; first < data.vertexCount; first += SKIN_GROUP_SIZE) {
      m.groupScratch.push_back(j);
      m.groupScratch.push_back(first);
    }
  }
  core::Mat4* matrices = reinterpret_cast<core::Mat4*>(s.matrices->mapped());
  const auto put = [&](const std::vector<core::Mat4>& set, std::uint32_t at) {
    if (set.size() == kCharacterBones) std::memcpy(matrices + at, set.data(), sizeof(core::Mat4) * kCharacterBones);
  };
  put(tick.matrices.skin, kSkinAt);
  put(tick.matrices.light, kLightAt);
  put(tick.matrices.environment, kEnvironmentAt);
  put(tick.matrices.flattened, kFlattenedAt);
  matrices[kLightRowsAt] = tick.matrices.lightRows;
  std::memcpy(s.groups->mapped(), m.groupScratch.data(), m.groupScratch.size() * 4);

  cl.beginScope(kSkinPassName);   // the GPU time, a PIX event and a Tracy zone
  for (rhi::Buffer* b : {m.positions.get(), m.normals.get(), m.weights.get(), m.runs.get()}) cl.use(b, rhi::UseShaderRead);
  cl.use(s.table.get(), rhi::UseShaderWrite);
  const std::uint32_t heapBase = s.set->baseIndex();
  cl.bindLayout(kLayout);
  cl.setConstants(0, &heapBase, 1);
  cl.setPipeline(m.pipeline.get());
  cl.dispatch(static_cast<std::uint32_t>(m.groupScratch.size() / 2), 1, 1);
  cl.use(s.table.get(), rhi::UseNonPixelRead);   // the vertex shader's structured read (the transition waits for the writes)
  cl.endScope();
}

core::Outcome<std::vector<CharacterVertexGpu>> CharacterSkinPass::run(const CharacterTick& tick) {
  using Result = core::Outcome<std::vector<CharacterVertexGpu>>;
  Impl& m = *impl_;
  if (const core::Status s = check(tick); !s.ok()) return Result::failure(s.error);
  submitUploads();
  rhi::BufferDesc readbackDesc;   // (made for the call and freed with it: the check runs a few times at a start)
  readbackDesc.bytes = std::uint64_t{std::max(m.data.slotCount, 1u)} * CHARACTER_VERTEX_BYTES;
  readbackDesc.mem = rhi::Memory::Readback;
  readbackDesc.name = "character table readback";
  const std::shared_ptr<rhi::Buffer> readback = m.device.createBuffer(readbackDesc);
  rhi::CommandList* cl = m.device.begin();
  record(*cl, tick, 0);
  Impl::Slot& s = m.slots[0];
  cl->use(s.table.get(), rhi::UseCopySrc);
  cl->copyBuffer(readback.get(), 0, s.table.get(), 0, std::uint64_t{m.data.slotCount} * CHARACTER_VERTEX_BYTES);
  m.device.submit(cl);
  m.device.flush();
  std::vector<CharacterVertexGpu> out(m.data.slotCount);
  if (m.data.slotCount != 0) std::memcpy(out.data(), readback->mapped(), std::size_t{m.data.slotCount} * sizeof(CharacterVertexGpu));
  return Result::success(std::move(out));
}

}  // namespace kamata::render

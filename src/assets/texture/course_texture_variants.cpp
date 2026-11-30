#include "assets/texture/course_texture_variant_maker.h"

#include <algorithm>
#include <map>
#include <set>
#include <string>

#include "assets/texture/chain_interpreter.h"
#include "assets/texture/course_chain.h"
#include "assets/texture/course_texture_reader.h"
#include "assets/texture/indexed_readback.h"
#include "core/contract.h"
#include "core/fixed_split.h"

namespace kamata::assets {
namespace {

constexpr std::uint32_t kRunGap = 8;   // unchanged texels between two changes that the run keeps rather than split

geometry::TextureKey pageOf(geometry::TextureKey key) {
  key.paletteBase = 0;
  key.paletteFormat = geometry::PaletteFormat::Rgba32;
  key.paletteLinear = false;
  key.paletteOffset = 0;
  return key;
}

constexpr std::size_t chainIndexOf(std::uint32_t group, std::uint32_t chain) { return (group == 0 ? 0 : kPropSmallChains) + chain; }

core::Status play(gs::ChainInterpreter& interpreter, std::span<const std::uint8_t> chain, std::size_t index) {
  const auto stream = extractChainGifStream(chain);
  if (!stream.ok()) return core::failed("props chain " + std::to_string(index) + ": " + stream.error);
  const core::Status played = interpreter.play(stream.value);
  if (!played.ok()) return core::failed("props chain " + std::to_string(index) + ": " + played.error);
  return core::done();
}

void diffLevel(std::uint32_t level, const std::vector<std::uint8_t>& base, const std::vector<std::uint8_t>& other, std::vector<IndexRun>& out) {
  std::size_t i = 0;
  while (i < base.size()) {
    if (base[i] == other[i]) {
      ++i;
      continue;
    }
    const std::size_t start = i;
    std::size_t lastChange = i, j = i + 1;
    while (j < base.size() && j - lastChange <= kRunGap) {
      if (base[j] != other[j]) lastChange = j;
      ++j;
    }
    IndexRun run;
    run.level = level;
    run.offset = static_cast<std::uint32_t>(start);
    run.indices.assign(other.begin() + static_cast<std::ptrdiff_t>(start), other.begin() + static_cast<std::ptrdiff_t>(lastChange + 1));
    out.push_back(std::move(run));
    i = lastChange + 1;
  }
}

using PaletteKey = std::pair<std::uint16_t, std::uint8_t>;   // the palette's block and offset

// What the requests name: the distinct pages (a texture's place and size, with the most mip levels any asks for) and the distinct palettes, in ascending order.
struct Named {
  std::vector<geometry::TextureKey> pages;
  std::vector<std::uint32_t> pageLevels;   // [page]: the levels read after the first
  std::vector<PaletteKey> palettes;
};

core::Outcome<Named> collectNamed(std::span<const geometry::TextureRequest> requests) {
  std::map<geometry::TextureKey, std::uint32_t> levels;
  std::set<PaletteKey> palettes;
  for (const geometry::TextureRequest& request : requests) {
    if (request.key.format != geometry::TexelFormat::Indexed4) return core::Outcome<Named>::failure("a texture that is not 4-bit indexed");
    auto& most = levels[pageOf(request.key)];
    most = std::max<std::uint32_t>(most, request.extraLevels);
    palettes.insert({request.key.paletteBase, request.key.paletteOffset});
  }
  Named named;
  for (const auto& [page, most] : levels) {
    named.pages.push_back(page);
    named.pageLevels.push_back(most);
  }
  named.palettes.assign(palettes.begin(), palettes.end());
  return core::Outcome<Named>::success(std::move(named));
}

using PaletteColours = std::array<std::uint32_t, 16>;

PaletteColours readPaletteOf(const gs::ImageMemory& memory, const PaletteKey& key) {
  const auto all = gs::readPalette(memory, key.first, std::uint32_t{key.second} * 16, 16);
  PaletteColours colours;
  std::copy_n(all.begin(), 16, colours.begin());
  return colours;
}

// The pages and palettes of one memory, as the requests name them.
struct Snapshot {
  std::vector<CourseTexture> pages;
  std::vector<PaletteColours> palettes;
};

core::Outcome<Snapshot> readSnapshot(const gs::ImageMemory& memory, const Named& named) {
  Snapshot snapshot;
  for (std::size_t p = 0; p < named.pages.size(); ++p) {
    auto page = readCourseTexture(memory, named.pages[p], named.pageLevels[p]);
    if (!page.ok()) return core::Outcome<Snapshot>::failure(page.error);
    snapshot.pages.push_back(std::move(page.value));
  }
  for (const PaletteKey& key : named.palettes) snapshot.palettes.push_back(readPaletteOf(memory, key));
  return core::Outcome<Snapshot>::success(std::move(snapshot));
}

// What one chain changes: per page the runs, per palette the colours that differ.
struct ChainChange {
  std::string error;
  std::vector<PagePatch> pages;
  std::vector<std::optional<PaletteColours>> palettes;
};

struct ChainTask {
  std::uint32_t group, chain;
};

// Plays chain `task` (after its group's default) over a copy of `base` and diffs what it made against `before`.
ChainChange playAndDiff(const gs::ImageMemory& base, std::span<const std::span<const std::uint8_t>> propChains, const Named& named, const Snapshot& before, const ChainTask& task) {
  ChainChange change;
  gs::ImageMemory memory = base;
  gs::ChainInterpreter interpreter(memory);
  core::Status s = play(interpreter, propChains[chainIndexOf(task.group, 0)], chainIndexOf(task.group, 0));
  if (s.ok()) s = play(interpreter, propChains[chainIndexOf(task.group, task.chain)], chainIndexOf(task.group, task.chain));
  if (!s.ok()) {
    change.error = s.error;
    return change;
  }
  const auto after = readSnapshot(memory, named);
  if (!after.ok()) {
    change.error = after.error;
    return change;
  }
  change.pages.resize(named.pages.size());
  for (std::size_t p = 0; p < named.pages.size(); ++p) {
    for (std::size_t l = 0; l < after.value.pages[p].levels.size(); ++l) {
      diffLevel(static_cast<std::uint32_t>(l), before.pages[p].levels[l].indices, after.value.pages[p].levels[l].indices, change.pages[p].runs);
    }
  }
  change.palettes.resize(named.palettes.size());
  for (std::size_t k = 0; k < named.palettes.size(); ++k) {
    if (after.value.palettes[k] != before.palettes[k]) change.palettes[k] = after.value.palettes[k];
  }
  return change;
}

// The changes of every chain gathered into the pages and palettes that any chain changes.
CourseTextureVariants gather(const Named& named, const std::vector<ChainTask>& tasks, std::vector<ChainChange>& changes) {
  CourseTextureVariants out;
  for (std::size_t p = 0; p < named.pages.size(); ++p) {
    CourseTextureVariants::Page page;
    page.page = named.pages[p];
    page.extraLevels = named.pageLevels[p];
    for (std::uint32_t group = 0; group < 2; ++group) page.patches[group].resize(kPropGroupChains[group] - 1);
    bool any = false;
    for (std::size_t t = 0; t < tasks.size(); ++t) {
      if (changes[t].pages[p].runs.empty()) continue;
      any = true;
      page.patches[tasks[t].group][tasks[t].chain - 1] = std::move(changes[t].pages[p]);
    }
    if (any) out.pages.push_back(std::move(page));
  }
  for (std::size_t k = 0; k < named.palettes.size(); ++k) {
    CourseTextureVariants::Palette palette;
    palette.base = named.palettes[k].first;
    palette.offset = named.palettes[k].second;
    for (std::uint32_t group = 0; group < 2; ++group) palette.colours[group].resize(kPropGroupChains[group] - 1);
    bool any = false;
    for (std::size_t t = 0; t < tasks.size(); ++t) {
      if (!changes[t].palettes[k]) continue;
      any = true;
      palette.colours[tasks[t].group][tasks[t].chain - 1] = changes[t].palettes[k];
    }
    if (any) out.palettes.push_back(std::move(palette));
  }
  return out;
}

}  // namespace

const PagePatch* CourseTextureVariants::patchOf(const geometry::TextureKey& key, std::uint32_t group, std::uint32_t chain) const {
  if (group >= 2) core::contractViolation("a props group is 0 (the small patch) or 1 (the big one)");
  const geometry::TextureKey wanted = pageOf(key);
  const auto at = std::lower_bound(pages.begin(), pages.end(), wanted, [](const Page& p, const geometry::TextureKey& k) { return p.page < k; });
  if (at == pages.end() || at->page != wanted || chain == 0 || chain > at->patches[group].size()) return nullptr;
  const PagePatch& patch = at->patches[group][chain - 1];
  return patch.runs.empty() ? nullptr : &patch;
}

const std::array<std::uint32_t, 16>* CourseTextureVariants::paletteOf(const geometry::TextureKey& key, std::uint32_t group, std::uint32_t chain) const {
  if (group >= 2) core::contractViolation("a props group is 0 (the small patch) or 1 (the big one)");
  const auto at = std::lower_bound(palettes.begin(), palettes.end(), std::make_pair(key.paletteBase, key.paletteOffset),
                                   [](const Palette& p, const std::pair<std::uint16_t, std::uint8_t>& k) { return std::make_pair(p.base, p.offset) < k; });
  if (at == palettes.end() || at->base != key.paletteBase || at->offset != key.paletteOffset || chain == 0 || chain > at->colours[group].size()) return nullptr;
  const auto& colours = at->colours[group][chain - 1];
  return colours ? &*colours : nullptr;
}

bool CourseTextureVariants::paletteChanges(const geometry::TextureKey& key, std::uint32_t group) const {
  if (group >= 2) core::contractViolation("a props group is 0 (the small patch) or 1 (the big one)");
  for (std::uint32_t chain = 1; chain < kPropGroupChains[group]; ++chain) {
    if (paletteOf(key, group, chain) != nullptr) return true;
  }
  return false;
}

namespace {

bool near(const CourseTextureVariants::Box& a, const CourseTextureVariants::Box& b) {
  constexpr std::uint32_t gap = CourseTextureVariants::kBoxGap;
  return a.x0 < b.x1 + gap && b.x0 < a.x1 + gap && a.y0 < b.y1 + gap && b.y0 < a.y1 + gap;
}

// Adds `one` to the boxes, merged with every box it is near (and so on: a merge can bring it near another).
void addMerged(std::vector<CourseTextureVariants::Box>& boxes, CourseTextureVariants::Box one) {
  for (bool merged = true; merged;) {
    merged = false;
    for (std::size_t i = 0; i < boxes.size(); ++i) {
      if (!near(boxes[i], one)) continue;
      one = {std::min(one.x0, boxes[i].x0), std::min(one.y0, boxes[i].y0), std::max(one.x1, boxes[i].x1), std::max(one.y1, boxes[i].y1)};
      boxes.erase(boxes.begin() + static_cast<std::ptrdiff_t>(i));
      merged = true;
      break;
    }
  }
  boxes.push_back(one);
}

}  // namespace

std::vector<CourseTextureVariants::Box> CourseTextureVariants::patchBoxes(const geometry::TextureKey& key, std::uint32_t group) const {
  if (group >= 2) core::contractViolation("a props group is 0 (the small patch) or 1 (the big one)");
  const std::uint32_t width = 1u << key.widthLog2;
  std::vector<Box> boxes;
  for (std::uint32_t chain = 1; chain < kPropGroupChains[group]; ++chain) {
    const PagePatch* patch = patchOf(key, group, chain);
    if (patch == nullptr) continue;
    for (const IndexRun& run : patch->runs) {
      // A run of level L is at that level's texels (the page's levels halve): its box is folded into the first level's by the shift, so that a triangle that reads only the far levels of a patch still reaches it.
      const std::uint32_t levelWidth = std::max(1u, width >> run.level);
      const std::uint32_t y = run.offset / levelWidth, x = run.offset % levelWidth;
      const auto length = static_cast<std::uint32_t>(run.indices.size());
      const std::uint32_t rows = (x + length + levelWidth - 1) / levelWidth;   // a run may wrap onto the next row
      const Box one = rows > 1 ? Box{0, y, levelWidth, y + rows} : Box{x, y, x + length, y + 1};
      addMerged(boxes, Box{one.x0 << run.level, one.y0 << run.level, one.x1 << run.level, one.y1 << run.level});
    }
  }
  return boxes;
}

bool CourseTextureVariants::changes(const geometry::TextureKey& key, std::uint32_t group) const {
  if (group >= 2) core::contractViolation("a props group is 0 (the small patch) or 1 (the big one)");
  for (std::uint32_t chain = 1; chain < kPropGroupChains[group]; ++chain) {
    if (patchOf(key, group, chain) != nullptr || paletteOf(key, group, chain) != nullptr) return true;
  }
  return false;
}

std::uint64_t CourseTextureVariants::bytes() const {
  std::uint64_t total = 0;
  for (const Page& page : pages) {
    for (const auto& group : page.patches) {
      for (const PagePatch& patch : group) {
        for (const IndexRun& run : patch.runs) total += run.indices.size() + sizeof(IndexRun);
      }
    }
  }
  for (const Palette& palette : palettes) {
    for (const auto& group : palette.colours) {
      for (const auto& colours : group) total += colours ? sizeof(*colours) : 0;
    }
  }
  return total;
}

std::size_t CourseTextureVariants::runCount() const {
  std::size_t total = 0;
  for (const Page& page : pages) {
    for (const auto& group : page.patches) {
      for (const PagePatch& patch : group) total += patch.runs.size();
    }
  }
  return total;
}

core::Outcome<CourseTextureVariants> makeCourseTextureVariants(const gs::ImageMemory& base, std::span<const std::span<const std::uint8_t>> propChains, std::span<const geometry::TextureRequest> requests,
                                                               unsigned threads) {
  using Result = core::Outcome<CourseTextureVariants>;
  if (propChains.empty()) return Result::success(CourseTextureVariants{});
  if (propChains.size() != kPropChains) return Result::failure("the props file has " + std::to_string(propChains.size()) + " texture chains, not " + std::to_string(kPropChains));
  const auto named = collectNamed(requests);
  if (!named.ok()) return Result::failure(named.error);
  const auto before = readSnapshot(base, named.value);
  if (!before.ok()) return Result::failure(before.error);

  std::vector<ChainTask> tasks;
  for (std::uint32_t group = 0; group < 2; ++group) {
    for (std::uint32_t chain = 1; chain < kPropGroupChains[group]; ++chain) tasks.push_back({group, chain});
  }
  std::vector<ChainChange> changes(tasks.size());
  core::runPulled(tasks.size(), threads, [&](std::size_t t) { changes[t] = playAndDiff(base, propChains, named.value, before.value, tasks[t]); });
  for (const ChainChange& change : changes) {
    if (!change.error.empty()) return Result::failure(change.error);
  }
  return Result::success(gather(named.value, tasks, changes));
}

}  // namespace kamata::assets

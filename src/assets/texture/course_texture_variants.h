#pragma once
// The animated props' textures (docs/formats/COURSE_MODEL.md 9, D65, D170). The props file of 14 of the 15 courses holds 24 texture chains for two patches of the texture memory whose picture the game chooses
// every tick (`0x221770`, `sim::animatedPropsChoice`): the SMALL patch (group 0), 9 chains: the default and eight frames of a 28 x 12 radio-wave icon, and the BIG patch (group 1), 15 chains: the default (the
// station's logo) and one 96 x 64 "now playing" board for each of the 14 race tracks. Played over the course's chain they change the texels of the course's big texture pages (1024 x 1024 texels, named under
// a hundred palettes) and, in a key whose palette lies in a patch's palette, the palette.
//
// Nothing is written during a race (D55): this makes once at load what each chain changes, and the picture chooses among them by a pure function of the facts. The course's chain alone already holds both
// defaults (measured: the 14 courses' keys read the same with the defaults played over it), so it is the BASE. A chain's change is kept SPARSE and by PAGE, not by key: the texels that differ from the base in a page
// (a texture's place and size and its mip levels, whatever its palette) as runs of indices, and the 16 colours of each palette that differ; a key's texture under a chain is its base texture with the page's runs
// and the palette's colours put over it (`expandVariantRect`). A hundred keys of one page share its runs.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/geometry/texture_key.h"

namespace kamata::assets {

inline constexpr std::size_t kPropSmallChains = 9;     // props file chains 0 (the default) to 8: the 28 x 12 patch
inline constexpr std::size_t kPropBigChains = 15;      // chains 9 (the default) to 23: the 96 x 64 patch
inline constexpr std::size_t kPropGroupChains[2] = {kPropSmallChains, kPropBigChains};
inline constexpr std::size_t kPropChains = kPropSmallChains + kPropBigChains;

// Indices that differ from the base, from texel `offset` of mip level `level` (row after row) on.
struct IndexRun {
  std::uint32_t level = 0;
  std::uint32_t offset = 0;
  std::vector<std::uint8_t> indices;
};

// What one chain changes in one texture page (empty: nothing) and in one palette.
struct PagePatch {
  std::vector<IndexRun> runs;
};

struct CourseTextureVariants {
  struct Page {
    geometry::TextureKey page;       // the place and size, the palette fields zero
    std::uint32_t extraLevels = 0;   // the levels read after the first (the most any request of the page asks for)
    std::array<std::vector<PagePatch>, 2> patches;   // [group][chain - 1]
  };
  struct Palette {
    std::uint16_t base = 0;
    std::uint8_t offset = 0;
    std::array<std::vector<std::optional<std::array<std::uint32_t, 16>>>, 2> colours;   // [group][chain - 1]: the 16 entries when they differ
  };
  std::vector<Page> pages;           // ascending by `page`
  std::vector<Palette> palettes;     // ascending by (base, offset)

  // The change chain `chain` (1 or more) of `group` makes to `key`'s page and palette: null when it leaves it alone.
  const PagePatch* patchOf(const geometry::TextureKey& key, std::uint32_t group, std::uint32_t chain) const;
  const std::array<std::uint32_t, 16>* paletteOf(const geometry::TextureKey& key, std::uint32_t group, std::uint32_t chain) const;
  // Whether any chain of `group` changes the page or the palette of `key`.
  bool changes(const geometry::TextureKey& key, std::uint32_t group) const;
  // Where `group`'s chains change the first level of `key`'s page: the runs of every chain as boxes (texels), those that touch or lie within `kBoxGap` texels of each other merged. Several: a chain can change
  // other texels far from its picture (the page's memory overlaps the palettes the chains also load, which the page reads as texels), and one box over them all would be most of the page. Empty when no chain
  // puts a texel there (the palette alone changes, or nothing).
  struct Box {
    std::uint32_t x0 = 0, y0 = 0, x1 = 0, y1 = 0;   // [x0, x1) x [y0, y1)
  };
  static constexpr std::uint32_t kBoxGap = 4;
  std::vector<Box> patchBoxes(const geometry::TextureKey& key, std::uint32_t group) const;
  // Whether a chain of `group` changes the colours of `key`'s palette (every texel of the key then changes with it).
  bool paletteChanges(const geometry::TextureKey& key, std::uint32_t group) const;
  std::uint64_t bytes() const;       // what the runs and colours hold
  std::size_t runCount() const;
};

}  // namespace kamata::assets

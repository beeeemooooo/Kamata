// The Metal backend's copy layout (rhi/metal/metal_layout.h): portable C++, no device. The expected numbers are worked out by hand from Direct3D 12's documented
// rules, which the layout keeps so callers' arithmetic is the same on both backends: a placement a multiple of 512 bytes, a row pitch a multiple of 256, a block
// format in block rows, `bytes` running to the end of the last row (not of its pitch), `width`/`height` rounded up to the block.
// TO CHECK ON WINDOWS: this table is not yet compared with ID3D12Device::GetCopyableFootprints on the PC; compare it there before the Mac's layout is trusted for
// anything the D3D12 backend also wrote (a baked file's offsets, a recorded staging size).
#include <cstdint>
#include <cstdio>

#include "rhi/gpu.h"
#include "rhi/metal/metal_layout.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
static int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

using namespace kamata::rhi;

namespace {

struct Want {
  uint64_t offset;
  uint32_t rowPitch, rows;
  uint64_t bytes;
  uint32_t width, height;
};

void expectChain(const char* name, Format f, uint32_t w, uint32_t h, uint32_t levels, uint64_t base, const Want* want) {
  SubresourceLayout got[8];
  metal::layoutChain(f, w, h, levels, base, got);
  for (uint32_t i = 0; i < levels; ++i) {
    const bool ok = got[i].offset == want[i].offset && got[i].rowPitch == want[i].rowPitch && got[i].rows == want[i].rows &&
                    got[i].bytes == want[i].bytes && got[i].width == want[i].width && got[i].height == want[i].height;
    if (!ok) {
      std::printf("%s level %u: offset %llu pitch %u rows %u bytes %llu size %ux%u\n", name, i, static_cast<unsigned long long>(got[i].offset),
                  got[i].rowPitch, got[i].rows, static_cast<unsigned long long>(got[i].bytes), got[i].width, got[i].height);
    }
    CHECK(ok);
  }
  // The single-mip call is the chain's first level.
  const SubresourceLayout one = metal::layoutOne(f, w, h, base);
  CHECK(one.offset == got[0].offset && one.rowPitch == got[0].rowPitch && one.bytes == got[0].bytes && one.rows == got[0].rows);
}

template <class F>
bool throwsLimit(F call) {
  try {
    call();
  } catch (const Error& e) {
    return e.code == kLimitExceeded;
  }
  return false;
}

}  // namespace

int main() {
  // RGBA8 13x9, 4 mips (13x9, 6x4, 3x2, 1x1), base 100 -> 512. Row bytes 52, 24, 12, 4, each in a 256-byte pitch.
  //   L0 2100 = 8*256 + 52, ends 2612 -> next 3072;  L1 792 = 3*256 + 24, ends 3864 -> 4096;  L2 268 = 256 + 12, ends 4364 -> 4608;  L3 4.
  const Want rgba[] = {{512, 256, 9, 2100, 13, 9}, {3072, 256, 4, 792, 6, 4}, {4096, 256, 2, 268, 3, 2}, {4608, 256, 1, 4, 1, 1}};
  expectChain("RGBA8 13x9", Format::RGBA8Unorm, 13, 9, 4, 100, rgba);

  // BC7 (16 bytes a 4x4 block) 13x9, 4 mips (13x9, 6x4, 3x2, 1x1), base 100 -> 512.
  //   L0: 4x3 blocks, rowBytes 64, bytes 2*256 + 64 = 576, 16x12;  ends 1088 -> 1536.  L1: 2x1 blocks, 32 bytes, 8x4;  ends 1568 -> 2048.
  //   L2: 1 block, 16 bytes, 4x4; ends 2064 -> 2560.  L3: 1 block, 16 bytes, 4x4.
  const Want bc7a[] = {{512, 256, 3, 576, 16, 12}, {1536, 256, 1, 32, 8, 4}, {2048, 256, 1, 16, 4, 4}, {2560, 256, 1, 16, 4, 4}};
  expectChain("BC7 13x9", Format::BC7, 13, 9, 4, 100, bc7a);

  // BC7 8x8, 4 mips (8x8, 4x4, 2x2, 1x1) at base 513 -> 1024: the tail mips 2x2 and 1x1 are one block row of one block, 16 bytes, width 4.
  //   L0: 2x2 blocks, bytes 256 + 32 = 288, ends 1312 -> 1536.  L1: 1 block, ends 1552 -> 2048.  L2: 2048, ends 2064 -> 2560.  L3: 2560.
  const Want bc7b[] = {{1024, 256, 2, 288, 8, 8}, {1536, 256, 1, 16, 4, 4}, {2048, 256, 1, 16, 4, 4}, {2560, 256, 1, 16, 4, 4}};
  expectChain("BC7 8x8", Format::BC7, 8, 8, 4, 513, bc7b);

  // BC1 (8 bytes a block) 20x12, 2 mips, base 1024 (already aligned: unchanged). L0: 5x3 blocks, rowBytes 40, bytes 2*256 + 40 = 552, 20x12, ends 1576 -> 2048.
  //   L1: 10x6 -> 3x2 blocks, rowBytes 24, bytes 256 + 24 = 280, 12x8.
  const Want bc1[] = {{1024, 256, 3, 552, 20, 12}, {2048, 256, 2, 280, 12, 8}};
  expectChain("BC1 20x12", Format::BC1, 20, 12, 2, 1024, bc1);
  // A row wider than 256 bytes gets the next multiple: RGBA8 100 wide is 400 bytes -> 512.
  {
    const SubresourceLayout l = metal::layoutOne(Format::RGBA8Unorm, 100, 3, 0);
    CHECK(l.offset == 0 && l.rowPitch == 512 && l.rows == 3 && l.bytes == 2 * 512 + 400);
  }
  // A base that is a multiple of 512 stays; one past it goes to the next.
  CHECK(metal::layoutOne(Format::R8Unorm, 4, 4, 512).offset == 512);
  CHECK(metal::layoutOne(Format::R8Unorm, 4, 4, 513).offset == 1024);
  // A depth format has no copy layout.
  CHECK(throwsLimit([] { (void)metal::layoutOne(Format::D32F, 4, 4, 0); }));
  CHECK(throwsLimit([] {
    SubresourceLayout l[2];
    metal::layoutChain(Format::D32S8, 4, 4, 1, 0, l);
  }));

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("rhi_metal_layout_unit: ok\n");
  return 0;
}

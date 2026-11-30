#include "render/menu/menu_lattice.h"

#include <algorithm>
#include <cmath>

#include "core/trig.h"
#include "render/menu/menu_camera.h"

namespace kamata::render::menu {
namespace {

// `0x275AA8`'s own matrix: the angles of its block, then its translation added.
Matrix latticeBlock(const std::array<float, 7>& l) {
  Matrix m = identity();
  m = rotatedZ(m, l[2]);
  m = rotatedY(m, l[1]);
  m = rotatedX(m, l[0]);
  m.m[3][0] += l[4];
  m.m[3][1] += l[5];
  m.m[3][2] += l[6];
  return m;
}

constexpr float kCellWidth = 128.0f, kCellHeight = 102.0f;
constexpr int kRows = 8, kColumns = 8, kFirst = -4;
constexpr float kOvalAcross = 0.5f;   // the second texture coordinate's step across the cell's height (`iVar6 * 0.5`)
constexpr int kAlphaFloor = 0xDC, kAlphaFull = 0x80;
constexpr float kTexture = 256.0f;    // the lattice's texture is 256 by 256 texels (2^8 by 2^8)

}  // namespace

std::vector<LatticeCell> latticeCells(const LatticeWords& words, const LatticeConstants& constants, int extraLeft) {
  const Matrix total = multiply(multiply(latticeBlock(words.lattice), camera(words.camera)), projection(words.projection, words.mirrored));
  std::vector<LatticeCell> cells;
  for (int row = kFirst; row < kFirst + kRows; ++row) {
    for (int column = kFirst - extraLeft; column < kFirst + kColumns; ++column) {
      LatticeCell cell;
      bool valid = true;
      for (int k = 0; k < 4; ++k) {
        const float x = static_cast<float>(column) * kCellWidth + static_cast<float>(k / 2) * kCellWidth;
        const float y = static_cast<float>(row) * kCellHeight + static_cast<float>(k % 2) * kCellHeight;
        float clip[4];
        for (int j = 0; j < 4; ++j) clip[j] = x * total.m[0][j] + y * total.m[1][j] + 0.0f * total.m[2][j] + 1.0f * total.m[3][j];
        if (!(clip[3] > kNearestW) || !std::isfinite(clip[0]) || !std::isfinite(clip[1]) || !std::isfinite(clip[2])) {   // at or behind the camera: the divide is meaningless
          valid = false;
          break;
        }
        const float inverse = 1.0f / clip[3];
        LatticeVertex& v = cell.vertex[static_cast<std::size_t>(k)];
        v.x = fixed4(clip[0] * inverse) - kScreenOffsetX;
        v.y = 2.0f * (fixed4(clip[1] * inverse) - kScreenOffsetY);
        v.depth = fixed4(clip[2] * inverse);
        const int alpha = static_cast<int>(v.depth) - kAlphaFloor;
        v.alpha = static_cast<std::uint8_t>(std::clamp(alpha, 0, kAlphaFull));
        v.u = static_cast<float>(k % 2) * kOvalAcross * kTexture;
        v.v = static_cast<float>(k / 2) * constants.textureStep * kTexture;
      }
      if (valid) cells.push_back(cell);
    }
  }
  return cells;
}

}  // namespace kamata::render::menu

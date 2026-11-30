#include "ui/menu/kit/ext/u1b_primitives.h"

#include <cstddef>

#include "ui/menu/kit/ext/draw_primitives.h"

namespace kamata::ui::menu::kit::ext::u1b {

namespace {

// 0x24C618: its call sites (the trace's `ra`).
constexpr Site kBandColourA = 0x24C654, kBandColourB = 0x24C660, kBandLineTop = 0x24C684;
constexpr Site kBandColourC = 0x24C68C, kBandColourD = 0x24C698, kBandLineBottom = 0x24C6BC;
constexpr Site kWashColour = 0x24C6DC, kWashFill = 0x24C6F4;
constexpr Site kScanColourA = 0x24C700, kScanColourB = 0x24C70C, kScanLine = 0x24C730;
constexpr Site kTileWashColour = 0x24C768, kTileWashFill = 0x24C784, kTileSprite = 0x24C7F4;
constexpr std::uint32_t kFillRectBlock = 0x1D6ABD0;   // the game's rectangle block the two fills write before the call
constexpr int kScreenWidth = 0x280;
constexpr int kScreenHeight = 0x1C0;

void putU32(std::vector<char>& pool, std::uint32_t v) {
  for (int shift = 0; shift < 32; shift += 8) pool.push_back(static_cast<char>((v >> shift) & 0xFF));
}

}  // namespace

std::uint32_t bufferText(view::MenuCallFrame& frame, std::uint32_t formatAddress, std::initializer_list<FormatArg> args) {
  const std::uint32_t offset = static_cast<std::uint32_t>(frame.textPool.size());
  frame.textPool.push_back(0x01);
  putU32(frame.textPool, formatAddress);
  frame.textPool.push_back(static_cast<char>(args.size()));
  for (const FormatArg& arg : args) {
    frame.textPool.push_back(arg.isText ? 's' : arg.isReal ? 'f' : 'd');
    putU32(frame.textPool, arg.value);
  }
  return view::text_ref::runtime(offset);
}

void menuBackdrop(MenuKit& kit) {
  // The two bands' edge lines.
  const std::uint32_t a0 = kit.colour(kBandColourA, 0xF6);
  const std::uint32_t a1 = kit.colour(kBandColourB, 0xF6);
  gradientLine(kit, kBandLineTop, 0, 0x6D, kScreenWidth, 0x6D, a0, a1, 0xFFFFFF);
  const std::uint32_t b0 = kit.colour(kBandColourC, 0xF6);
  const std::uint32_t b1 = kit.colour(kBandColourD, 0xF6);
  gradientLine(kit, kBandLineBottom, 0, 0x10F, kScreenWidth, 0x10F, b0, b1, 0xFFFFFF);

  // The wash over the whole screen, then a scan line every fourth row.
  kit.fill(kWashFill, kFillRectBlock, 0, 0, kScreenWidth, kScreenHeight, kit.colour(kWashColour, 0x87), 0xFFFFFF, 1);
  for (int y = 0; y < kScreenHeight; y += 4) {
    const std::uint32_t c0 = kit.colour(kScanColourA, 0x80);
    const std::uint32_t c1 = kit.colour(kScanColourB, 0x80);
    gradientLine(kit, kScanLine, 0, y, kScreenWidth, y, c0, c1, 0xFFFFFF);
  }
  kit.fill(kTileWashFill, kFillRectBlock, 0, 0, kScreenWidth, kScreenHeight, kit.colour(kTileWashColour, 0x81), 0xFFFFFF, 1);

  // The 10 by 8 tiles: the picture's four patterns (0x74 to 0x77) rotate with half the frame counter.
  const int frame = static_cast<int>(kit.word(word::kFrame)) / 2;
  int rowBase = 0;
  for (int column = 0; column < 10; ++column) {
    for (int row = 0; row < 8; ++row) {
      const int n = frame + rowBase + row;
      kit.sprite(kTileSprite, n % 4 + 0x74, column << 6, row << 6, 0xFFFFFF, 1, 0x80808080u);
    }
    rowBase = (column + 1) * 10;
  }
}

void pictureRequest(MenuKit& kit, std::uint16_t kind, Site site, std::uint32_t set, std::uint32_t frameNumber) {
  kit.sceneRequest(kind, site);
  view::MenuSceneRequest& request = kit.context().frame.scenes.back();
  request.words[0] = set;
  request.words[1] = frameNumber;
}

}  // namespace kamata::ui::menu::kit::ext::u1b

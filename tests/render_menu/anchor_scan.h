#pragma once
// The anchor scan (K8 R4, register D1448): what a piece's shift does from one tick of a screen to the next. The cluster rule decides a piece's anchor from its cluster's box, so a piece that slides, or a neighbour that
// comes and goes, can change the anchor in the middle of a screen, and on a wide layer the piece would jump by up to the layer's extra width in one tick. The scan takes the layers of one frame at the ratios under
// test and reports every piece present in two consecutive ticks of one screen (same key, its box origin within `kSamePieceWithin`) whose shift moved by more than the memory's easing allows, or that went from
// stretched to placed or back. Test support only (included by the host test).
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

#include "render/menu/menu_layer.h"

namespace kamata::render_menu_test {

// The five aspect ratios the owner named (4:3, 16:10, 16:9, 21:9, 32:9) as output sizes at 1080 lines.
struct RatioSize {
  std::uint32_t width, height;
  const char* name;
};
inline constexpr RatioSize kRatios[] = {{1440, 1080, "4:3"}, {1728, 1080, "16:10"}, {1920, 1080, "16:9"}, {2520, 1080, "21:9"}, {3840, 1080, "32:9"}};
inline constexpr std::size_t kRatioCount = sizeof(kRatios) / sizeof(kRatios[0]);

// What the scan keeps of a piece from one tick to the next.
struct PieceState {
  float fraction = 0.0f;           // -1 for a stretched piece
  float x0 = 0, x1 = 0, y0 = 0;    // the piece's box on the 640-wide screen
};
using TickPieces = std::unordered_map<std::uint64_t, PieceState>;

inline TickPieces piecesOf(const render::menu::MenuLayerResult& built) {
  TickPieces out;
  for (const render::menu::MenuPiece& piece : built.pieces) out[piece.key] = PieceState{piece.fraction, piece.x0, piece.x1, piece.y0};
  return out;
}

struct Jump {
  std::string where;       // "tick N at ratio"
  std::uint64_t key = 0;
  float fromShift = 0, toShift = 0;   // in layer pixels; a stretch is -1
  float x0 = 0, x1 = 0;               // the piece's 4:3 box at the later tick
};

class AnchorScan {
 public:
  // One tick: `screen` identifies the screen in front (a change of it forgets the last tick: the pieces of another screen are not the same pieces), `built` the frame's layer at each ratio.
  void add(std::uint64_t tick, std::uint32_t screen, const std::array<render::menu::MenuLayerResult, kRatioCount>& built) {
    ++ticks_;
    for (std::size_t r = 0; r < kRatioCount; ++r) {
      TickPieces now = piecesOf(built[r]);
      const float extra = built[r].layer.width - render::menu::kScreenWidth;
      if (haveLast_ && screen == lastScreen_ && extra > 0.0f) {   // at 640 nothing moves: every shift is zero and a stretch scales by one
        for (const auto& [key, state] : now) {
          const auto before = last_[r].find(key);
          if (before == last_[r].end()) continue;
          if (std::fabs(before->second.x0 - state.x0) > render::menu::kSamePieceWithin || std::fabs(before->second.y0 - state.y0) > render::menu::kSamePieceWithin) continue;   // another thing in the same call slot
          ++compared_;
          const bool wasStretched = before->second.fraction < 0.0f, isStretched = state.fraction < 0.0f;
          const float fromShift = wasStretched ? -1.0f : std::floor(before->second.fraction * extra), toShift = isStretched ? -1.0f : std::floor(state.fraction * extra);
          const bool jumped = wasStretched != isStretched || std::fabs(toShift - fromShift) > extra * render::menu::kEaseStep + 1.0f;
          if (jumped) jumps_.push_back({"tick " + std::to_string(tick) + " at " + kRatios[r].name, key, fromShift, toShift, state.x0, state.x1});
          const float step = std::fabs(toShift - fromShift);
          if (!wasStretched && !isStretched && step > largestStep_) largestStep_ = step;
        }
      }
      last_[r] = std::move(now);
    }
    haveLast_ = true;
    lastScreen_ = screen;
  }

  std::size_t ticks() const { return ticks_; }
  std::size_t compared() const { return compared_; }
  float largestStep() const { return largestStep_; }
  const std::vector<Jump>& jumps() const { return jumps_; }

 private:
  std::array<TickPieces, kRatioCount> last_;
  bool haveLast_ = false;
  std::uint32_t lastScreen_ = 0;
  std::size_t ticks_ = 0, compared_ = 0;
  float largestStep_ = 0.0f;   // the largest shift change of one piece in one tick, in layer pixels
  std::vector<Jump> jumps_;
};

}  // namespace kamata::render_menu_test

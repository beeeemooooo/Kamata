#include "render/menu/menu_anchor.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace kamata::render::menu {
namespace {

using view::MenuAnchor;

// Disjoint sets of pieces (the touching ones).
class Clusters {
 public:
  explicit Clusters(std::size_t n) : parent_(n) { std::iota(parent_.begin(), parent_.end(), std::size_t{0}); }
  std::size_t find(std::size_t i) {
    while (parent_[i] != i) i = parent_[i] = parent_[parent_[i]];
    return i;
  }
  void join(std::size_t a, std::size_t b) { parent_[find(a)] = find(b); }

 private:
  std::vector<std::size_t> parent_;
};

// Pieces that touch, or lie within `kJoinGap` of each other along a row (the hint strip's glyph, divider line and label are separate pieces 7 to 10 pixels apart: one line of the strip must move as one, or its parts
// drift apart on a wide layer).
bool touch(const MenuPiece& a, const MenuPiece& b) { return a.x0 <= b.x1 + kJoinGap && b.x0 <= a.x1 + kJoinGap && a.y0 <= b.y1 && b.y0 <= a.y1; }

// The anchor of a cluster from its box. A centre within `kCentreBand` of the screen's middle stays centred; so does a box that holds the middle column with `kJoinGap` to spare on each side: a composition that
// runs across the middle (the class and round screen's ring, its dots and the list of rounds: 28 to 382) is one composition on a wide layer too, and its centre must not decide, or it flips between the sides when
// a member slides a few pixels (at 16:9 the group jumped by 106 pixels in one tick). Otherwise the element keeps its distance to the nearer edge. [ours]
MenuAnchor byBox(float x0, float x1) {
  const float fromMiddle = (x0 + x1) / 2.0f - kScreenWidth / 2.0f;
  if (std::fabs(fromMiddle) < kCentreBand) return MenuAnchor::Centre;
  const float middle = kScreenWidth / 2.0f;
  if (x0 + kJoinGap <= middle && middle <= x1 - kJoinGap) return MenuAnchor::Centre;
  return fromMiddle < 0 ? MenuAnchor::Left : MenuAnchor::Right;
}

// A cover spans nearly the whole screen. So does a thin line that starts at a screen edge, whatever its length this tick (the gradient lines that sweep in from an edge: [ours], K8 R4, D1448): as it grows it would
// be placed by its box (a Left line, a Centre line, then a stretched one) and jump at each change; stretched from the first tick it only grows, by the layer's own ratio.
bool isStretch(const MenuPiece& p) { return p.x1 - p.x0 >= kStretchWidth || (p.y1 - p.y0 <= kThinLine && (p.x0 <= 0.0f || p.x1 >= kScreenWidth)); }
bool decidedByRule(const MenuPiece& p) { return p.anchor == MenuAnchor::Default && !isStretch(p); }

// The shift each anchor gives, for comparing two pieces: the order along x is what must not be reversed (`Stretch` does not move its left edge).
int rank(MenuAnchor a) { return a == MenuAnchor::Centre ? 1 : a == MenuAnchor::Right ? 2 : 0; }

// What a panel holds is one cluster, whatever it holds this tick (K8 R4, D1448) [ours]. A stretched piece under `kPanelHeight` tall (the information box, a band) is a panel; the pieces that lie inside it join one
// cluster. Otherwise a strip of hints that shows three entries one tick and two the next changes its box, so its centre crosses the band's edge and the strip jumps by the layer's whole extra width: the cluster
// is now the panel's contents (the information line's text spans 30 to 600 in the same panel), which do not change with the text. A piece narrower than `kJoinGap` (the arrow marks at a bar's two ends) is an
// ornament of the bar's edge, not content: it keeps its own place (Left or Right).
void joinPanelContents(const std::vector<MenuPiece>& pieces, Clusters& clusters) {
  for (const MenuPiece& panel : pieces) {
    if (panel.anchor != MenuAnchor::Default || !isStretch(panel) || panel.y1 - panel.y0 <= kThinLine || panel.y1 - panel.y0 >= kPanelHeight) continue;   // a line is not a panel
    std::size_t first = pieces.size();
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      const MenuPiece& p = pieces[i];
      if (!decidedByRule(p) || p.x1 - p.x0 < kJoinGap || p.x0 < panel.x0 || p.x1 > panel.x1 || p.y0 < panel.y0 || p.y1 > panel.y1) continue;
      if (first == pieces.size()) first = i;
      else clusters.join(i, first);
    }
  }
}

// The x extent of a cluster of pieces decided by the rule.
struct ClusterBox {
  float x0 = 0.0f, x1 = 0.0f;
  bool used = false;
};

// The pairs (i, j) of pieces decided by the rule, one left of the other and sharing rows, in the order of i and then j. Which pairs are side by side depends on the boxes alone, not on the clusters or the anchors, so it is
// found once: the passes below look at these pairs only, not at every pair of pieces.
std::vector<std::pair<std::size_t, std::size_t>> sideBySidePairs(const std::vector<MenuPiece>& pieces) {
  std::vector<std::pair<std::size_t, std::size_t>> pairs;
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (!decidedByRule(pieces[i])) continue;
    for (std::size_t j = 0; j < pieces.size(); ++j) {
      if (i == j || !decidedByRule(pieces[j])) continue;
      if (pieces[i].x1 <= pieces[j].x0 && pieces[i].y0 < pieces[j].y1 && pieces[j].y0 < pieces[i].y1) pairs.emplace_back(i, j);
    }
  }
  return pairs;
}

void decideAnchors(std::vector<MenuPiece>& pieces) {
  Clusters clusters(pieces.size());
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (!decidedByRule(pieces[i])) continue;
    for (std::size_t j = i + 1; j < pieces.size(); ++j) {
      if (decidedByRule(pieces[j]) && touch(pieces[i], pieces[j])) clusters.join(i, j);
    }
  }
  joinPanelContents(pieces, clusters);
  const std::vector<std::pair<std::size_t, std::size_t>> sideBySide = sideBySidePairs(pieces);
  std::vector<MenuAnchor> anchor(pieces.size(), MenuAnchor::Default);
  std::vector<ClusterBox> boxes(pieces.size());   // (by root; made again each pass, the storage kept)
  for (;;) {
    // The anchor of each cluster, from its box.
    std::fill(boxes.begin(), boxes.end(), ClusterBox{});
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (!decidedByRule(pieces[i])) continue;
      ClusterBox& box = boxes[clusters.find(i)];
      if (!box.used) {
        box = {pieces[i].x0, pieces[i].x1, true};
      } else {
        box.x0 = std::fmin(box.x0, pieces[i].x0);
        box.x1 = std::fmax(box.x1, pieces[i].x1);
      }
    }
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (decidedByRule(pieces[i])) anchor[i] = byBox(boxes[clusters.find(i)].x0, boxes[clusters.find(i)].x1);
    }
    // Two pieces side by side (one left of the other, sharing rows) must not swap their order of shifts: where the left one would move further than the right one, they are one cluster. The first such pair in the order of
    // (i, j) is joined, and the anchors are decided again (the joined cluster's box is another).
    bool merged = false;
    for (const auto& [i, j] : sideBySide) {
      if (clusters.find(i) == clusters.find(j) || rank(anchor[i]) <= rank(anchor[j])) continue;
      clusters.join(i, j);
      merged = true;
      break;
    }
    if (!merged) break;   // clusters only merge, so this ends
  }
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i].anchor != MenuAnchor::Default) continue;
    pieces[i].anchor = isStretch(pieces[i]) ? MenuAnchor::Stretch : anchor[i];
  }
}

}  // namespace

float anchorShift(MenuAnchor anchor, float width) {
  const float extra = width - kScreenWidth;
  switch (anchor) {
    case MenuAnchor::Centre: return std::floor(extra / 2.0f);
    case MenuAnchor::Right: return extra;
    default: return 0.0f;
  }
}

namespace {

// The part of the extra width an anchor's shift is: 0, a half, all.
float fractionOf(MenuAnchor anchor) { return anchor == MenuAnchor::Centre ? 0.5f : anchor == MenuAnchor::Right ? 1.0f : 0.0f; }

// Where a piece's shift stands this tick: its anchor's, unless the memory holds the same piece (one that has not jumped) with another, from which it moves at most `kEaseStep`.
float easedFraction(const MenuPiece& piece, const MenuAnchorMemory* memory) {
  const float target = fractionOf(piece.anchor);
  if (memory == nullptr) return target;
  const auto found = memory->pieces.find(piece.key);
  if (found == memory->pieces.end() || found->second.fraction < 0.0f) return target;
  const MenuAnchorMemory::Entry& before = found->second;
  if (std::fabs(before.x0 - piece.x0) > kSamePieceWithin || std::fabs(before.y0 - piece.y0) > kSamePieceWithin) return target;
  const float gap = target - before.fraction;
  return std::fabs(gap) <= kEaseStep ? target : before.fraction + (gap > 0.0f ? kEaseStep : -kEaseStep);
}

// The anchors keep two pieces side by side in order (the rule's merge pass); easing must too: a piece that has just appeared (it takes its anchor's shift at once) must not be overtaken by a neighbour on its left that is
// still easing from further right. Where an eased left piece would shift further than the right one whose anchors are in order, the right one takes the left one's shift.
void keepOrderWhileEasing(std::vector<MenuPiece>& pieces) {
  for (bool changed = true; changed;) {
    changed = false;
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (pieces[i].fraction < 0.0f) continue;
      for (std::size_t j = 0; j < pieces.size(); ++j) {
        if (i == j || pieces[j].fraction < 0.0f || pieces[i].fraction <= pieces[j].fraction) continue;
        const bool sideBySide = pieces[i].x1 <= pieces[j].x0 && pieces[i].y0 < pieces[j].y1 && pieces[j].y0 < pieces[i].y1;
        if (sideBySide && fractionOf(pieces[i].anchor) <= fractionOf(pieces[j].anchor)) {
          pieces[j].fraction = pieces[i].fraction;
          changed = true;
        }
      }
    }
  }
}

}  // namespace

MenuAnchorMemory rememberMenuAnchors(const std::vector<MenuPiece>& pieces, std::uint32_t screen) {
  MenuAnchorMemory memory;
  memory.screen = screen;
  memory.pieces.reserve(pieces.size());
  for (const MenuPiece& piece : pieces) memory.pieces[piece.key] = {piece.fraction, piece.x0, piece.y0};
  return memory;
}

void applyMenuAnchors(Layer2d& layer, std::vector<MenuPiece>& pieces, const MenuAnchorMemory* memory) {
  decideAnchors(pieces);
  const float scale = layer.width / kScreenWidth;
  const float extra = layer.width - kScreenWidth;
  for (MenuPiece& piece : pieces) piece.fraction = piece.anchor == MenuAnchor::Stretch ? -1.0f : easedFraction(piece, memory);
  if (memory != nullptr) keepOrderWhileEasing(pieces);
  for (MenuPiece& piece : pieces) {
    const bool stretch = piece.anchor == MenuAnchor::Stretch;
    const float shift = stretch ? 0.0f : std::floor(piece.fraction * extra);   // a whole pixel (the fraction 0.5 gives `anchorShift`'s Centre)
    for (std::size_t q = piece.firstQuad; q < piece.firstQuad + piece.quadCount; ++q) {
      Quad2d& quad = layer.quads[q];
      if (stretch) {
        // [ours, owner 2026-12-09, D2059] A stretched quad that ends one unit short of the 4:3 screen's right edge (the information panel's sprite spans -1 to 639, as the game's packet does) goes on to the layer's
        // right edge on a wider layer, where that unit would show the picture under it as a stripe 2 pixels wide. Inside 4:3 (`extra` 0) the game's own geometry stays.
        const bool endsShort = extra > 0.0f && quad.width > 0.0f && quad.x + quad.width >= kScreenWidth - 1.0f && quad.x + quad.width < kScreenWidth;
        quad.x *= scale;
        quad.width = endsShort ? layer.width - quad.x : quad.width * scale;
      } else {
        quad.x += shift;
      }
    }
    for (std::size_t t = piece.firstTriangle; t < piece.firstTriangle + piece.triangleCount; ++t) {
      Triangle2d& tri = layer.triangles[t];
      for (float* x : {&tri.x0, &tri.x1, &tri.x2}) *x = stretch ? *x * scale : *x + shift;
    }
  }
}

}  // namespace kamata::render::menu

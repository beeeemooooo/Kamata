// The anchors' decision (src/render/menu/menu_anchor.cpp, `decideAnchors`, reached through `applyMenuAnchors`) against the algorithm it replaced (K10 car selection): the old one joined one pair of pieces
// per pass and looked for the next at every pair of pieces again; the new one looks at the side-by-side pairs, found once. Both must give every piece the same anchor, for pieces of every kind (own anchors,
// covers, lines, panels with contents, rows that touch, rows that are apart), over many random frames. The reference is the old code, kept here and nowhere else.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <numeric>
#include <vector>

#include "render/menu/menu_anchor.h"

using namespace kamata;
using namespace kamata::render::menu;
using view::MenuAnchor;

int g_failures = 0;
#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                               \
    }                                                             \
  } while (0)

namespace {

namespace reference {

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

bool touch(const MenuPiece& a, const MenuPiece& b) { return a.x0 <= b.x1 + kJoinGap && b.x0 <= a.x1 + kJoinGap && a.y0 <= b.y1 && b.y0 <= a.y1; }

MenuAnchor byBox(float x0, float x1) {
  const float fromMiddle = (x0 + x1) / 2.0f - kScreenWidth / 2.0f;
  if (std::fabs(fromMiddle) < kCentreBand) return MenuAnchor::Centre;
  const float middle = kScreenWidth / 2.0f;
  if (x0 + kJoinGap <= middle && middle <= x1 - kJoinGap) return MenuAnchor::Centre;
  return fromMiddle < 0 ? MenuAnchor::Left : MenuAnchor::Right;
}

bool isStretch(const MenuPiece& p) { return p.x1 - p.x0 >= kStretchWidth || (p.y1 - p.y0 <= kThinLine && (p.x0 <= 0.0f || p.x1 >= kScreenWidth)); }
bool decidedByRule(const MenuPiece& p) { return p.anchor == MenuAnchor::Default && !isStretch(p); }
int rank(MenuAnchor a) { return a == MenuAnchor::Centre ? 1 : a == MenuAnchor::Right ? 2 : 0; }

void joinPanelContents(const std::vector<MenuPiece>& pieces, Clusters& clusters) {
  for (const MenuPiece& panel : pieces) {
    if (panel.anchor != MenuAnchor::Default || !isStretch(panel) || panel.y1 - panel.y0 <= kThinLine || panel.y1 - panel.y0 >= kPanelHeight) continue;
    std::size_t first = pieces.size();
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      const MenuPiece& p = pieces[i];
      if (!decidedByRule(p) || p.x1 - p.x0 < kJoinGap || p.x0 < panel.x0 || p.x1 > panel.x1 || p.y0 < panel.y0 || p.y1 > panel.y1) continue;
      if (first == pieces.size()) first = i;
      else clusters.join(i, first);
    }
  }
}

// `sideMerge` false is the reference without its last step (the join of side-by-side clusters), for the test that shows the comparison can fail.
void decideAnchors(std::vector<MenuPiece>& pieces, bool sideMerge = true) {
  Clusters clusters(pieces.size());
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (!decidedByRule(pieces[i])) continue;
    for (std::size_t j = i + 1; j < pieces.size(); ++j) {
      if (decidedByRule(pieces[j]) && touch(pieces[i], pieces[j])) clusters.join(i, j);
    }
  }
  joinPanelContents(pieces, clusters);
  std::vector<MenuAnchor> anchor(pieces.size(), MenuAnchor::Default);
  for (;;) {
    std::vector<MenuPiece> boxes(pieces.size());
    std::vector<bool> used(pieces.size(), false);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (!decidedByRule(pieces[i])) continue;
      const std::size_t root = clusters.find(i);
      if (!used[root]) {
        boxes[root] = pieces[i];
        used[root] = true;
      } else {
        boxes[root].x0 = std::fmin(boxes[root].x0, pieces[i].x0);
        boxes[root].x1 = std::fmax(boxes[root].x1, pieces[i].x1);
      }
    }
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (decidedByRule(pieces[i])) anchor[i] = byBox(boxes[clusters.find(i)].x0, boxes[clusters.find(i)].x1);
    }
    bool merged = false;
    for (std::size_t i = 0; sideMerge && i < pieces.size() && !merged; ++i) {
      for (std::size_t j = 0; j < pieces.size() && !merged; ++j) {
        if (i == j || !decidedByRule(pieces[i]) || !decidedByRule(pieces[j]) || clusters.find(i) == clusters.find(j)) continue;
        const bool sideBySide = pieces[i].x1 <= pieces[j].x0 && pieces[i].y0 < pieces[j].y1 && pieces[j].y0 < pieces[i].y1;
        if (sideBySide && rank(anchor[i]) > rank(anchor[j])) {
          clusters.join(i, j);
          merged = true;
        }
      }
    }
    if (!merged) break;
  }
  for (std::size_t i = 0; i < pieces.size(); ++i) {
    if (pieces[i].anchor != MenuAnchor::Default) continue;
    pieces[i].anchor = isStretch(pieces[i]) ? MenuAnchor::Stretch : anchor[i];
  }
}

}  // namespace reference

struct Random {
  std::uint32_t state;
  std::uint32_t next() { return state = state * 1664525u + 1013904223u; }
  std::uint32_t below(std::uint32_t n) { return (next() >> 8) % n; }
};

// A frame of pieces: mostly small boxes in rows (the text, sprites and hints of a menu), some covers, lines, panels and own anchors. `spread` sets how wide the rows are (few or many pairs side by side).
std::vector<MenuPiece> randomPieces(Random& random, unsigned count, unsigned spread) {
  std::vector<MenuPiece> pieces(count);
  for (MenuPiece& p : pieces) {
    const std::uint32_t kind = random.below(20);
    float width = 4.0f + static_cast<float>(random.below(spread));
    float height = 4.0f + static_cast<float>(random.below(40));
    float x = static_cast<float>(random.below(640));
    float y = static_cast<float>(random.below(420));
    if (kind == 0) width = 576.0f + static_cast<float>(random.below(64)), x = 0.0f;   // a cover or a panel's backdrop
    if (kind == 1) height = 2.0f, x = random.below(2) == 0 ? 0.0f : 600.0f;             // a line at an edge
    if (kind == 2) height = 30.0f + static_cast<float>(random.below(150)), width = 590.0f, x = 5.0f;   // a panel
    p.x0 = std::min(x, 640.0f);
    p.x1 = std::min(p.x0 + width, 640.0f);
    p.y0 = y;
    p.y1 = y + height;
    if (kind == 3) p.anchor = static_cast<MenuAnchor>(1 + random.below(4));   // the call's own anchor (any but Default)
  }
  return pieces;
}

void testSameAnchors() {
  Random random{0x2468ACE1u};
  std::size_t compared = 0, different = 0, merging = 0;
  for (int round = 0; round < 3000; ++round) {
    const unsigned count = 1 + random.below(round % 10 == 0 ? 120 : 40);
    const unsigned spread = 10 + random.below(round % 3 == 0 ? 400 : 120);
    std::vector<MenuPiece> pieces = randomPieces(random, count, spread);
    std::vector<MenuPiece> expected = pieces;
    reference::decideAnchors(expected);
    render::Layer2d layer;
    layer.width = 640.0f + static_cast<float>(random.below(400));
    applyMenuAnchors(layer, pieces);
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      ++compared;
      if (pieces[i].anchor != expected[i].anchor) ++different;
    }
    // A pass that joins at least one pair is where the two algorithms could differ: count the frames where a decided piece's anchor is not the one its own box gives.
    for (std::size_t i = 0; i < pieces.size(); ++i) {
      if (expected[i].anchor != MenuAnchor::Stretch && reference::byBox(expected[i].x0, expected[i].x1) != expected[i].anchor && !(expected[i].anchor > MenuAnchor::Right)) {
        ++merging;
        break;
      }
    }
  }
  CHECK(compared > 50000);
  CHECK(different == 0);
  CHECK(merging > 100);   // the frames do exercise the merge (a piece whose cluster's anchor is not its own box's): the comparison can fail
}

// The comparison must be able to fail: a reference that skips the merge gives other anchors for the frames that need it.
void testReferenceNeedsMerge() {
  // (Two single pieces never need the join: an anchor's rank grows with the box's place, so a piece to the right never ranks below its left neighbour. A cluster can.) Three pieces: a cluster of a small A1 at the left and a long
  // A2 beside it (they touch; the cluster's box, 100 to 600, straddles the middle: Centre) and, apart from A2 in y but level with A1 and to its right, a small B at x 200 (alone: Left). A1 ends before B begins and
  // they overlap in y, and the cluster ranks above B, so the clusters join and B takes the Centre.
  std::vector<MenuPiece> pieces(3);
  pieces[0].x0 = 100.0f, pieces[0].x1 = 110.0f, pieces[0].y0 = 0.0f, pieces[0].y1 = 10.0f;    // A1
  pieces[1].x0 = 105.0f, pieces[1].x1 = 600.0f, pieces[1].y0 = 8.0f, pieces[1].y1 = 30.0f;    // A2
  pieces[2].x0 = 200.0f, pieces[2].x1 = 210.0f, pieces[2].y0 = 0.0f, pieces[2].y1 = 5.0f;     // B
  std::vector<MenuPiece> withoutJoin = pieces, expected = pieces, made = pieces;
  reference::decideAnchors(withoutJoin, false);
  reference::decideAnchors(expected);
  render::Layer2d layer;
  layer.width = 853.0f;
  applyMenuAnchors(layer, made);
  CHECK(withoutJoin[2].anchor == MenuAnchor::Left && withoutJoin[0].anchor == MenuAnchor::Centre);   // the reference without the join leaves B alone
  CHECK(expected[2].anchor == MenuAnchor::Centre && expected[0].anchor == MenuAnchor::Centre);       // with it B takes the cluster's anchor
  for (std::size_t i = 0; i < pieces.size(); ++i) CHECK(made[i].anchor == expected[i].anchor);     // the new decision joins them too
  CHECK(made[2].anchor != withoutJoin[2].anchor);
}

}  // namespace

int main() {
  testSameAnchors();
  testReferenceNeedsMerge();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  else std::printf("ok\n");
  return g_failures == 0 ? 0 : 1;
}

#pragma once
// The anchor report (K8 R4, D1448, the reviewer's open item of R3): which pieces of the stored traces take another anchor under a new rule than under an old one. The anchor is decided on the pieces' 4:3 boxes, so it
// does not depend on the layer's width; the ratios only scale what a change of anchor moves. Two runs of `menu_layer_unit` make the report:
//   KAMATA_ANCHOR_DUMP=<file>      writes, for every frame of every trace, one line "<trace>|<tick>|<one letter per piece: L, C, R, S (stretch)>" (the pieces are in the builder's order, the same for both rules);
//   KAMATA_ANCHOR_COMPARE=<file>   reads such a file (the old rule's) and prints every piece whose anchor differs: its call's site, primitive and index, old and new anchor, the ticks it differs in, its 4:3 box, and
//                                  how far the change moves it at 16:10, 16:9, 21:9 and 32:9, the largest first; the worst three are named by trace and tick for a picture.
// Test support only.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <tuple>
#include <vector>

#include "render/menu/menu_layer.h"

namespace kamata::render_menu_test {

inline char anchorLetter(view::MenuAnchor a) {
  switch (a) {
    case view::MenuAnchor::Left: return 'L';
    case view::MenuAnchor::Centre: return 'C';
    case view::MenuAnchor::Right: return 'R';
    case view::MenuAnchor::Stretch: return 'S';
    default: return 'D';
  }
}

class AnchorReport {
 public:
  AnchorReport() {
    if (const char* path = std::getenv("KAMATA_ANCHOR_DUMP")) dump_ = std::fopen(path, "w");
    if (const char* path = std::getenv("KAMATA_ANCHOR_COMPARE")) {
      std::ifstream in(path);
      std::string line;
      while (std::getline(in, line)) {
        const std::size_t last = line.rfind('|');
        if (last != std::string::npos) old_[line.substr(0, last)] = line.substr(last + 1);
      }
      comparing_ = true;
    }
  }
  ~AnchorReport() {
    if (dump_ != nullptr) std::fclose(dump_);
  }
  AnchorReport(const AnchorReport&) = delete;
  AnchorReport& operator=(const AnchorReport&) = delete;

  bool active() const { return dump_ != nullptr || comparing_; }

  // One frame at 4:3: `trace` and `tick` name it, `built` is its layer.
  void frame(const std::string& trace, std::uint32_t tick, const view::MenuCallFrame& calls, const render::menu::MenuLayerResult& built) {
    if (!active()) return;
    std::string letters;
    for (const render::menu::MenuPiece& piece : built.pieces) letters.push_back(anchorLetter(piece.anchor));
    const std::string name = trace + "|" + std::to_string(tick);
    if (dump_ != nullptr) std::fprintf(dump_, "%s|%s\n", name.c_str(), letters.c_str());
    if (!comparing_) return;
    ++frames_;
    const auto found = old_.find(name);
    if (found == old_.end() || found->second.size() != letters.size()) {
      ++unmatched_;
      return;
    }
    for (std::size_t i = 0; i < letters.size(); ++i) {
      if (letters[i] == found->second[i]) continue;
      const render::menu::MenuPiece& piece = built.pieces[i];
      std::string id = "a piece no call made (a model)";
      if (piece.call < calls.calls.size()) {
        const view::MenuCall& call = calls.calls[piece.call];
        char text[96];
        std::snprintf(text, sizeof text, "site 0x%X, primitive %d, index %u", call.site, static_cast<int>(call.primitive), static_cast<unsigned>(call.index));
        id = text;
      }
      Change& change = changes_[{trace, id, found->second[i], letters[i]}];
      if (change.frames++ == 0) {
        change.firstTick = tick;
        change.x0 = piece.x0, change.x1 = piece.x1, change.y0 = piece.y0, change.y1 = piece.y1;
        change.worstTick = tick;
        change.worst = 0.0f;
      }
      change.lastTick = tick;
      const float displacement = moved(found->second[i], letters[i], piece.x0, piece.x1, 853.0f);
      if (displacement > change.worstAt16x9) change.worstAt16x9 = displacement;
      const float widest = moved(found->second[i], letters[i], piece.x0, piece.x1, render::menu::menuLayerWidth(3840, 1080));
      if (widest > change.worst) {
        change.worst = widest;
        change.worstTick = tick;
        change.x0 = piece.x0, change.x1 = piece.x1, change.y0 = piece.y0, change.y1 = piece.y1;
      }
    }
  }

  // The report: every changed piece (grouped by trace, call and the two anchors), the largest move at 32:9 first.
  void print() const {
    if (!comparing_) return;
    std::printf("anchor report: %zu frames compared, %zu without a match in the old dump, %zu piece changes (grouped by trace, call and anchors)\n", frames_, unmatched_, changes_.size());
    std::vector<std::pair<float, const std::pair<const Key, Change>*>> order;
    for (const auto& entry : changes_) order.push_back({entry.second.worst, &entry});
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::size_t n = 0;
    for (const auto& [worst, entry] : order) {
      const auto& [trace, id, from, to] = entry->first;
      const Change& c = entry->second;
      std::printf("%s%s: %s, %c -> %c, %zu frames (ticks %u to %u), box %.0f..%.0f x %.0f..%.0f, moves %.0f px at 16:9 and %.0f at 32:9 (worst at tick %u)\n", n < 3 ? "WORST " : "", trace.c_str(), id.c_str(), from, to, c.frames,
                  c.firstTick, c.lastTick, static_cast<double>(c.x0), static_cast<double>(c.x1), static_cast<double>(c.y0), static_cast<double>(c.y1), static_cast<double>(c.worstAt16x9), static_cast<double>(worst), c.worstTick);
      ++n;
    }
  }

 private:
  // Where an anchor puts the box's edges on a layer `width` wide, and how far the other anchor's places them from that.
  static float place(char anchor, float edge, float width) {
    const float extra = width - 640.0f;
    return anchor == 'S' ? edge * width / 640.0f : anchor == 'C' ? edge + std::floor(extra / 2.0f) : anchor == 'R' ? edge + extra : edge;
  }
  static float moved(char from, char to, float x0, float x1, float width) {
    return std::max(std::fabs(place(from, x0, width) - place(to, x0, width)), std::fabs(place(from, x1, width) - place(to, x1, width)));
  }

  struct Change {
    std::size_t frames = 0;
    std::uint32_t firstTick = 0, lastTick = 0, worstTick = 0;
    float x0 = 0, x1 = 0, y0 = 0, y1 = 0;
    float worst = 0.0f, worstAt16x9 = 0.0f;
  };
  using Key = std::tuple<std::string, std::string, char, char>;   // trace, the call, old anchor, new anchor

  std::FILE* dump_ = nullptr;
  bool comparing_ = false;
  std::map<std::string, std::string> old_;
  std::map<Key, Change> changes_;
  std::size_t frames_ = 0, unmatched_ = 0;
};

}  // namespace kamata::render_menu_test

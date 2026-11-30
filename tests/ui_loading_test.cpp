// The "Now Loading" screen's logic (docs/behaviour/loading-screen.md): the two layers' counters, alphas and scales (`0x245908`), the pieces' gating and placing (`0x2443C0`, `0x244288`), and the screen's timeline:
// the counters 1 to the load's length, the black set-up tick, Start's cancelling while the load is early enough. The constants are made up (the game's words are the disc test's: `kamatatool loading-draw`); the
// numbers of the arithmetic are worked by hand from the formulas of the document.
#include <cstdint>
#include <cstdio>

#include "check.h"
#include "ui/loading/loading_look.h"
#include "ui/loading/loading_screen.h"
#include "view/loading_frame.h"

int g_failures = 0;

namespace {

using namespace kamata;

// Ten pieces with thresholds 0, 2, ... 18 and a curve of (1, 0.5) from progress 20 on; each is a corner of 480 x 352 sixteenths with the anchor at (240, 192), centred 10 pixels to the right of the middle.
ui::LoadingConstants constants() {
  ui::LoadingConstants c;
  for (std::uint32_t i = 0; i < ui::kLoadingPieceCount; ++i) {
    c.pieces[i] = {.u = static_cast<std::int16_t>(16 * i), .v = 32, .width = 480, .height = 352, .anchorX = 240, .anchorY = 192, .centreX = 0x8000 + 160, .centreY = 0x8010,
                   .threshold = static_cast<std::int16_t>(2 * i)};
  }
  c.curve = {{{0.25f, 8.0f, 0.0f, 0.0f}, {0.5f, 4.0f, 12.0f, 12.0f}, {3.0f, 2.0f, 4.0f, 16.0f}, {1.0f, 0.5f, 4.0f, 20.0f}}};
  c.scaleStep = 0.01f;
  c.scaleBase = 0.5f;
  c.growStep = 0.02f;
  return c;
}

view::LoadingFrame pictureOf(std::uint32_t counter) {
  view::LoadingFrame frame;
  ui::fillLoadingPicture(frame, constants(), counter);
  return frame;
}

// The counters at which the second layer is on (`(counter - 59) % 60` in 1 to 40, with C's remainder) and what the layers hold.
void layers() {
  for (std::uint32_t counter = 1; counter <= 58; ++counter) CHECK(pictureOf(counter).layers.size() == 1);   // the remainder is 0 or less: the unsigned comparison turns it away
  CHECK(pictureOf(59).layers.size() == 1);
  CHECK(pictureOf(60).layers.size() == 2);
  CHECK(pictureOf(99).layers.size() == 2);    // r = 40
  CHECK(pictureOf(100).layers.size() == 1);   // r = 41
  CHECK(pictureOf(119).layers.size() == 1);   // r = 0
  CHECK(pictureOf(120).layers.size() == 2);   // r = 1
  CHECK(pictureOf(144).layers.size() == 2);   // r = 25

  // The always-drawn layer: alpha (t << 7) / 60 with t = counter % 60.
  CHECK(pictureOf(1).layers[0].alpha == 2 && pictureOf(30).layers[0].alpha == 64 && pictureOf(59).layers[0].alpha == 125);
  CHECK(pictureOf(60).layers[0].alpha == 0 && pictureOf(61).layers[0].alpha == 2 && pictureOf(144).layers[0].alpha == 51);   // t = 24: 3072 / 60
  // The second layer: alpha 128 - (r << 7) / 40.
  CHECK(pictureOf(60).layers[1].alpha == 125 && pictureOf(79).layers[1].alpha == 64 && pictureOf(99).layers[1].alpha == 0 && pictureOf(144).layers[1].alpha == 48);   // r = 1, 20, 40, 25
}

// Every piece whose threshold is below the progress is drawn: the always-drawn layer's progress is 60 (all ten), the second's is 40 - r.
void pieces() {
  CHECK(pictureOf(1).layers[0].pieces.size() == 10 && pictureOf(59).layers[0].pieces.size() == 10);
  CHECK(pictureOf(60).layers[1].pieces.size() == 10);   // r = 1: progress 39
  CHECK(pictureOf(79).layers[1].pieces.size() == 10);   // r = 20: progress 20, the thresholds go to 18
  CHECK(pictureOf(89).layers[1].pieces.size() == 5);    // r = 30: progress 10: the thresholds 0, 2, 4, 6, 8 (10 is not below 10)
  CHECK(pictureOf(98).layers[1].pieces.size() == 1);    // r = 39: progress 1: the threshold 0 only
  CHECK(pictureOf(99).layers[1].pieces.empty());        // r = 40: progress 0
  CHECK(pictureOf(89).layers[1].pieces[0].u0 == 0.0f && pictureOf(89).layers[1].pieces[4].u0 == 4.0f && pictureOf(89).layers[1].pieces[4].v0 == 2.0f);   // in the table's order, texels in whole texels
}

// Piece 0 of counter 60 (t = 0): scale 0.5, progress 60 so the last row's pair (1, 0.5): sx = 0.5, sy = 0.25.
//   cx = trunc(0.5 * 160) = 80, cy = 0
//   x0 = 80 + 0x8000 - trunc(0.5 * 240 = 120) = 0x8000 - 40, x1 = 80 + 0x8000 + trunc(0.5 * 240) = 0x8000 + 200
//   y0 = 0x8010 - trunc(0.25 * 192 = 48) = 0x8010 - 48, y1 = 0x8010 + trunc(0.25 * 160 = 40) = 0x8010 + 40
// and the screen: x / 16 - 1728, (y / 16 - 1936) * 2.
void placing() {
  const view::LoadingPiece piece = pictureOf(60).layers[0].pieces[0];
  CHECK(piece.x0 == (32768.0f - 40.0f) / 16.0f - 1728.0f && piece.x1 == (32768.0f + 200.0f) / 16.0f - 1728.0f);
  CHECK(piece.y0 == ((32784.0f - 48.0f) / 16.0f - 1936.0f) * 2.0f && piece.y1 == ((32784.0f + 40.0f) / 16.0f - 1936.0f) * 2.0f);
  CHECK(piece.u0 == 0.0f && piece.v0 == 2.0f && piece.u1 == 30.0f && piece.v1 == 24.0f);

  // The conversion goes toward zero: a centre 33 below the bias at scale 0.5 is -16.5, which becomes -16 (a floor would give -17).
  ui::LoadingConstants c = constants();
  c.pieces[0].centreX = 0x8000 - 33;
  const view::LoadingLayer layer = ui::loadingLayer(c, 60.0f, 0.5f, 1);
  CHECK(layer.pieces[0].x0 == (32768.0f - 16.0f - 120.0f) / 16.0f - 1728.0f);

  // The curve: from the last key on its pair; between keys the lerp `far * t + near * (1 - t)` with t = (key - p) / span. Progress 14 is between the keys 12 and 16: row 2, t = (16 - 14) / 4 = 0.5, so
  // (0.5 + 3) / 2 = 1.75 across; at scale 1 the piece is 1.75 * 480 = 840 sixteenths wide (the anchor 240 and the rest 240 each scaled).
  const view::LoadingLayer curved = ui::loadingLayer(constants(), 14.0f, 1.0f, 1);   // piece 0's p is 14
  CHECK(curved.pieces[0].x1 - curved.pieces[0].x0 == 840.0f / 16.0f);
}

// The screen: the counters 1 to `loadTicks`, then the black set-up tick.
void timeline() {
  ui::LoadingScreen screen(constants(), {.loadTicks = 144, .cancelUntil = 76});
  for (std::uint32_t tick = 0; tick < 144; ++tick) {
    const view::LoadingFrame frame = screen.step(false);
    CHECK(frame.tick == tick && frame.drawn && frame.counter == tick + 1 && !frame.done() && !frame.layers.empty());
  }
  const view::LoadingFrame setUp = screen.step(false);
  CHECK(setUp.tick == 144 && !setUp.drawn && setUp.layers.empty() && setUp.counter == 0 && setUp.exit == view::LoadingExit::Demo);
  // The screen has started over.
  const view::LoadingFrame again = screen.step(false);
  CHECK(again.tick == 0 && again.counter == 1 && again.drawn && !again.done());
}

// The wait for the cinematic: the counters 1 to 19, the last tick ends it (no black tick of its own), and Start does not cancel it.
void cinematicWait() {
  ui::LoadingScreen screen(constants(), {.loadTicks = 19, .cancelUntil = 0, .forCinematic = true});
  for (std::uint32_t counter = 1; counter < 19; ++counter) {
    const view::LoadingFrame frame = screen.step(counter % 2 == 0);   // a Start held on every other tick
    CHECK(frame.drawn && frame.counter == counter && !frame.done());
  }
  const view::LoadingFrame last = screen.step(true);
  CHECK(last.drawn && last.counter == 19 && last.exit == view::LoadingExit::Cinematic && !last.layers.empty());
  CHECK(screen.step(false).counter == 1);   // a new wait
}

// Start cancels the load at the counters up to 76 (the step word below 0x1A) and the tick still draws its picture; not from 77 on, not at the load's last call, not in the set-up tick.
void start() {
  for (const std::uint32_t at : {1u, 40u, 76u}) {
    ui::LoadingScreen screen(constants(), {.loadTicks = 144, .cancelUntil = 76});
    for (std::uint32_t counter = 1; counter < at; ++counter) CHECK(!screen.step(false).done());
    const view::LoadingFrame frame = screen.step(true);
    CHECK(frame.exit == view::LoadingExit::Back && frame.drawn && frame.counter == at && !frame.layers.empty());
    CHECK(screen.step(false).counter == 1);   // a new wait
  }
  for (const std::uint32_t at : {77u, 120u, 143u, 144u}) {
    ui::LoadingScreen screen(constants(), {.loadTicks = 144, .cancelUntil = 76});
    for (std::uint32_t counter = 1; counter < at; ++counter) CHECK(!screen.step(false).done());
    const view::LoadingFrame frame = screen.step(true);
    CHECK(!frame.done() && frame.counter == at);
  }
  ui::LoadingScreen held(constants(), {.loadTicks = 144, .cancelUntil = 76});
  for (std::uint32_t counter = 1; counter <= 144; ++counter) held.step(false);
  CHECK(held.step(true).exit == view::LoadingExit::Demo);   // Start in the set-up tick is not read for the load

  // A cancel limit at or past the load's end still leaves its last call alone.
  ui::LoadingScreen late(constants(), {.loadTicks = 5, .cancelUntil = 99});
  for (std::uint32_t counter = 1; counter < 5; ++counter) late.step(false);
  CHECK(late.step(true).exit == view::LoadingExit::None);
}

}  // namespace

int main() {
  layers();
  pieces();
  placing();
  timeline();
  cinematicWait();
  start();
  if (g_failures == 0) std::printf("ui_loading_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

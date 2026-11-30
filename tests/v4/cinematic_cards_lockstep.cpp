// The opening cinematic's five cards against the oracle's capture (docs/behaviour/cinematic.md 4.6, 5.2): the packet list `0x2456C8` builds each tick of a card, from its entry to the entry of the grade's pass `0x2403C0` (kind 12 of
// `fx.bin`, the oracle's `RRV_ORACLE_CINE_FX` run; format at the head of `src/oracle/cine_dump.cpp` in the oracle branch kamata/oracle-cine). The packet is read here as the chip would (the tags' register lists, the primitive
// words, the vertices' places, texels and colours, the alpha and texture registers) and made into the primitives `view::CinematicCardPrimitive` states; the screen is stepped from the set-up over the disc's plan and at each card
// tick its `cardPrimitives` are compared with them, field by field: the shape, the blend, the source and the picture, each vertex's place, texel, colour and kick. The oracle's texture register is resolved here as the chip would
// read it (the card's chain played into memory, `readHudTexture`) and must equal the picture the plan names, texel for texel (RGBA8, size included); the bars' register means the previous frame. The card's number and counter and the buffer's offset are compared too.
//
//   cinematic_cards_lockstep <fx.bin> <disc folder or CHD> [--show K]
//   exit 0 when everything agrees, 1 when something differs, 2 on an error, 77 skipped
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "assets/cinematic_pictures.h"
#include "assets/cinematic_textures.h"
#include "assets/game_files.h"
#include "assets/hud/hud_sheets.h"
#include "assets/texture/cpu_texture.h"
#include "host/cinematic_plan.h"
#include "ui/cinematic/cinematic_screen.h"

namespace {

namespace ui = kamata::ui;
namespace view = kamata::view;
using Bytes = std::vector<std::uint8_t>;

constexpr int kExitSkip = 77;
constexpr std::uint32_t kFirstGameTick = 360;
constexpr std::uint64_t kBarTexture = 0x2A8028000ull;   // `0x244140`'s TEX0 without the buffer's block: the bars draw the previous picture

class ReadyStream : public ui::CinematicServices {
 public:
  bool streamReady() override { return true; }
  kamata::core::LibraryRandomStream& random() override { return stream; }
  kamata::core::LibraryRandomStream stream{1};
};

std::uint32_t u32(const std::uint8_t* p) {
  std::uint32_t v;
  std::memcpy(&v, p, 4);
  return v;
}
std::uint64_t u64(const std::uint8_t* p) {
  std::uint64_t v;
  std::memcpy(&v, p, 8);
  return v;
}

// The chip's words as the frame states them (the window's corner at 0x6C00, 0x7900; a line of the field is two of ours; a texel is 1/16).
float placeX(std::uint32_t w) { return static_cast<float>(static_cast<std::int32_t>(w & 0xFFFFu) - 0x6C00) / 16.0f; }
float placeY(std::uint32_t w) { return static_cast<float>(static_cast<std::int32_t>(w & 0xFFFFu) - 0x7900) / 8.0f; }

// The packet's vertices as the chip assembles them: PRIM words, the registers of the tags (the alpha and the texture registers in A+D or in a list of registers), the current colour, the last UV.
// A primitive as the oracle's packet holds it: the register is not resolved.
struct OraclePrimitive {
  view::CinematicCardShape shape = view::CinematicCardShape::Strip;
  view::CinematicCardBlend blend = view::CinematicCardBlend::None;
  std::uint64_t texture = 0;
  bool previousPicture = false;
  std::vector<view::CinematicCardVertex> vertices;
};

class Packet {
 public:
  std::vector<OraclePrimitive> read(const std::uint8_t* data, std::uint32_t bytes, std::uint32_t buffer) {
    buffer_ = buffer;
    for (std::uint32_t at = 0; at + 16 <= bytes;) {
      const std::uint64_t lo = u64(data + at), regs = u64(data + at + 8);
      at += 16;
      const std::uint32_t loops = static_cast<std::uint32_t>(lo & 0x7FFF), flag = static_cast<std::uint32_t>((lo >> 58) & 3);
      std::uint32_t count = static_cast<std::uint32_t>((lo >> 60) & 15);
      if (count == 0) count = 16;
      if ((lo >> 46) & 1) setPrim(static_cast<std::uint32_t>((lo >> 47) & 0x7FF));
      for (std::uint32_t l = 0; l < loops; ++l) {
        for (std::uint32_t r = 0; r < count; ++r) {
          const std::uint32_t reg = static_cast<std::uint32_t>((regs >> (4 * r)) & 15);
          if (flag == 0) {
            packed(reg, data + at);
            at += 16;
          } else {
            listed(reg, u64(data + at));
            at += 8;
          }
        }
      }
      if (flag == 1 && ((loops * count) & 1) != 0) at += 8;
    }
    flush();
    return std::move(out_);
  }

 private:
  void setPrim(std::uint32_t prim) {
    flush();
    prim_ = prim;
  }
  void setAlpha(std::uint64_t value) {
    switch (value & 0xFF) {
      case 0x48: blend_ = view::CinematicCardBlend::Additive; break;
      case 0x42: blend_ = view::CinematicCardBlend::Subtractive; break;
      case 0x44: blend_ = view::CinematicCardBlend::Normal; break;
      default: blend_ = view::CinematicCardBlend::None; break;
    }
  }
  void packed(std::uint32_t reg, const std::uint8_t* q) {
    const std::uint32_t w0 = u32(q), w1 = u32(q + 4), w2 = u32(q + 8), w3 = u32(q + 12);
    switch (reg) {
      case 14:   // A+D: the data in the low half, the register's address in the third word
        if ((w2 & 0xFF) == 0x43) setAlpha(w0);
        break;
      case 1: colour_ = {static_cast<std::uint8_t>(w0), static_cast<std::uint8_t>(w1), static_cast<std::uint8_t>(w2), static_cast<std::uint8_t>(w3)}; break;
      case 3: u_ = static_cast<float>(w0 & 0x3FFFu) / 16.0f; v_ = static_cast<float>(w1 & 0x3FFFu) / 16.0f; break;
      case 5: vertex(placeX(w0), static_cast<float>(static_cast<std::int32_t>(w1 & 0xFFFFu) - 0x7900) / 8.0f, (w3 & 0x8000u) == 0); break;
      default: break;
    }
  }
  void listed(std::uint32_t reg, std::uint64_t v) {
    switch (reg) {
      case 0: setPrim(static_cast<std::uint32_t>(v & 0x7FF)); break;
      case 1: colour_ = {static_cast<std::uint8_t>(v), static_cast<std::uint8_t>(v >> 8), static_cast<std::uint8_t>(v >> 16), static_cast<std::uint8_t>(v >> 24)}; break;
      case 3: u_ = static_cast<float>(v & 0x3FFFu) / 16.0f; v_ = static_cast<float>((v >> 16) & 0x3FFFu) / 16.0f; break;
      case 5: vertex(placeX(static_cast<std::uint32_t>(v)), placeY(static_cast<std::uint32_t>(v >> 16)), true); break;
      case 7: texture_ = v; break;
      default: break;
    }
  }
  void vertex(float x, float y, bool kick) {
    view::CinematicCardVertex v;
    v.x = x;
    v.y = y;
    v.colour = colour_;
    v.kick = kick;
    if (((prim_ >> 4) & 1) != 0) {
      v.u = u_;
      v.v = v_;
    }
    if (current_.vertices.empty()) {
      current_.shape = (prim_ & 7) == 6 ? view::CinematicCardShape::Sprite : view::CinematicCardShape::Strip;
      current_.blend = ((prim_ >> 6) & 1) != 0 ? blend_ : view::CinematicCardBlend::None;
      current_.texture = ((prim_ >> 4) & 1) != 0 ? texture_ : 0;
      if (current_.texture == (kBarTexture | (static_cast<std::uint64_t>(buffer_) << 5))) {
        current_.texture = kBarTexture;
        current_.previousPicture = true;
      }
    }
    current_.vertices.push_back(v);
    if (current_.shape == view::CinematicCardShape::Sprite && current_.vertices.size() == 2) flush();
  }
  void flush() {
    if (current_.vertices.empty()) return;
    out_.push_back(std::move(current_));
    current_ = {};
  }

  std::uint32_t prim_ = 0, buffer_ = 0;
  view::CinematicCardBlend blend_ = view::CinematicCardBlend::None;
  std::uint64_t texture_ = 0;
  std::array<std::uint8_t, 4> colour_{};
  float u_ = 0.0f, v_ = 0.0f;
  OraclePrimitive current_;
  std::vector<OraclePrimitive> out_;
};

// The texture the oracle's register names, read as the chip would (`readHudTexture` over the card's chain played into an image memory), once for each register: the reference the plan's picture must equal.
struct Resolver {
  explicit Resolver(const std::vector<std::uint8_t>& pack) : pack_(pack) {}

  const kamata::assets::CinematicTexture* texture(std::uint32_t card, std::uint64_t reg) {
    if (!played_[card]) {
      if (!kamata::assets::playCinematicCard(pack_, card, memory_[card]).ok()) return nullptr;
      played_[card] = true;
    }
    auto found = textures_[card].find(reg);
    if (found == textures_[card].end()) {
      const auto read = kamata::assets::readHudTexture(memory_[card], reg);
      kamata::assets::CinematicTexture t;
      if (read.ok()) t = {read.value.width, read.value.height, kamata::assets::toRgba8(read.value)};
      found = textures_[card].emplace(reg, std::move(t)).first;
    }
    return found->second.width == 0 ? nullptr : &found->second;
  }

 private:
  const std::vector<std::uint8_t>& pack_;
  std::array<kamata::assets::gs::ImageMemory, 5> memory_;
  std::array<bool, 5> played_{};
  std::array<std::map<std::uint64_t, kamata::assets::CinematicTexture>, 5> textures_;
};

// The primitive's texels lie inside the texture (a texel of margin for the filter) and at least one visible texel (alpha not zero) is in the rectangle its vertices span: the picture and the texels name something that is there.
bool showsSomething(const kamata::assets::CinematicTexture& tex, const view::CinematicCardPrimitive& p) {
  float left = 1e9f, top = 1e9f, right = -1e9f, bottom = -1e9f;
  for (const auto& v : p.vertices) {
    left = std::min(left, v.u);
    right = std::max(right, v.u);
    top = std::min(top, v.v);
    bottom = std::max(bottom, v.v);
  }
  if (left < -1.0f || top < -1.0f || right > static_cast<float>(tex.width) + 1.0f || bottom > static_cast<float>(tex.height) + 1.0f) return false;
  for (std::uint32_t y = static_cast<std::uint32_t>(std::max(top, 0.0f)); y < std::min(tex.height, static_cast<std::uint32_t>(bottom) + 1); ++y) {
    for (std::uint32_t x = static_cast<std::uint32_t>(std::max(left, 0.0f)); x < std::min(tex.width, static_cast<std::uint32_t>(right) + 1); ++x) {
      if (tex.rgba[(y * tex.width + x) * 4 + 3] != 0) return true;
    }
  }
  return false;
}

struct Totals {
  unsigned mismatches = 0, show = 5;
  unsigned long long compared = 0;
  void bad(std::uint32_t tick, std::uint32_t card, std::uint32_t counter, const char* what, double oracle, double ours) {
    ++mismatches;
    if (mismatches <= show) std::printf("DIFFERS tick %u (card %u, counter %u): %s: oracle %.9g, ours %.9g\n", tick, card, counter, what, oracle, ours);
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::printf("usage: cinematic_cards_lockstep <fx.bin> <disc folder or CHD> [--show K]\n");
    return 2;
  }
  Totals t;
  for (int i = 3; i + 1 < argc; ++i) {
    if (std::strcmp(argv[i], "--show") == 0) t.show = static_cast<unsigned>(std::strtoul(argv[i + 1], nullptr, 10));
  }
  Bytes file;
  {
    std::ifstream in(argv[1], std::ios::binary);
    if (!in) {
      std::printf("SKIP: no capture at %s\n", argv[1]);
      return kExitSkip;
    }
    file.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
  }
  auto game = kamata::assets::GameFiles::open(argv[2]);
  if (!game.ok()) {
    std::printf("SKIP: %s\n", game.error.c_str());
    return kExitSkip;
  }
  const auto loaded = kamata::host::cinematicLoadOf(*game.value);
  if (!loaded.ok()) {
    std::printf("ERROR: %s\n", loaded.error.c_str());
    return 2;
  }
  const ui::CinematicPlan& plan = loaded.value.plan;
  const auto& pictures = loaded.value.pictures.pictures;
  if (const auto checked = ui::checkCinematicPlan(plan); !checked.ok()) {
    std::printf("ERROR: %s\n", checked.error.c_str());
    return 2;
  }

  const auto pack = game.value->archive().readUnpacked(game.value->release().cinematic.characterEntry);
  if (!pack.ok()) {
    std::printf("ERROR: %s\n", pack.error.c_str());
    return 2;
  }
  Resolver resolver(pack.value);

  std::map<std::uint32_t, const std::uint8_t*> cards;   // kind 12 by game tick
  for (std::size_t at = 0; at + 12 <= file.size();) {
    const std::uint32_t kind = u32(&file[at]), tick = u32(&file[at + 4]), bytes = u32(&file[at + 8]);
    if (at + 12 + bytes > file.size()) {
      std::printf("ERROR: fx.bin is cut\n");
      return 2;
    }
    if (kind == 12) cards[tick] = &file[at + 12];
    at += 12 + bytes;
  }
  if (cards.empty()) {
    std::printf("SKIP: the capture has no card records (kind 12)\n");
    return kExitSkip;
  }

  ui::CinematicScreen screen(plan);
  ReadyStream stream;
  unsigned long long cardTicks = 0, primitives = 0, vertices = 0, textured = 0, unresolved = 0;
  std::uint32_t tick = kFirstGameTick;
  for (; tick < 3520; ++tick) {
    ui::CinematicInput input;
    input.fieldOffset = ((tick - kFirstGameTick) & 1u) != 0 ? 0u : 8u;   // the flow's: the screen's first tick is the game's 360, whose field is even (docs/behaviour/cinematic.md 4.6)
    const auto& frame = screen.step(input, stream);
    const auto record = cards.find(tick);
    if (record == cards.end()) {
      if (!frame.cardPrimitives.empty()) t.bad(tick, frame.card, frame.cardCounter, "primitives on a tick the oracle drew no card", 0, static_cast<double>(frame.cardPrimitives.size()));
      if (frame.done()) break;
      continue;
    }
    const std::uint8_t* r = record->second;
    const std::uint32_t card = u32(r), counter = u32(r + 4), buffer = u32(r + 12), field = u32(r + 16), bytes = u32(r + 20);
    ++cardTicks;
    ++t.compared;
    if (card != frame.card) t.bad(tick, card, counter, "card", card, frame.card);
    if (counter != frame.cardCounter) t.bad(tick, card, counter, "counter", counter, frame.cardCounter);
    if (field != ((frame.tick & 1u) != 0 ? 0u : 8u)) t.bad(tick, card, counter, "the buffer's offset", field, (frame.tick & 1u) != 0 ? 0u : 8u);
    Packet packet;
    const auto expected = packet.read(r + 24, bytes, buffer);
    const auto& ours = frame.cardPrimitives;
    ++t.compared;
    if (expected.size() != ours.size()) {
      t.bad(tick, card, counter, "primitive count", static_cast<double>(expected.size()), static_cast<double>(ours.size()));
      continue;
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
      const auto& e = expected[i];
      const auto& o = ours[i];
      ++primitives;
      t.compared += 5;
      const view::CinematicCardSource source = e.previousPicture ? view::CinematicCardSource::PreviousFrame : (e.texture != 0 ? view::CinematicCardSource::Picture : view::CinematicCardSource::None);
      if (source != o.source) t.bad(tick, card, counter, "source", static_cast<double>(source), static_cast<double>(o.source));
      if (source == view::CinematicCardSource::Picture && o.source == view::CinematicCardSource::Picture) {   // the oracle's register read as the chip would, against the plan's picture
        ++textured;
        const kamata::assets::CinematicTexture* reference = resolver.texture(frame.card, e.texture);
        if (reference == nullptr || o.picture >= pictures.size()) {
          ++unresolved;
          t.bad(tick, card, counter, "no picture at the register", static_cast<double>(e.texture & 0xFFFFFFFFu), static_cast<double>(o.picture));
        } else {
          const kamata::assets::CinematicTexture& picture = pictures[o.picture];
          if (reference->width != picture.width || reference->height != picture.height || reference->rgba != picture.rgba) t.bad(tick, card, counter, "the picture's texels", static_cast<double>(o.picture), static_cast<double>(e.texture & 0xFFFFFFFFu));
          if (!showsSomething(picture, o)) {
            ++unresolved;
            t.bad(tick, card, counter, "no visible texel at the primitive's texels", static_cast<double>(o.picture), 0);
          }
        }
      }
      if (e.shape != o.shape) t.bad(tick, card, counter, "shape", static_cast<double>(e.shape), static_cast<double>(o.shape));
      if (e.blend != o.blend) t.bad(tick, card, counter, "blend", static_cast<double>(e.blend), static_cast<double>(o.blend));
      if (e.vertices.size() != o.vertices.size()) {
        t.bad(tick, card, counter, "vertex count", static_cast<double>(e.vertices.size()), static_cast<double>(o.vertices.size()));
        continue;
      }
      for (std::size_t j = 0; j < e.vertices.size(); ++j) {
        const auto& a = e.vertices[j];
        const auto& b = o.vertices[j];
        ++vertices;
        t.compared += 7;
        if (a.x != b.x) t.bad(tick, card, counter, "x", a.x, b.x);
        if (a.y != b.y) t.bad(tick, card, counter, "y", a.y, b.y);
        if (a.u != b.u) t.bad(tick, card, counter, "u", a.u, b.u);
        if (a.v != b.v) t.bad(tick, card, counter, "v", a.v, b.v);
        if (a.colour != b.colour) t.bad(tick, card, counter, "colour", u32(a.colour.data()), u32(b.colour.data()));
        if (a.kick != b.kick) t.bad(tick, card, counter, "kick", a.kick, b.kick);
      }
    }
    if (frame.done()) break;
  }
  std::printf("%llu card ticks, %llu primitives, %llu vertices, %llu values compared; %llu textured primitives, %llu with no picture or no visible texel\n", cardTicks, primitives, vertices, t.compared, textured, unresolved);
  std::printf("%s: %u differences\n", t.mismatches == 0 ? "OK" : "FAIL", t.mismatches);
  return t.mismatches == 0 ? 0 : 1;
}

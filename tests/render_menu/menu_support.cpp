#include "menu_support.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <utility>

#include "assets/hud/hud_files.h"
#include "assets/hud/hud_font.h"
#include "assets/image_string.h"
#include "assets/inline_label.h"
#include "assets/menu/menu_letters.h"
#include "assets/menu/menu_text.h"
#include "assets/menu/menu_font.h"

namespace kamata::render_menu_test {
namespace {

using view::MenuPrimitive;

struct PrimitiveAddress {
  std::uint32_t address;
  MenuPrimitive primitive;
};
// The trace header's primitives, by address (the same table as lane K's walk runner: tests/menu/walk_run.cpp).
constexpr PrimitiveAddress kPrimitives[] = {
    {0x258048, MenuPrimitive::ColourFetch}, {0x2583F0, MenuPrimitive::Gauge},        {0x250458, MenuPrimitive::Text},          {0x257F00, MenuPrimitive::ColourFade},
    {0x24C0D8, MenuPrimitive::Sprite},      {0x250788, MenuPrimitive::TextWidth},    {0x257EB0, MenuPrimitive::ColourSave},    {0x257FE0, MenuPrimitive::ColourRestore},
    {0x259920, MenuPrimitive::GradientLine},{0x250720, MenuPrimitive::TextShadow},   {0x276A18, MenuPrimitive::TextFaded},     {0x2585D8, MenuPrimitive::GaugeEased},
    {0x259E30, MenuPrimitive::FadeOutStep}, {0x250848, MenuPrimitive::LayoutBlock},  {0x2599F0, MenuPrimitive::Fill},          {0x259420, MenuPrimitive::Letters3d},
    {0x259EF0, MenuPrimitive::FadeInStep},  {0x24C398, MenuPrimitive::SpriteWidth},  {0x274810, MenuPrimitive::Unnamed274810}, {0x276920, MenuPrimitive::Unnamed276920},
    {0x251230, MenuPrimitive::TextId},      {0x2C09A8, MenuPrimitive::HintSet},      {0x24D388, MenuPrimitive::EnterScreen},   {0x24D3C0, MenuPrimitive::ListConfirm},
    {0x24D410, MenuPrimitive::ListCancel},  {0x24D460, MenuPrimitive::ListNav},      {0x274120, MenuPrimitive::ResourceLoad},
    {0x250F28, MenuPrimitive::InfoLine},    {0x2508A8, MenuPrimitive::InfoGlyph},
    // logged from version 2 on: the draw state, the scan-line packet writer, the main menu's dot lattice
    {0x258080, MenuPrimitive::DrawState},   {0x275DB0, MenuPrimitive::LinePacket},   {0x275AA8, MenuPrimitive::DotLattice},
};

constexpr std::uint32_t kStackFirst = 0x01F00000, kStackLast = 0x02000000;   // the guest stack: a string argument in it is a copy the trace cannot show
constexpr std::size_t kTextArgument = 3;                                       // the string of `0x250458` and `0x250720`
constexpr std::uint32_t kThreadFlag = 1;

bool primitiveAt(std::uint32_t address, MenuPrimitive& out) {
  for (const PrimitiveAddress& p : kPrimitives) {
    if (p.address == address) {
      out = p.primitive;
      return true;
    }
  }
  return false;
}

}  // namespace

bool framesOfTrace(const menutest::MenuTrace& trace, std::uint32_t from, std::uint32_t to, std::vector<view::MenuCallFrame>& frames, std::string& error) {
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  if (!trace.readSpan(from, to, ticks, before, error)) return false;
  frames.clear();
  for (const menutest::TraceTick& tick : ticks) {
    view::MenuCallFrame frame;
    std::map<std::pair<std::uint8_t, std::uint32_t>, std::uint16_t> counts;
    for (const menutest::TraceEvent& event : tick.events) {
      if (event.isDraw) continue;
      const menutest::TraceCall& call = tick.calls[event.index];
      const menutest::TraceFunction& fn = trace.functions()[call.function];
      if (fn.kind != 'P' || (call.flags & kThreadFlag) != 0) continue;
      view::MenuCall out;
      if (!primitiveAt(fn.address, out.primitive)) {
        error = "the trace logs a primitive (" + fn.name + ") the frame has no enumerator for";
        return false;
      }
      out.site = call.returnAddress;
      out.index = counts[{static_cast<std::uint8_t>(out.primitive), out.site}]++;
      out.intCount = static_cast<std::uint8_t>(std::min<std::size_t>(call.ints.size(), view::kMenuCallInts));
      for (std::size_t i = 0; i < out.intCount; ++i) out.ints[i] = call.ints[i];
      const bool letters = out.primitive == MenuPrimitive::Letters3d;   // `0x259420(string, mode)`: the string is the first argument
      const std::size_t textArgument = letters ? 0 : kTextArgument;
      if ((out.primitive == MenuPrimitive::Text || out.primitive == MenuPrimitive::TextShadow || letters) && out.intCount > textArgument) {
        const std::uint32_t at = out.ints[textArgument];
        if ((!call.pointed.empty() && !call.pointed[0].empty()) || (at >= kStackFirst && at < kStackLast)) {
          // The bytes behind the string argument (a version 2 trace holds them for every text call): they become the frame's own text, whatever the address (the executable, the stack, the game's shared text buffer); a version 1 trace holds nothing and the word names the stack copy.
          if (!call.pointed.empty() && !call.pointed[0].empty()) {
            std::string text;
            for (const std::uint8_t b : call.pointed[0]) {
              if (b == 0) break;
              text.push_back(static_cast<char>(b));
            }
            const std::uint32_t offset = static_cast<std::uint32_t>(frame.textPool.size());
            frame.textPool.insert(frame.textPool.end(), text.begin(), text.end());
            frame.textPool.push_back(0);
            out.ints[textArgument] = view::text_ref::runtime(offset);
          } else {
            out.ints[textArgument] = view::text_ref::stackCopy(at);
          }
        }
      }
      if (out.primitive == MenuPrimitive::Fill && !call.pointed.empty() && call.pointed[0].size() >= 16) {   // the rectangle behind the pointer (version 2)
        for (std::size_t k = 0; k < view::kMenuCallExtra; ++k) {
          const std::vector<std::uint8_t>& p = call.pointed[0];
          out.extra[k] = std::uint32_t{p[4 * k]} | std::uint32_t{p[4 * k + 1]} << 8 | std::uint32_t{p[4 * k + 2]} << 16 | std::uint32_t{p[4 * k + 3]} << 24;
        }
      }
      frame.calls.push_back(out);
    }
    frames.push_back(std::move(frame));
  }
  return true;
}

bool layerArtFromExecutable(const assets::ExecutableImage& image, const assets::ReleaseInfo& release, render::menu::MenuLayerArt& art, std::string& error) {
  const auto sprites = assets::readSpriteRecords(image, release.menu.spriteTable, release.menu.spriteCount);
  if (!sprites.ok()) {
    error = sprites.error;
    return false;
  }
  art = {};
  for (std::size_t i = 0; i < sprites.value.size(); ++i) {
    const assets::HudSprite& r = sprites.value[i];
    art.sprites.push_back({r.x, r.y, r.width, r.height, render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + static_cast<std::uint32_t>(i)}});
  }
  for (std::int32_t d = 0; d < assets::kMenuFontDescriptors; ++d) {
    const auto font = assets::readHudFont(image, release.hud, d);
    if (!font.ok()) {
      error = font.error;
      return false;
    }
    render::menu::MenuFontArt f;
    f.cellWidth = static_cast<std::int16_t>(font.value.cellWidth);
    f.cellHeight = static_cast<std::int16_t>(font.value.cellHeight);
    f.cellsPerRow = static_cast<std::int16_t>(font.value.cellsPerRow);
    f.advance = font.value.advance;
    if (font.value.texture != 0) f.texture = render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + 0x1000u + static_cast<std::uint32_t>(d)};
    art.fonts.push_back(f);
  }
  return true;
}

bool loadedEntriesOfTrace(const menutest::MenuTrace& trace, std::uint32_t tick, std::vector<std::uint32_t>& entries, std::string& error) {
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  if (!trace.readSpan(trace.firstTick(), tick, ticks, before, error)) return false;
  constexpr std::uint32_t kResourceLoad = 0x274120;
  std::vector<std::pair<std::uint32_t, std::pair<std::uint32_t, std::uint32_t>>> byHeap;   // heap: (first entry, count), in the order of the loads
  for (const menutest::TraceTick& t : ticks) {
    for (const menutest::TraceCall& call : t.calls) {
      if (trace.functions()[call.function].address != kResourceLoad || call.ints.size() < 3 || (call.flags & 1) != 0) continue;
      const std::pair<std::uint32_t, std::uint32_t> load{call.ints[0], call.ints[1]};
      byHeap.erase(std::remove_if(byHeap.begin(), byHeap.end(), [&](const auto& h) { return h.first == call.ints[2] || h.second == load; }), byHeap.end());
      byHeap.push_back({call.ints[2], load});
    }
  }
  entries.clear();
  for (const auto& h : byHeap) {
    for (std::uint32_t e = h.second.first; e < h.second.first + h.second.second; ++e) entries.push_back(e);
  }
  return true;
}

render::menu::MenuLayerArt layerArtFromMenuArt(const assets::MenuArt& menuArt, const std::vector<std::uint32_t>& loaded) {
  render::menu::MenuLayerArt art;
  const auto id = [](std::int32_t sheet) { return render::TextureId{static_cast<std::uint32_t>(render::kFirstHudTexture) + static_cast<std::uint32_t>(sheet)}; };
  for (const assets::MenuSprite& s : menuArt.sprites) {
    render::menu::MenuSpriteArt out{s.record.x, s.record.y, s.record.width, s.record.height, render::kNoTexture};
    const assets::MenuPicture* pick = s.pictures.empty() ? nullptr : &s.pictures.front();
    std::ptrdiff_t best = -1;
    for (const assets::MenuPicture& p : s.pictures) {   // the most recently loaded source wins
      const std::uint32_t entry = menuArt.sources[static_cast<std::size_t>(p.source)].entry;
      const auto at = std::find(loaded.rbegin(), loaded.rend(), entry);
      const std::ptrdiff_t rank = at == loaded.rend() ? -1 : static_cast<std::ptrdiff_t>(loaded.rend() - at);
      if (rank > best) {
        best = rank;
        pick = &p;
      }
    }
    if (pick != nullptr) out.texture = id(pick->sheet);
    if (!s.strips.empty()) {   // the strip of the most recently loaded source
      const assets::MenuPicture* strip = &s.strips.front();
      std::ptrdiff_t bestStrip = -1;
      for (const assets::MenuPicture& p : s.strips) {
        const std::uint32_t entry = menuArt.sources[static_cast<std::size_t>(p.source)].entry;
        const auto at = std::find(loaded.rbegin(), loaded.rend(), entry);
        const std::ptrdiff_t rank = at == loaded.rend() ? -1 : static_cast<std::ptrdiff_t>(loaded.rend() - at);
        if (rank > bestStrip) {
          bestStrip = rank;
          strip = &p;
        }
      }
      out.strip = id(strip->sheet);
      out.stripWidth = static_cast<std::int16_t>(s.stripWidth);
    }
    art.sprites.push_back(out);
  }
  art.fonts.resize(assets::kMenuFontDescriptors);
  for (const assets::MenuFont& f : menuArt.fonts) {
    render::menu::MenuFontArt out;
    out.cellWidth = static_cast<std::int16_t>(f.font.cellWidth);
    out.cellHeight = static_cast<std::int16_t>(f.font.cellHeight);
    out.cellsPerRow = static_cast<std::int16_t>(f.font.cellsPerRow);
    out.advance = f.font.advance;
    const assets::MenuFontPicture* best = nullptr;
    for (const assets::MenuFontPicture& p : f.pictures) {
      if (best == nullptr || p.writtenCharacters > best->writtenCharacters) best = &p;
    }
    if (best != nullptr) out.texture = id(best->picture.sheet);
    if (f.font.id >= 0 && static_cast<std::size_t>(f.font.id) < art.fonts.size()) art.fonts[static_cast<std::size_t>(f.font.id)] = out;
  }
  return art;
}

bool latticeWordsOfTrace(const menutest::MenuTrace& trace, std::uint32_t tick, render::menu::LatticeWords& words, std::string& error) {
  constexpr std::uint32_t kProjection = 0x1DE0CB0, kCamera = 0x1DE0E10, kLatticeBlock = 0x335030, kColourTable = 0x334BBC, kColourEntry = 0x7D;
  const int projection = trace.blockIndex(kProjection), camera = trace.blockIndex(kCamera), block = trace.blockIndex(kLatticeBlock), colours = trace.blockIndex(kColourTable);
  if (projection < 0 || camera < 0 || block < 0 || colours < 0) return false;
  std::vector<menutest::TraceTick> ticks;
  menutest::MenuTrace::Before before;
  if (!trace.readSpan(tick, tick, ticks, before, error) || ticks.size() != 1) return false;
  const auto floats = [&](int index, float* out, std::size_t count) {
    const std::vector<std::uint8_t>& bytes = ticks[0].blocks[static_cast<std::size_t>(index)];
    if (bytes.size() < 4 * count) return false;
    for (std::size_t i = 0; i < count; ++i) {
      std::uint32_t bits = std::uint32_t{bytes[4 * i]} | std::uint32_t{bytes[4 * i + 1]} << 8 | std::uint32_t{bytes[4 * i + 2]} << 16 | std::uint32_t{bytes[4 * i + 3]} << 24;
      std::memcpy(&out[i], &bits, sizeof bits);
    }
    return true;
  };
  if (!floats(projection, words.projection.data(), 9) || !floats(camera, words.camera.data(), 7) || !floats(block, words.lattice.data(), 7)) return false;
  const std::vector<std::uint8_t>& table = ticks[0].blocks[static_cast<std::size_t>(colours)];
  if (table.size() < 4 * (kColourEntry + 1)) return false;
  words.colour = std::uint32_t{table[4 * kColourEntry]} | std::uint32_t{table[4 * kColourEntry + 1]} << 8 | std::uint32_t{table[4 * kColourEntry + 2]} << 16 | std::uint32_t{table[4 * kColourEntry + 3]} << 24;
  return true;
}

render::menu::MenuLettersArt lettersArtOf(const assets::MenuLetters& letters, const assets::MenuColours& colours) {
  render::menu::MenuLettersArt out;
  out.verticalSqueeze = letters.verticalSqueeze;
  out.colours = colours.words;
  for (std::size_t i = 0; i < out.fonts.size() && i < letters.fonts.size(); ++i) {
    const assets::MenuLetterFont& in = letters.fonts[i];
    render::menu::MenuLetterFontArt& f = out.fonts[i];
    f.advance = in.advance;
    f.terminatorAdvance = in.terminatorAdvance;
    for (const assets::MenuLetterGlyph& g : in.glyphs) {
      render::menu::MenuLetterGlyphArt glyph;
      for (const assets::MenuLetterTriangle& t : g.triangles) {
        render::menu::MenuLetterTriangleArt tri;
        for (std::size_t k = 0; k < 3; ++k) tri.x[k] = t.corners[k].x, tri.y[k] = t.corners[k].y, tri.colourIndex[k] = t.corners[k].colourIndex;
        glyph.triangles.push_back(tri);
      }
      f.glyphs.push_back(std::move(glyph));
    }
  }
  return out;
}

void addTitleLettersPose(view::MenuCallFrame& frame, const render::menu::MenuLettersArt& letters, const render::menu::MenuTextLookup& lookup) {
  constexpr std::uint32_t kTitleSite = 0x283CF4;
  constexpr float kX = 320.0f, kY = 29.0f, kScale = 0.5098f;
  for (view::MenuCall& c : frame.calls) {
    if (c.primitive != MenuPrimitive::Letters3d || c.site != kTitleSite) continue;
    const std::int32_t font = static_cast<std::int32_t>(c.ints[1]) >> 16;
    if (font < 0 || font >= static_cast<std::int32_t>(letters.fonts.size())) continue;
    const render::menu::MenuLetterFontArt& f = letters.fonts[static_cast<std::size_t>(font)];
    const std::string text = render::menu::resolveMenuText(c.ints[0], frame.textPool, lookup);
    float width = 0.0f;   // `0x2596B8`: -0.5 * sum((advance + 90) * scale / 16) over the characters after the first and the terminator
    for (std::size_t i = 1; i < text.size(); ++i) {
      const unsigned char ch = static_cast<unsigned char>(text[i]);
      if (ch >= 0x20 && ch <= 0x7E) width += (f.advance[ch - 0x20] + 90.0f) * kScale / 16.0f;
    }
    width += (f.terminatorAdvance + 90.0f) * kScale / 16.0f;
    const float x = kX - 0.5f * width, y = kY, scale = kScale;
    std::memcpy(&c.extra[0], &x, 4);
    std::memcpy(&c.extra[1], &y, 4);
    std::memcpy(&c.extra[2], &scale, 4);
  }
}

render::menu::MenuTextLookup textLookup(const assets::ExecutableImage& image) { return assets::menuExeTextLookup(image); }

}  // namespace kamata::render_menu_test

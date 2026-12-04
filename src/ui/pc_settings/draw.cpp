#include "ui/pc_settings/draw.h"

namespace kamata::ui::pc_settings {

namespace {

using view::MenuPrimitive;

// The `site` of a call is the address a game call returns to; ours are constants outside the executable's range (it ends below 0x400000), one per kind of call.
constexpr std::uint32_t kSiteText = 0x7E000001, kSiteShadow = 0x7E000002, kSiteSprite = 0x7E000003, kSiteFill = 0x7E000004, kSiteLine = 0x7E000005, kSiteInfoGlyph = 0x7E000006;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }

}  // namespace

int textWidth(const FontAdvance& advance, std::string_view text) {
  int width = 0;
  for (const char raw : text) {
    const std::uint32_t code = static_cast<std::uint8_t>(raw);
    if (code >= kFirstCharacter && code < kFirstCharacter + kCharacters) width += advance[code - kFirstCharacter];
  }
  return width;
}

view::MenuCall& Canvas::append(MenuPrimitive primitive, std::uint32_t site, std::initializer_list<std::uint32_t> ints) {
  view::MenuCall call;
  call.primitive = primitive;
  call.anchor = anchor_;
  call.site = site;
  call.index = counts_[{static_cast<std::uint8_t>(primitive), site}]++;
  call.intCount = static_cast<std::uint8_t>(ints.size());
  std::size_t i = 0;
  for (const std::uint32_t value : ints) call.ints[i++] = value;
  frame_.calls.push_back(call);
  return frame_.calls.back();
}

// The text goes into the frame's pool and the call names it by a runtime word (view::text_ref); the builder resolves it like any other.
std::uint32_t Canvas::pooled(std::string_view text) {
  const std::uint32_t offset = static_cast<std::uint32_t>(frame_.textPool.size());
  frame_.textPool.insert(frame_.textPool.end(), text.begin(), text.end());
  frame_.textPool.push_back('\0');
  return view::text_ref::runtime(offset);
}

void Canvas::text(int font, int x, int y, std::string_view text, Colour colour) { append(MenuPrimitive::Text, kSiteText, {asWord(font), asWord(x), asWord(y), pooled(text), colour}); }

void Canvas::textShadow(int font, int x, int y, std::string_view text, Colour shadow, Colour colour) {
  const std::uint32_t word = pooled(text);   // one copy for both runs
  append(MenuPrimitive::Text, kSiteShadow, {asWord(font), asWord(x), asWord(y), word, shadow});
  append(MenuPrimitive::Text, kSiteText, {asWord(font), asWord(x + 2), asWord(y + 2), word, colour});
}

void Canvas::sprite(int sprite, int x, int y, Colour tint, std::uint32_t depth) { append(MenuPrimitive::Sprite, kSiteSprite, {asWord(sprite), asWord(x), asWord(y), depth, 1, tint}); }

void Canvas::fill(int x, int y, int width, int height, Colour colour, std::uint32_t depth) {
  view::MenuCall& call = append(MenuPrimitive::Fill, kSiteFill, {0, colour, depth, 1});   // no rectangle address: the values are in `extra`
  call.extra = {asWord(x), asWord(y), asWord(width), asWord(height)};
}

void Canvas::line(int x0, int y0, int x1, int y1, Colour from, Colour to, std::uint32_t depth) {
  append(MenuPrimitive::GradientLine, kSiteLine, {asWord(x0), asWord(y0), asWord(x1), asWord(y1), from, to, depth});
}

namespace {

std::uint32_t glyphOf(const InfoFont& font, char raw) {
  const std::uint32_t code = static_cast<std::uint8_t>(raw);
  return font.glyph[code >= kFirstCharacter && code < kFirstCharacter + kCharacters ? code - kFirstCharacter : 0];   // anything else draws as a space
}

int advanceOf(const InfoFont& font, std::uint32_t glyph) { return glyph < font.advance.size() ? font.advance[glyph] : kInfoCell; }

}  // namespace

int infoTextWidth(const InfoFont& font, std::string_view text) {
  int width = 0;
  for (const char raw : text) width += advanceOf(font, glyphOf(font, raw));
  return width;
}

int Canvas::infoText(const InfoFont& font, int x, int y, std::string_view text, Colour colour) {
  for (const char raw : text) {
    const std::uint32_t glyph = glyphOf(font, raw);
    append(MenuPrimitive::InfoGlyph, kSiteInfoGlyph, {glyph, asWord(x), asWord(y), colour});
    x += advanceOf(font, glyph);
  }
  return x;
}

int Canvas::infoParagraph(const InfoFont& font, int x, int y, int width, int lineHeight, std::string_view text, Colour colour) {
  int lines = 0;
  for (;;) {
    while (!text.empty() && text.front() == ' ') text.remove_prefix(1);
    if (text.empty()) break;
    // The longest run of whole words that fits (at least one word).
    std::size_t end = 0;
    for (std::size_t at = 0; at < text.size();) {
      const std::size_t next = text.find(' ', at);
      const std::size_t wordEnd = next == std::string_view::npos ? text.size() : next;
      if (end != 0 && infoTextWidth(font, text.substr(0, wordEnd)) > width) break;
      end = wordEnd;
      at = wordEnd + 1;
    }
    infoText(font, x, y + lines * lineHeight, text.substr(0, end), colour);
    ++lines;
    text.remove_prefix(end);
  }
  return lines;
}

}  // namespace kamata::ui::pc_settings

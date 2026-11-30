#include "ui/menu/kit/menu_kit.h"

#include <cstddef>

namespace kamata::ui::menu {

using view::MenuPrimitive;

namespace {

// The addresses inside the game's own primitives where they call others (the trace's `ra` of the inner calls): kit data, not a screen's.
constexpr Site kGaugeFromEased = 0x258630;
constexpr Site kTextFromShadow = 0x250754;
constexpr Site kSpriteFromWidth = 0x24C3D8;
constexpr Site kFillFromFadeIn = 0x259F64;
constexpr Site kFillFromFadeOut = 0x259EA4;
constexpr Site kDrawStateFromFadeIn[2] = {0x259F28, 0x259F88};   // the two draw-state calls inside each fade (read from the disassembly)
constexpr Site kDrawStateFromFadeOut[2] = {0x259E68, 0x259EC8};
constexpr Site kCueFromConfirm = 0x24D3F8;
constexpr Site kCueFromCancel = 0x24D448;   // [assumed: the same place in 0x24D410 as 0x24D3F8 is in 0x24D3C0; no trace of W1 shows a cancel]
constexpr Site kCueFromNav = 0x24D650;
constexpr Site kPictureSprite = 0x24C5E0;   // inside 0x24C5A8, the picture: the backdrop sprite after the strip
constexpr std::uint32_t kPictureSpriteId = 0x1B;
constexpr std::uint32_t kPictureTint = 0x80808080;
constexpr Site kPictureSend = 0x24C5FC;                                 // inside 0x24C5A8: the return of its `0x21F980` (K8 R7)
constexpr std::uint32_t kSend = 0x21F980, kSendSection10 = 0x1E30674;   // the send and its slot (the race's loader: the common file's section 10)
constexpr std::uint32_t kFullScreenRect = 0x1D6ABF0;   // the rectangle the fades fill: the game's own block
constexpr int kScreenWidth = 0x280;
constexpr int kScreenHeight = 0x1C0;

std::uint32_t asWord(int value) { return static_cast<std::uint32_t>(value); }

// The game indexes its colour table and its save slots by raw address arithmetic (`0x258048`, `0x257EB0`, `0x257FE0`, `0x257F00`: table + 4 * id, no bound). The words just past the table's 256 entries
// (the select car's gearbox letters use 0x130 and 0x13B) are kept as `KitState::pastTable` (view::menu_colour); an id beyond those reaches memory nothing reads: the kit makes the call and reads zero.
bool inSlots(int slot) { return slot >= 0 && static_cast<std::size_t>(slot) < kColourSlots; }

}  // namespace

std::uint32_t* MenuKit::colourWord(int id) {
  if (id < 0) return nullptr;
  const std::size_t at = static_cast<std::size_t>(id);
  if (at < kColourEntries) return &state_.kit.colours[at];
  if (view::menu_colour::isPastTable(static_cast<std::uint32_t>(id))) return &state_.kit.pastTable[at - kColourEntries];
  return nullptr;
}

view::MenuCall& MenuKit::append(MenuPrimitive primitive, Site site, std::initializer_list<std::uint32_t> ints) {
  view::MenuCall call;
  call.primitive = primitive;
  call.site = site;
  call.index = context_.calls.next(primitive, site);
  call.intCount = static_cast<std::uint8_t>(ints.size());
  std::size_t i = 0;
  for (const std::uint32_t v : ints) call.ints[i++] = v;
  context_.frame.calls.push_back(call);
  return context_.frame.calls.back();
}

std::uint32_t MenuKit::colour(Site site, int id) {
  append(MenuPrimitive::ColourFetch, site, {asWord(id)});
  const std::uint32_t* word = colourWord(id);
  return word != nullptr ? *word : 0u;
}

void MenuKit::colourSave(Site site, int slot, int id) {
  append(MenuPrimitive::ColourSave, site, {asWord(slot), asWord(id)});
  const std::uint32_t* word = colourWord(id);
  if (inSlots(slot)) state_.kit.slots[static_cast<std::size_t>(slot)] = word != nullptr ? *word : 0u;
}

void MenuKit::colourRestore(Site site, int slot, int id) {
  append(MenuPrimitive::ColourRestore, site, {asWord(slot), asWord(id)});
  if (std::uint32_t* word = colourWord(id); word != nullptr && inSlots(slot)) *word = state_.kit.slots[static_cast<std::size_t>(slot)];
}

void MenuKit::colourFade(Site site, int id, int step) {
  view::MenuCall& call = append(MenuPrimitive::ColourFade, site, {asWord(id), asWord(step)});
  std::uint32_t* word = colourWord(id);
  if (word == nullptr) return;
  *word = view::menu_colour::fadeWord(*word, step);
  if (view::menu_colour::isPastTable(asWord(id))) view::menu_colour::carryWord(call, *word);   // the builder's table does not hold it: the word goes with the call, a zero step too
}

float MenuKit::gauge(Site site, int value, int maximum, int scale) {
  append(MenuPrimitive::Gauge, site, {asWord(value), asWord(maximum), asWord(scale)});
  const std::array<std::int32_t, 20>& steps = context_.tables.gauge;
  if (value < 0) return 0.0f;
  int atEnd = steps[19];
  if (value < maximum) {
    const float position = (static_cast<float>(value) * 19.0f) / static_cast<float>(maximum);
    const int whole = static_cast<int>(position);
    const int hundredths = static_cast<int>(position * 100.0f) - whole * 100;
    if (hundredths != 0) {
      const std::int32_t mixed = steps[static_cast<std::size_t>(whole)] * (100 - hundredths) + steps[static_cast<std::size_t>(whole) + 1] * hundredths;
      return static_cast<float>(mixed * scale) / context_.tables.gaugeDivisor;
    }
    atEnd = steps[static_cast<std::size_t>(whole)];
  }
  return static_cast<float>(scale * atEnd) / 200.0f;
}

float MenuKit::gaugeEased(Site site, int value, int a, int b, int c, int scale) {
  append(MenuPrimitive::GaugeEased, site, {asWord(value), asWord(a), asWord(b), asWord(c), asWord(scale)});
  if (value < 0 || c <= value) return 0.0f;
  int position = value;
  int span = a;
  if (a <= value) {
    if (value < b) return static_cast<float>(scale);
    span = c - b;
    position = c - value;
  }
  return gauge(kGaugeFromEased, position, span, scale);
}

void MenuKit::text(Site site, int font, int x, int y, std::uint32_t textRef, std::uint32_t colour) {
  append(MenuPrimitive::Text, site, {asWord(font), asWord(x), asWord(y), textRef, colour});
}

void MenuKit::textShadow(Site site, int font, int x, int y, std::uint32_t textRef, std::uint32_t shadowColour, std::uint32_t colour) {
  append(MenuPrimitive::TextShadow, site, {asWord(font), asWord(x), asWord(y), textRef, shadowColour, colour});
  append(MenuPrimitive::Text, kTextFromShadow, {asWord(font), asWord(x), asWord(y), textRef, shadowColour});
  append(MenuPrimitive::Text, site, {asWord(font), asWord(x + 2), asWord(y + 2), textRef, colour});   // a tail call: it keeps the shadow's own return address
}

int MenuKit::textWidth(Site site, int font, std::uint32_t textRef) {
  append(MenuPrimitive::TextWidth, site, {asWord(font), textRef});
  return context_.tables.metrics ? context_.tables.metrics->width(asWord(font), textRef) : 0;
}

void MenuKit::sprite(Site site, int id, int x, int y, std::uint32_t depth, int flag, std::uint32_t colour) {
  append(MenuPrimitive::Sprite, site, {asWord(id), asWord(x), asWord(y), depth, asWord(flag), colour});
}

void MenuKit::spriteWidth(Site site, int id, int x, int y, int width, std::uint32_t colour) {
  append(MenuPrimitive::SpriteWidth, site, {asWord(id), asWord(x), asWord(y), asWord(width), colour});
  sprite(kSpriteFromWidth, id, x, y, 0xFFFFFF, 1, colour);
}

void MenuKit::picture() {
  hintStrip();
  sprite(kPictureSprite, kPictureSpriteId, 0, 0, 0xFFFFFF, 1, kPictureTint);
  // K8 R7: the send that closes the sprite's batch, `0x21F980(..., 0x1E30674)` (the common file's section 10, the information box), recorded where the strip records its switches (a race-side handler: row 1). Not logged by
  // the oracle; the layer builder reads it (kit/ext/race_helpers.h `send`, r7.md 1).
  if (raceSide()) append(MenuPrimitive::DirectPacket, kPictureSend, {kSend, kSendSection10});
}

bool MenuKit::raceSide() const {
  constexpr std::uint32_t kMenusHandler = 0x50001;
  const std::uint32_t handler = state_.outside[outside_word::kFlowHandler];
  return handler != kMenusHandler && handler != 0;
}

void MenuKit::fill(Site site, std::uint32_t rectAddress, int x, int y, int width, int height, std::uint32_t colour, std::uint32_t tint, int flag) {
  view::MenuCall& call = append(MenuPrimitive::Fill, site, {rectAddress, colour, tint, asWord(flag)});
  call.extra = {asWord(x), asWord(y), asWord(width), asWord(height)};
}

int MenuKit::fadeInStep(Site site) {
  append(MenuPrimitive::FadeInStep, site, {});
  state_.kit.fadeIn -= 4;
  drawState(kDrawStateFromFadeIn[0], {1, 6, 0x40, 1, 0, 0, 1, 2});
  fill(kFillFromFadeIn, kFullScreenRect, 0, 0, kScreenWidth, kScreenHeight, asWord(state_.kit.fadeIn << 24), 0xFFFFFF, 1);
  drawState(kDrawStateFromFadeIn[1], {0, 0, 0, 0, 0, 0, 0, 0});
  if (state_.kit.fadeIn == 0) {
    state_.kit.fadeIn = 0x80;
    return 1;
  }
  return state_.kit.fadeIn == 0x7C ? 2 : 0;
}

bool MenuKit::fadeOutStep(Site site) {
  append(MenuPrimitive::FadeOutStep, site, {});
  state_.kit.fadeOut += 4;
  drawState(kDrawStateFromFadeOut[0], {1, 6, 0x40, 1, 0, 0, 1, 2});
  fill(kFillFromFadeOut, kFullScreenRect, 0, 0, kScreenWidth, kScreenHeight, asWord(state_.kit.fadeOut << 24), 0xFFFFFF, 1);
  drawState(kDrawStateFromFadeOut[1], {0, 0, 0, 0, 0, 0, 0, 0});
  const bool done = state_.kit.fadeOut == 0x80;
  if (done) state_.kit.fadeOut = 0;
  return done;
}

void MenuKit::drawState(Site site, std::initializer_list<std::uint32_t> values) { append(MenuPrimitive::DrawState, site, values); }

void MenuKit::linePacket(Site site, int x0, int y0, int x1, int y1, std::uint32_t colour0, std::uint32_t colour1, std::uint32_t tint) {
  append(MenuPrimitive::LinePacket, site, {asWord(x0), asWord(y0), asWord(x1), asWord(y1), colour0, colour1, tint});
}

void MenuKit::directPacket(Site site, std::uint32_t kind, std::array<std::uint32_t, view::kMenuCallExtra> values) {
  append(MenuPrimitive::DirectPacket, site, {kind}).extra = values;
}

void MenuKit::dotLattice(Site site) { append(MenuPrimitive::DotLattice, site, {}); }

void MenuKit::sceneRequest(std::uint16_t kind, Site site) {
  view::MenuSceneRequest request;
  request.kind = kind;
  request.site = site;
  request.index = static_cast<std::uint16_t>(context_.frame.scenes.size());
  request.callsBefore = static_cast<std::uint32_t>(context_.frame.calls.size());   // its place among the calls (the layer's fill order)
  context_.frame.scenes.push_back(request);
}

bool MenuKit::listNav(Site site, int count, int axis, int pad, int sound) {
  append(MenuPrimitive::ListNav, site, {asWord(count), asWord(axis), asWord(pad), asWord(sound)});
  const bool horizontal = (axis & 1) != 0;
  const bool stopAtEnds = (axis & 2) != 0;
  std::uint32_t& selV = state_.block[word::kSelV];
  std::uint32_t& selVPrev = state_.block[word::kSelVPrev];
  std::uint32_t& selH = state_.block[word::kSelH];
  std::uint32_t& selHPrev = state_.block[word::kSelHPrev];
  if (count < 2) {
    if (!horizontal) selVPrev = selV = 0;
    else selHPrev = selH = 0;
    return false;
  }
  const std::uint16_t repeat = pads_.pad[static_cast<std::size_t>(pad)].repeat;
  std::uint32_t& selection = horizontal ? selH : selV;
  std::uint32_t& previous = horizontal ? selHPrev : selVPrev;
  const std::uint16_t forwardBit = horizontal ? kPadRight : kPadDown;
  const std::uint16_t backBit = horizontal ? kPadLeft : kPadUp;
  if (static_cast<int>(selection) > count) selection = 0;
  if (static_cast<int>(previous) > count) previous = 0;
  std::int32_t next;
  if ((repeat & forwardBit) != 0) {
    previous = selection;
    next = static_cast<std::int32_t>(selection) + 1;
    if (static_cast<int>(selection) == count - 1) {
      if (stopAtEnds) return false;
      next = 0;
    }
  } else if ((repeat & backBit) != 0) {
    previous = selection;
    if (selection == 0) {
      if (stopAtEnds) return false;
      next = count - 1;
    } else {
      next = static_cast<std::int32_t>(selection) - 1;
    }
  } else {
    return false;
  }
  selection = static_cast<std::uint32_t>(next);
  if (sound != -1) context_.services.sound(kCueFromNav, SoundFn::Cue, std::initializer_list<std::int32_t>{sound, 0xFFFF, 3});
  return true;
}

std::uint16_t MenuKit::listConfirm(Site site, int pad) {
  append(MenuPrimitive::ListConfirm, site, {asWord(pad)});
  const std::uint16_t decision = pads_.pad[static_cast<std::size_t>(pad)].decision;
  if (decision != 0) context_.services.sound(kCueFromConfirm, SoundFn::Cue, std::initializer_list<std::int32_t>{2, 0xFFFF, 3});
  return decision;
}

std::uint16_t MenuKit::listCancel(Site site, int pad) {
  append(MenuPrimitive::ListCancel, site, {asWord(pad)});
  const std::uint16_t cancel = pads_.pad[static_cast<std::size_t>(pad)].cancel;
  if (cancel != 0) context_.services.sound(kCueFromCancel, SoundFn::Cue, std::initializer_list<std::int32_t>{1, 0xFFFF, 3});
  return cancel;
}

void MenuKit::enterScreen(Site site, int screen, int group, int reset) {
  append(MenuPrimitive::EnterScreen, site, {asWord(screen), asWord(group), asWord(reset)});
  state_.block[word::kScreen] = asWord(screen);
  if (group != -1) state_.block[word::kGroup] = asWord(group);
  if (reset == 1) {
    for (const std::size_t index : {word::kState, word::kFlag, word::kCounter, word::kTimer20, word::kTimer24, word::kSelH, word::kSelV, word::kSubMode, word::kWord4C, word::kWord48})
      state_.block[index] = 0;
  }
}

std::int32_t MenuKit::sound(Site site, SoundFn fn, std::initializer_list<std::int32_t> args) {
  return context_.services.sound(site, fn, std::span<const std::int32_t>(args.begin(), args.size()));
}

std::int32_t MenuKit::loader(Site site, LoaderFn fn, std::initializer_list<std::int32_t> args) {
  return context_.services.loader(site, fn, std::span<const std::int32_t>(args.begin(), args.size()));
}

}  // namespace kamata::ui::menu

#include "host/menu_tables.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "assets/image_string.h"
#include "assets/inline_label.h"

namespace kamata::host {

namespace {

constexpr std::uint32_t kInlineBit = 0xC0000000u, kPoolBit = 0x40000000u, kStackBit = 0x80000000u;
constexpr std::uint32_t kStackFirst = 0x01F00000, kStackLast = 0x02000000;   // the guest stack (the same range as assets/menu/menu_text.cpp)

std::string hex(std::uint32_t value) {
  char buffer[16];
  std::snprintf(buffer, sizeof buffer, "%X", value);
  return buffer;
}

}  // namespace

std::uint8_t ImageExeReader::byte(std::uint32_t address) const {
  assets::ImageReader reader(image_);
  const std::uint8_t value = reader.u8(address);
  if (!reader.status().ok()) missed(address);
  return value;
}
std::uint16_t ImageExeReader::half(std::uint32_t address) const {
  assets::ImageReader reader(image_);
  const std::uint16_t value = reader.u16(address);
  if (!reader.status().ok()) missed(address);
  return value;
}
std::uint32_t ImageExeReader::word(std::uint32_t address) const {
  assets::ImageReader reader(image_);
  const std::uint32_t value = reader.u32(address);
  if (!reader.status().ok()) missed(address);
  return value;
}
float ImageExeReader::real(std::uint32_t address) const {
  assets::ImageReader reader(image_);
  const float value = reader.f32(address);
  if (!reader.status().ok()) missed(address);
  return value;
}

core::Outcome<std::unique_ptr<MenuTables>> MenuTables::make(const assets::ExecutableImage& image, const assets::ReleaseInfo& release) {
  using Result = core::Outcome<std::unique_ptr<MenuTables>>;
  auto read = assets::readMenuTables(image, release);   // the release row's addresses, read by the production reader (K8 R2); the host copies the values into the kit's own types
  if (!read.ok()) return Result::failure(read.error);
  std::unique_ptr<MenuTables> tables(new MenuTables(image, std::move(read.value)));
  const assets::MenuTableData& t = tables->data_;
  ui::menu::KitTables& kit = tables->kit_;
  kit.gauge = t.gauge;
  kit.gaugeDivisor = t.gaugeDivisor;
  kit.hintSprites = t.hintSprites;
  kit.profileAdvance = t.profileAdvance;
  kit.profileScale = t.profileScale;
  ui::menu::kit::ext::exe::ExeTables& exe = tables->exe_;
  exe.image = &tables->access_;
  exe.keyboard = t.keyboard;
  exe.defaultTeamName = t.defaultTeamName;
  exe.defaultDriverName = t.defaultDriverName;
  exe.teamPresets = t.teamPresets;
  exe.carRows = t.carRows;
  exe.statusSpinner = t.statusSpinner;
  kit.exe = &exe;   // `recordDefaults` is set by the menu setup (`useRecordDefaults`: the ported initialiser, K8 C3)
  kit.metrics = tables.get();
  return Result::success(std::move(tables));
}

std::string MenuTables::exeString(std::uint32_t address) const {
  assets::ImageReader reader(image_);
  const auto text = assets::readImageString(reader, address);
  if (!text.ok()) {
    if (misses_++ == 0) firstMiss_ = "the string at 0x" + hex(address);
    return {};
  }
  return text.value;
}

std::string MenuTables::textOf(std::uint32_t word, const std::vector<char>& pool) const {
  if ((word & kInlineBit) == kInlineBit) {
    const auto label = assets::readInlineLabel(image_, word & 0x3FFFFFu, (word >> 22) & 0xFFu);
    if (!label.ok() && misses_++ == 0) firstMiss_ = "the inline label " + std::to_string((word >> 22) & 0xFFu) + " of the function 0x" + hex(word & 0x3FFFFFu);
    return label.ok() ? label.value : std::string{};
  }
  if ((word & kInlineBit) == kPoolBit) return evaluate(word & 0x3FFFFFFFu, pool);
  const std::uint32_t address = word & 0x3FFFFFFFu;   // an address of the executable, or a stack copy (bit 31: the copy of an executable text whose address the low bits keep, as `assets::menuExeTextLookup` reads it)
  if (address >= kStackFirst && address < kStackLast) return {};   // a copy a trace shows only by its bytes: no text to find
  // K8 R7 (D1551): a stack copy at a known slot (`stackSlotText`: bits 22 to 29 the slot plus one, nonzero), the executable's text it copies. After the stack range on purpose: a plain copy of a stack address
  // (0x1F00000 up) has bits 22 to 29 of 7 or 8 and must stay a stack copy; a slot word of offset 6 or 7 over a text at 0x300000 or above would read as one (D1838; the results' offsets are 0, 10, 20, 30).
  if ((word & kInlineBit) == kStackBit && ((word >> 22) & 0xFFu) != 0) return exeString(word & 0x3FFFFFu);
  return exeString(address);
}

std::int32_t MenuTables::width(std::uint32_t font, std::uint32_t textRef) const {
  static const std::vector<char> kNoPool;
  const std::string text = textOf(textRef, pool_ != nullptr ? *pool_ : kNoPool);
  const std::uint32_t row = font % assets::kMenuTextFonts;
  std::int32_t total = 0;
  bool narrow = false;
  for (const char ch : text) {
    const std::uint8_t c = static_cast<std::uint8_t>(ch);
    if (c == 7) {
      narrow = !narrow;
    } else if (narrow) {
      total += -4 + data_.textNarrow[row];
    } else {
      const std::size_t cell = std::size_t{row} * assets::kMenuTextCells + c;   // a byte past the font's 0x60 cells reads the next font's row, as the game's table does
      if (cell < assets::kMenuTextFonts * assets::kMenuTextCells) total += data_.textAdvance[cell / assets::kMenuTextCells][cell % assets::kMenuTextCells];
      else if (misses_++ == 0) firstMiss_ = "the text routine's width tables";
    }
  }
  return total;
}

// The pool record `kit::ext::u1b::bufferText` writes: 0x01, format address (u32), argument count, then a tag ('s' text word, 'd' integer) and a u32 each; the join record `joinText`: 0x02, a count, the parts' words.
std::string MenuTables::evaluate(std::uint32_t offset, const std::vector<char>& p) const {
  struct Depth {   // a record that refers back to itself ends here, not in the stack
    explicit Depth(int& d) : d_(d) { ++d_; }
    ~Depth() { --d_; }
    int& d_;
  } depth(depth_);
  if (depth_ > 8) return {};
  const auto u32 = [&](std::size_t at) {
    return static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at])) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 1])) << 8) | (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 2])) << 16) |
           (static_cast<std::uint32_t>(static_cast<std::uint8_t>(p[at + 3])) << 24);
  };
  const auto part = [&](std::uint32_t value) { return textOf(value, p); };   // any kind of tagged word: an address, an inline literal of a function's code, a stack copy, or another record of the pool
  if (offset + 2 <= p.size() && p[offset] == 2) {
    std::string joined;
    const std::size_t parts = static_cast<std::uint8_t>(p[offset + 1]);
    for (std::size_t i = 0; i < parts && offset + 2 + (i + 1) * 4 <= p.size(); ++i) joined += part(u32(offset + 2 + i * 4));
    return joined;
  }
  if (offset + 6 <= p.size() && p[offset] == 3) {   // a cut record (`cutText`, K8 K5): the first n characters of a text
    std::string cut = part(u32(offset + 2));
    cut.resize(std::min<std::size_t>(cut.size(), static_cast<std::uint8_t>(p[offset + 1])));
    return cut;
  }
  if (offset >= p.size()) return {};
  if (p[offset] != 1) {   // a plain string (runtimeText), up to the pool's end or its terminator
    std::size_t end = offset;
    while (end < p.size() && p[end] != '\0') ++end;
    return std::string(p.data() + offset, end - offset);
  }
  if (offset + 6 > p.size()) return {};
  const std::string format = exeString(u32(offset + 1));
  const std::size_t count = static_cast<std::uint8_t>(p[offset + 5]);
  std::size_t arg = 0;
  std::string out;
  for (std::size_t i = 0; i < format.size(); ++i) {
    if (format[i] != '%' || i + 1 >= format.size()) {
      out.push_back(format[i]);
      continue;
    }
    std::string spec = "%";
    while (++i < format.size() && (format[i] == '0' || format[i] == '.' || (format[i] >= '1' && format[i] <= '9'))) spec.push_back(format[i]);   // flags, width and a precision (K8 R7: `%3.3f`)
    const char conversion = i < format.size() ? format[i] : 's';
    if (conversion == '%') {   // K8 U5: a literal percent sign (the factory's RGB values, `%d%%`)
      out.push_back('%');
      continue;
    }
    if (arg >= count) break;
    const std::size_t at = offset + 6 + arg * 5;
    if (at + 5 > p.size() || (conversion == 's') != (p[at] == 's') || (conversion == 'f') != (p[at] == 'f')) return "<unevaluable format record>";   // tag and conversion must agree
    const std::uint32_t value = u32(at + 1);
    ++arg;
    if (conversion == 'f') {   // a float (`FormatArg::real`, tag 'f'): the game passes it to `sprintf` as a double
      float real;
      std::memcpy(&real, &value, sizeof real);
      char buffer[64];
      spec.push_back('f');
      std::snprintf(buffer, sizeof buffer, spec.c_str(), static_cast<double>(real));
      out += buffer;
    } else if (conversion == 's') {
      out += part(value);
    } else if (conversion == 'c') {
      out.push_back(static_cast<char>(value));
    } else {
      char buffer[32];
      spec.push_back('d');
      std::snprintf(buffer, sizeof buffer, spec.c_str(), static_cast<int>(value));
      out += buffer;
    }
  }
  return out;
}

view::MenuCallFrame MenuTables::resolved(const view::MenuCallFrame& frame) const {
  view::MenuCallFrame out = frame;
  constexpr std::size_t kTextArgument = 3;   // the string of `0x250458` and `0x250720`
  for (view::MenuCall& call : out.calls) {
    // The string of the text routines is argument 3; the 3D letters' string is argument 0.
    const std::size_t argument = call.primitive == view::MenuPrimitive::Letters3d ? 0 : kTextArgument;
    if (call.primitive != view::MenuPrimitive::Text && call.primitive != view::MenuPrimitive::TextShadow && call.primitive != view::MenuPrimitive::Letters3d) continue;
    if (call.intCount <= argument) continue;
    const std::uint32_t word = call.ints[argument];
    if ((word & kInlineBit) != kPoolBit || view::text_ref::isScratch(word)) continue;   // the scratch buffer's address looks like a pool word and is not one (view/menu_calls.h)
    const std::string text = evaluate(word & 0x3FFFFFFFu, frame.textPool);
    const std::uint32_t at = static_cast<std::uint32_t>(out.textPool.size());
    out.textPool.insert(out.textPool.end(), text.begin(), text.end());
    out.textPool.push_back('\0');
    call.ints[argument] = view::text_ref::runtime(at);
  }
  return out;
}

render::menu::MenuTextLookup MenuTables::lookup() const {
  return [this](std::uint32_t word) { return textOf(word, {}); };
}

}  // namespace kamata::host

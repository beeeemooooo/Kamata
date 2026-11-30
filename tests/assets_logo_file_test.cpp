// The logo file's reader (src/assets/logo_file.h) over made-up entries: a pack of a point table and a model (one part, four chains), the groups' edges, the end record, and every refusal. No byte of the
// game is in it; the real entry is read by `kamatatool logo-art` (tests/disc_tests.cmake).
#include <cstdint>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

#include "assets/logo_file.h"
#include "check.h"
#include "core/byte_io.h"

using namespace kamata;
using namespace kamata::assets;

int g_failures = 0;

namespace {

using Bytes = std::vector<std::uint8_t>;

// ---- the model's part (a state block that names the texture, one strip of four vertices), as tests/assets_geometry_test.cpp builds it
// The texture register of a 4-bit indexed 32 x 64 texture at block 0x123 with its palette at block 0x55.
constexpr std::uint64_t kTex0 = 0x123ull | 4ull << 14 | 20ull << 20 | 5ull << 26 | 6ull << 30 | 1ull << 34 | 0x55ull << 37;

Bytes part(std::uint64_t tex0 = kTex0) {
  core::ByteWriter w;
  const unsigned vertices = 4, stride = 0x10, blockBytes = (16 + vertices * stride + 15) & ~15u, quadwords = (32 + blockBytes) / 16;
  w.u64(1 | 1ull << 60);                                              // one register write follows: the texture
  w.u64(0xE | static_cast<std::uint64_t>(quadwords) << 48);           // address-and-data, and the chunk's size
  w.u64(tex0), w.u64(0x06);
  w.u64(vertices | 0x8000ull | 1ull << 46 | 0x7Cull << 47);
  w.u64(4ull << 56);
  for (unsigned v = 0; v < vertices; ++v) {
    w.u16(static_cast<std::uint16_t>(v * 16)), w.u16(32), w.u16(0);        // position
    w.u16(0), w.u16(4096), w.u16(0);           // normal
    w.u16(static_cast<std::uint16_t>(v * 1024)), w.u16(2048);              // texture coordinate
  }
  Bytes out = w.release();
  while (out.size() % 16) out.push_back(0);
  out.insert(out.end(), 16, 0);  // a chunk of size zero ends the part
  return out;
}

// ---- a chain: DMA blocks around GIF packets that send a rectangle of texels and then a 32-bit palette
struct Pair {
  std::uint32_t texelFormat = 20;  // the chip's mode: 19 (8 bits) or 20 (4 bits)
  std::uint32_t texelBlock = 0, texelWidth64 = 2;
  std::uint32_t x = 0, y = 0, width = 8, height = 8;
  std::uint32_t paletteBlock = 0, paletteWidth = 8, paletteHeight = 2;
};

void registers(core::ByteWriter& w, const std::vector<std::pair<std::uint32_t, std::uint64_t>>& writes) {
  w.u64(1 | static_cast<std::uint64_t>(writes.size() & 15) << 60), w.u64(0xEEEEEEEEEEEEEEEEull);
  for (const auto& [address, value] : writes) w.u64(value), w.u64(address);
}

// One image transfer: the four registers, then the data as an IMAGE packet of `quadwords` quadwords, byte i of the data being i.
void transfer(core::ByteWriter& w, std::uint32_t format, std::uint32_t block, std::uint32_t width64, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::uint32_t quadwords) {
  registers(w, {{0x50, static_cast<std::uint64_t>(block) << 32 | static_cast<std::uint64_t>(width64) << 48 | static_cast<std::uint64_t>(format) << 56},
                {0x51, static_cast<std::uint64_t>(x) << 32 | static_cast<std::uint64_t>(y) << 48},
                {0x52, width | static_cast<std::uint64_t>(height) << 32},
                {0x53, 0}});
  w.u64(quadwords | 2ull << 58), w.u64(0);
  for (std::uint32_t i = 0; i < quadwords * 16; ++i) w.u8(static_cast<std::uint8_t>(i));
}

// The DMA blocks around GIF packets: one block that sends them straight to the chip, then the closing tag.
Bytes wrap(const Bytes& data, std::uint32_t vifCode = 0x51) {
  core::ByteWriter w;
  w.u32(static_cast<std::uint32_t>(data.size() / 16) | 1u << 28), w.u32(0), w.u32(0), w.u32(vifCode << 24 | static_cast<std::uint32_t>(data.size() / 16));
  w.raw(data);
  w.u32(6u << 28), w.u32(0), w.u32(0), w.u32(0);  // the closing tag
  return w.release();
}

Bytes chain(const std::vector<Pair>& pairs, std::uint32_t vifCode = 0x51) {
  core::ByteWriter packets;
  for (const Pair& p : pairs) {
    const std::uint32_t bits = p.texelFormat == 19 ? 8 : 4;
    transfer(packets, p.texelFormat, p.texelBlock, p.texelWidth64, p.x, p.y, p.width, p.height, (p.width * p.height * bits / 8 + 15) / 16);
    transfer(packets, 0, p.paletteBlock, 1, 0, 0, p.paletteWidth, p.paletteHeight, p.paletteWidth * p.paletteHeight / 4);
  }
  registers(packets, {{0x3F, 1}});
  return wrap(packets.release(), vifCode);
}

// The four chains of a good model: the strip's own picture (the 8 x 8 patch of the texture the part names), a 16 x 16 and a 32 x 32 picture of 8 bits, and two pieces of an atlas.
std::vector<Bytes> goodChains() {
  return {chain({{.texelFormat = 20, .texelBlock = 0x123, .texelWidth64 = 2, .width = 8, .height = 8, .paletteBlock = 0x55}}),
          chain({{.texelFormat = 19, .texelBlock = 0x200, .texelWidth64 = 2, .width = 16, .height = 16, .paletteBlock = 0x300, .paletteWidth = 16, .paletteHeight = 16}}),
          chain({{.texelFormat = 19, .texelBlock = 0x400, .texelWidth64 = 2, .width = 32, .height = 32, .paletteBlock = 0x500, .paletteWidth = 16, .paletteHeight = 16}}),
          chain({{.texelFormat = 20, .texelBlock = 0x600, .texelWidth64 = 2, .x = 0, .width = 16, .height = 8, .paletteBlock = 0x700},
                 {.texelFormat = 20, .texelBlock = 0x600, .texelWidth64 = 2, .x = 16, .width = 16, .height = 8, .paletteBlock = 0x701}})};
}

// ---- the sections
struct Dot {
  std::uint8_t red = 1, green = 0, blue = 0, alpha = 0;
  std::int32_t x = 0, y = 0;
};

Bytes points(const std::vector<Dot>& dots, std::uint32_t count, bool endRecord = true) {
  core::ByteWriter w;
  w.u32(count);
  for (const Dot& d : dots) w.u8(d.red), w.u8(d.green), w.u8(d.blue), w.u8(d.alpha), w.u32(static_cast<std::uint32_t>(d.x)), w.u32(static_cast<std::uint32_t>(d.y));
  if (endRecord) w.u64(0), w.u32(0);
  return w.release();
}

Bytes model(const Bytes& partBytes, const std::vector<Bytes>& chains, std::uint32_t sizeAdjust = 0, std::uint32_t sections = 5) {
  // The part set: a count, one (source, word) record, the part at 16.
  core::ByteWriter set;
  set.u32(1), set.u32(16), set.u32(0x80000000u), set.u32(0);
  set.raw(partBytes);
  std::vector<Bytes> body{set.release()};
  for (const Bytes& c : chains) body.push_back(c);
  std::uint32_t at = 4 * 7;
  std::vector<std::uint32_t> offsets;
  for (const Bytes& b : body) offsets.push_back(at), at += static_cast<std::uint32_t>(b.size());
  core::ByteWriter w;
  w.u32(sections);
  for (std::uint32_t o : offsets) w.u32(o);
  w.u32(at + sizeAdjust);
  for (const Bytes& b : body) w.raw(b);
  return w.release();
}

Bytes pack(const Bytes& a, const Bytes& b, std::uint32_t count = 2) {
  core::ByteWriter w;
  w.u32(count), w.u32(12), w.u32(12 + static_cast<std::uint32_t>(a.size()));
  w.raw(a), w.raw(b);
  return w.release();
}

constexpr std::int32_t kOffsetX = 0x6C00, kOffsetY = 0x7900;

std::vector<Dot> someDots() {
  return {{.red = 14, .x = kOffsetX + 0x100, .y = kOffsetY + 0x30}, {.red = 216, .x = kOffsetX + 0x101, .y = kOffsetY + 0x30}, {.red = 1, .x = kOffsetX + 0x2000, .y = kOffsetY - 0x10}};
}

Bytes goodEntry() { return pack(points(someDots(), 4), model(part(), goodChains())); }

void testGood() {
  const auto file = parseLogoFile(goodEntry());
  CHECK(file.ok());
  if (!file.ok()) return std::printf("  %s\n", file.error.c_str()), void();
  const LogoFile& f = file.value;
  CHECK(f.points.size() == 3);
  // The file's chip coordinates lose the screen's offset; the end record is not a point.
  CHECK(f.points[0].intensity == 14 && f.points[0].x == 0x100 && f.points[0].y == 0x30 && f.points[0].group == 0);
  CHECK(f.points[1].intensity == 216 && f.points[1].x == 0x101);
  CHECK(f.points[2].y == -0x10 && f.points[2].group == 5);
  CHECK(f.parts.size() == 1 && f.parts[0].mesh.vertices.size() == 4);
  CHECK(f.images.size() == 5);
  CHECK(f.images[0].chain == 0 && f.images[0].texture.width == 8 && f.images[0].texture.height == 8 && f.images[0].texture.indexed);
  // The texels are the transfer's bytes read as 4-bit indices, first pixel in the low half: pixel p of the first rows is byte p / 2.
  CHECK(f.images[0].texture.indices[0] == 0 && f.images[0].texture.indices[1] == 0 && f.images[0].texture.indices[2] == 1 && f.images[0].texture.indices[8] == 4 && f.images[0].texture.indices[9] == 0);
  CHECK(f.images[1].chain == 1 && f.images[1].texture.width == 16 && f.images[1].texture.indices[17] == 17);
  CHECK(f.images[2].chain == 2 && f.images[2].texture.height == 32);
  CHECK(f.images[3].chain == 3 && f.images[3].x == 0 && f.images[4].x == 16 && f.images[4].texture.width == 16 && f.images[4].texture.height == 8);
}

// The edges of the six groups, in the chip's coordinates: below 0x7B90, below 0x7E40, up to 0x81DF, up to 0x845F, up to 0x871F, above.
void testGroups() {
  const std::int32_t xs[] = {0x7B8F, 0x7B90, 0x7E3F, 0x7E40, 0x81DF, 0x81E0, 0x845F, 0x8460, 0x871F, 0x8720};
  const std::uint8_t groups[] = {0, 1, 1, 2, 2, 3, 3, 4, 4, 5};
  std::vector<Dot> dots;
  for (const std::int32_t x : xs) dots.push_back({.x = x, .y = kOffsetY});
  const auto file = parseLogoFile(pack(points(dots, 11), model(part(), goodChains())));
  CHECK(file.ok());
  if (!file.ok()) return;
  for (std::size_t i = 0; i < dots.size(); ++i) CHECK(file.value.points[i].group == groups[i]);
}

// The refusals that guard real hostile input: a bound past a section, a table that does not end, a place that would overflow, a section too short, a palette too small, a transfer the chip cannot make, a
// draw that names a picture the file does not send.
void testRefusals() {
  const auto refused = [](const Bytes& entry, const char* text) {
    const auto file = parseLogoFile(entry);
    const bool ok = !file.ok() && file.error.find(text) != std::string::npos;
    if (!ok) std::printf("  wanted \"%s\", got \"%s\"\n", text, file.ok() ? "success" : file.error.c_str());
    return ok;
  };
  const Bytes goodModel = model(part(), goodChains());
  CHECK(refused(pack(points(someDots(), 4), goodModel, 3), "not a pack of two sections"));
  CHECK(refused(pack(points(someDots(), 400), goodModel), "does not fit its section"));
  CHECK(refused(pack(points(someDots(), 3, false), goodModel), "no end record"));
  CHECK(refused(pack(points({{.red = 1, .x = std::numeric_limits<std::int32_t>::min()}}, 2), goodModel), "outside the chip's coordinates"));
  {
    Bytes bad = model(part(), goodChains());
    bad[4] = 0xFF, bad[5] = 0xFF, bad[6] = 0xFF, bad[7] = 0x7F;  // the first offset runs past the section
    CHECK(refused(pack(points(someDots(), 4), bad), "falls or runs past"));
  }
  CHECK(refused(pack(points(someDots(), 4), Bytes(12, 0)), "does not start with a count of 5"));
  CHECK(refused(pack(points(someDots(), 4), model(part(kTex0 + 1), goodChains())), "first chain does not send"));
  const auto withChain0 = [&](const Bytes& packets) {
    std::vector<Bytes> chains = goodChains();
    chains[0] = wrap(packets);
    return pack(points(someDots(), 4), model(part(), chains));
  };
  {
    core::ByteWriter small;  // a palette of 4 words for texels that take 16
    transfer(small, 20, 0x123, 2, 0, 0, 8, 8, 2);
    transfer(small, 0, 0x55, 1, 0, 0, 4, 1, 1);
    CHECK(refused(withChain0(small.release()), "palette of 4 words"));
  }
  {
    core::ByteWriter other, empty;  // a transfer from the chip to the host, and an empty rectangle
    registers(other, {{0x50, 0x123ull << 32 | 2ull << 48 | 20ull << 56}, {0x51, 0}, {0x52, 8ull | 8ull << 32}, {0x53, 1}});
    CHECK(refused(withChain0(other.release()), "chain 0"));
    registers(empty, {{0x50, 0x123ull << 32 | 2ull << 48 | 20ull << 56}, {0x51, 0}, {0x52, 0}, {0x53, 0}});
    CHECK(refused(withChain0(empty.release()), "chain 0"));
  }
  {
    // Two pairs in one chain are fine (the atlas's way).
    std::vector<Bytes> chains = goodChains();
    chains[2] = chain({{.texelFormat = 20, .texelBlock = 0x400, .width = 8, .height = 8, .paletteBlock = 0x500}, {.texelFormat = 20, .texelBlock = 0x420, .width = 8, .height = 8, .paletteBlock = 0x501}});
    const auto two = parseLogoFile(pack(points(someDots(), 4), model(part(), chains)));
    CHECK(two.ok() && two.value.images.size() == 6);
  }
}

}  // namespace

int main() {
  testGood();
  testGroups();
  testRefusals();
  if (g_failures == 0) std::printf("assets_logo_file_unit: all checks passed\n");
  return g_failures == 0 ? 0 : 1;
}

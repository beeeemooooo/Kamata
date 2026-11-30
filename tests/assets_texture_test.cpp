// The texture path of the assets layer over made-up data (docs/formats/GS_IMAGE_MEMORY.md): SHA-256, the place of every pixel, the
// image memory, the GIF stream walker, the host transfer, the flat sprite fill, the composition of a car's textures and the
// digest. No byte of the game is in it; the match against the game's own textures is the oracle test.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "assets/texture/car_cache.h"
#include "assets/texture/car_texture.h"
#include "assets/texture/car_texture_readback.h"
#include "assets/texture/chain_interpreter.h"
#include "assets/texture/gif_stream.h"
#include "assets/texture/gs_address.h"
#include "assets/texture/gs_image_memory.h"
#include "assets/texture/texture_digest.h"
#include "check.h"
#include "core/hash.h"
#include "core/sha256.h"

using namespace kamata;
using namespace kamata::assets;
using namespace kamata::assets::gs;

int g_failures = 0;

namespace {

std::string sha256Text(const std::string& text) {
  core::Sha256 sha;
  sha.update({reinterpret_cast<const std::uint8_t*>(text.data()), text.size()});
  return core::toHex(sha.finish());
}

void testSha256() {
  CHECK(sha256Text("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  CHECK(sha256Text("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  CHECK(sha256Text("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq") == "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
  // The same message in pieces that cross the block boundary gives the same digest.
  const std::string message(1000, 'a');
  core::Sha256 pieces;
  for (std::size_t at = 0; at < message.size();) {
    const std::size_t n = std::min<std::size_t>(37, message.size() - at);
    pieces.update({reinterpret_cast<const std::uint8_t*>(message.data()) + at, n});
    at += n;
  }
  CHECK(core::toHex(pieces.finish()) == sha256Text(message));
}

// Every pixel of one page of the mode lands on its own place inside that page, and the page's places are all used.
void checkPageIsPermutation(PixelFormat format, std::uint32_t pageWidth, std::uint32_t pageHeight, std::uint32_t unitsPerPage, std::uint32_t pageIndex) {
  const PixelBuffer buffer{0, 2, format};
  std::set<std::uint32_t> places;
  const std::uint32_t pagesAcross = format == PixelFormat::Ct32 ? 2 : 1;
  for (std::uint32_t y = 0; y < pageHeight; ++y) {
    for (std::uint32_t x = 0; x < pageWidth; ++x) {
      const std::uint32_t px = x + (pageIndex % pagesAcross) * pageWidth, py = y + (pageIndex / pagesAcross) * pageHeight;
      const std::uint32_t place = pixelPlace(buffer, px, py);
      CHECK(place / unitsPerPage == pageIndex);
      places.insert(place);
    }
  }
  CHECK(places.size() == std::size_t{pageWidth} * pageHeight);
}

void testPlaces() {
  checkPageIsPermutation(PixelFormat::Ct32, 64, 32, 2048, 0);
  checkPageIsPermutation(PixelFormat::Ct32, 64, 32, 2048, 1);
  checkPageIsPermutation(PixelFormat::Ct32, 64, 32, 2048, 2);
  checkPageIsPermutation(PixelFormat::T8, 128, 64, 8192, 0);
  checkPageIsPermutation(PixelFormat::T8, 128, 64, 8192, 1);
  checkPageIsPermutation(PixelFormat::T4, 128, 128, 16384, 0);
  checkPageIsPermutation(PixelFormat::T4, 128, 128, 16384, 1);

  // The first row of a 32-bit block: pairs of pixels, then jumps of four words (the layout of the chip's manual).
  const PixelBuffer ct32{0, 1, PixelFormat::Ct32};
  const std::uint32_t row0[8] = {0, 1, 4, 5, 8, 9, 12, 13};
  for (std::uint32_t x = 0; x < 8; ++x) CHECK(pixelPlace(ct32, x, 0) == row0[x]);
  CHECK(pixelPlace(ct32, 0, 1) == 2);
  CHECK(pixelPlace(ct32, 0, 2) == 16);
  CHECK(pixelPlace(ct32, 8, 0) == 64);      // the next block to the right is block 1
  CHECK(pixelPlace(ct32, 0, 8) == 128);     // the next block down is block 2
  CHECK(pixelPlace(ct32, 16, 0) == 256);    // two blocks right is block 4
  CHECK(pixelPlace(ct32, 0, 16) == 512);    // two blocks down is block 8
  CHECK(pixelPlace(ct32, 32, 0) == 1024);   // four blocks right is block 16
  CHECK(pixelPlace(PixelBuffer{0, 2, PixelFormat::Ct32}, 64, 0) == 2048);  // the next page
  CHECK(pixelPlace(PixelBuffer{0, 2, PixelFormat::Ct32}, 0, 32) == 4096);  // a row of two pages down
  CHECK(pixelPlace(PixelBuffer{3, 1, PixelFormat::Ct32}, 0, 0) == 3 * 64);  // the base pointer is in blocks of 64 words

  const PixelBuffer t8{0, 2, PixelFormat::T8};
  const std::uint32_t t8row0[16] = {0, 4, 16, 20, 32, 36, 48, 52, 2, 6, 18, 22, 34, 38, 50, 54};
  for (std::uint32_t x = 0; x < 16; ++x) CHECK(pixelPlace(t8, x, 0) == t8row0[x]);
  CHECK(pixelPlace(t8, 0, 1) == 8);
  CHECK(pixelPlace(t8, 0, 2) == 33);  // the second pair of rows takes the other byte lanes, with the halves of the row swapped
  CHECK(pixelPlace(t8, 4, 2) == 1);
  CHECK(pixelPlace(t8, 0, 4) == 96);  // the next column of the block starts with the halves swapped in its first pair of rows
  CHECK(pixelPlace(t8, 0, 6) == 65);
  CHECK(pixelPlace(t8, 128, 0) == 8192);

  const PixelBuffer t4{0, 2, PixelFormat::T4};
  const std::uint32_t t4row0[8] = {0, 8, 32, 40, 64, 72, 96, 104};
  for (std::uint32_t x = 0; x < 8; ++x) CHECK(pixelPlace(t4, x, 0) == t4row0[x]);
  CHECK(pixelPlace(t4, 8, 0) == 2);
  CHECK(pixelPlace(t4, 0, 1) == 16);
  CHECK(pixelPlace(t4, 0, 2) == 65);
  CHECK(pixelPlace(t4, 128, 0) == 16384);

  CHECK(!formatFromCode(1));
  CHECK(formatFromCode(19) == PixelFormat::T8);
}

void testMemory() {
  ImageMemory memory;
  const PixelBuffer ct32{0x10, 2, PixelFormat::Ct32};
  memory.write(ct32, 5, 9, 0xAABBCCDD);
  CHECK(memory.read(ct32, 5, 9) == 0xAABBCCDDu);
  CHECK(memory.read(ct32, 6, 9) == 0);
  const PixelBuffer t4{0x40, 2, PixelFormat::T4};
  memory.write(t4, 0, 0, 0xA);
  memory.write(t4, 1, 0, 0x5);  // the neighbour in the same byte? (place 0 and 8: no) and one that shares a byte below
  CHECK(memory.read(t4, 0, 0) == 0xA);
  CHECK(memory.read(t4, 1, 0) == 0x5);
  const PixelBuffer t8{0x80, 2, PixelFormat::T8};
  memory.write(t8, 3, 3, 0x1FF);  // only the low byte is kept
  CHECK(memory.read(t8, 3, 3) == 0xFF);
  // A word written as Ct32 reads back as four T8 pixels of the same bytes: the 8-bit mode's four lanes of one word.
  const PixelBuffer word{0x100, 1, PixelFormat::Ct32};
  memory.write(word, 0, 0, 0x04030201);
  const std::uint32_t place = pixelPlace(word, 0, 0);
  CHECK(memory.bytes()[std::size_t{place} * 4] == 1 && memory.bytes()[std::size_t{place} * 4 + 3] == 4);
}

// A stream of packets, built the way the game builds them.
class StreamBuilder {
 public:
  StreamBuilder& tag(std::uint64_t loops, std::uint64_t format, std::uint64_t registers, std::uint64_t descriptors, bool eop = false, bool pre = false, std::uint64_t prim = 0) {
    put64(loops | (eop ? 1u << 15 : 0) | (pre ? std::uint64_t{1} << 46 : 0) | (prim << 47) | (format << 58) | ((registers & 15) << 60));
    put64(descriptors);
    return *this;
  }
  StreamBuilder& packed(std::uint64_t address, std::uint64_t value) {
    put64(value);
    put64(address);
    return *this;
  }
  StreamBuilder& word(std::uint64_t value) { return put64(value); }
  StreamBuilder& pad() { return put64(0); }
  StreamBuilder& bytes(const std::vector<std::uint8_t>& data) {
    bytes_.insert(bytes_.end(), data.begin(), data.end());
    return *this;
  }
  // Setting up a host-to-local transfer with the four registers, as a PACKED packet of address-and-data.
  StreamBuilder& transfer(std::uint32_t base, std::uint32_t widthIn64, std::uint32_t format, std::uint32_t x, std::uint32_t y, std::uint32_t w, std::uint32_t h) {
    tag(4, 0, 1, 0xE);
    packed(0x50, std::uint64_t{base} << 32 | std::uint64_t{widthIn64} << 48 | std::uint64_t{format} << 56);
    packed(0x51, std::uint64_t{x} << 32 | std::uint64_t{y} << 48);
    packed(0x52, std::uint64_t{w} | std::uint64_t{h} << 32);
    packed(0x53, 0);
    return *this;
  }
  const std::vector<std::uint8_t>& data() const { return bytes_; }

 private:
  StreamBuilder& put64(std::uint64_t v) {
    for (int i = 0; i < 8; ++i) bytes_.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
    return *this;
  }
  std::vector<std::uint8_t> bytes_;
};

struct Recorder final : GifSink {
  std::vector<std::pair<std::uint32_t, std::uint64_t>> writes;
  std::vector<std::size_t> imageSizes;
  core::Status writeRegister(std::uint32_t address, std::uint64_t value) override {
    writes.emplace_back(address, value);
    return core::done();
  }
  core::Status imageData(std::span<const std::uint8_t> bytes) override {
    imageSizes.push_back(bytes.size());
    return core::done();
  }
};

void testGifStream() {
  {
    // PACKED address-and-data, REGLIST (RGBAQ, XYZ2, XYZ2: nine values, padded to ten), a PRIM carried by the tag, an image of 2 quadwords.
    StreamBuilder s;
    s.tag(2, 0, 1, 0xE, false, true, 6).packed(0x50, 11).packed(0x52, 22);
    s.tag(3, 1, 3, 0x551).word(1).word(2).word(3).word(4).word(5).word(6).word(7).word(8).word(9).pad();
    s.tag(2, 2, 0, 0).bytes(std::vector<std::uint8_t>(32, 7));
    Recorder r;
    const core::Status status = walkGifStream(s.data(), r);
    CHECK(status.ok());
    CHECK(r.writes.size() == 1 + 2 + 9);
    CHECK(r.writes[0] == std::make_pair(std::uint32_t{0}, std::uint64_t{6}));  // the tag's PRIM
    CHECK(r.writes[1] == std::make_pair(std::uint32_t{0x50}, std::uint64_t{11}));
    CHECK(r.writes[3] == std::make_pair(std::uint32_t{1}, std::uint64_t{1}));  // the list's descriptors are register addresses
    CHECK(r.writes[4] == std::make_pair(std::uint32_t{5}, std::uint64_t{2}));
    CHECK(r.writes[11] == std::make_pair(std::uint32_t{5}, std::uint64_t{9}));
    CHECK(r.imageSizes == std::vector<std::size_t>{32});
  }
  {
    StreamBuilder cut;
    cut.tag(2, 0, 1, 0xE).packed(0x50, 1);  // announces two writes, holds one
    Recorder r;
    const core::Status status = walkGifStream(cut.data(), r);
    CHECK(!status.ok() && status.error.find("cut short") != std::string::npos);
  }
  {
    StreamBuilder disabled;
    disabled.tag(1, 3, 1, 0xE);
    Recorder r;
    CHECK(!walkGifStream(disabled.data(), r).ok());
  }
  {
    StreamBuilder otherPacked;
    otherPacked.tag(1, 0, 1, 0x5).packed(0, 0);  // a PACKED XYZ2, which no chain sends
    Recorder r;
    CHECK(!walkGifStream(otherPacked.data(), r).ok());
  }
  {
    std::vector<std::uint8_t> stub(10, 0);
    Recorder r;
    CHECK(!walkGifStream(stub, r).ok());
  }
  {
    StreamBuilder twoPackets;  // a stream holds several packets: the EOP of the first does not end it
    twoPackets.tag(1, 0, 1, 0xE, true).packed(0x3F, 0).tag(1, 0, 1, 0xE, true).packed(0x3F, 0);
    Recorder r;
    CHECK(walkGifStream(twoPackets.data(), r).ok() && r.writes.size() == 2);
  }
}

std::vector<std::uint8_t> ramp(std::size_t count, std::uint8_t first = 1) {
  std::vector<std::uint8_t> data(count);
  for (std::size_t i = 0; i < count; ++i) data[i] = static_cast<std::uint8_t>(first + i);
  return data;
}

void testTransfer() {
  {
    // A 5 x 3 rectangle of 32-bit pixels at (2, 1): 15 pixels, 60 bytes, 4 quadwords with 4 bytes of padding.
    ImageMemory memory;
    ChainInterpreter interpreter(memory);
    StreamBuilder s;
    s.transfer(0x20, 1, 0, 2, 1, 5, 3).tag(4, 2, 0, 0).bytes(ramp(64));
    CHECK(interpreter.play(s.data()).ok());
    const PixelBuffer buffer{0x20, 1, PixelFormat::Ct32};
    CHECK(memory.read(buffer, 2, 1) == 0x04030201u);
    CHECK(memory.read(buffer, 6, 1) == 0x14131211u);  // the fifth pixel
    CHECK(memory.read(buffer, 2, 2) == 0x18171615u);  // the sixth: the second row starts at the left edge again
    CHECK(memory.read(buffer, 6, 3) == 0x3C3B3A39u);  // the last pixel
    CHECK(memory.read(buffer, 7, 3) == 0);            // the padding was dropped
  }
  {
    // 8-bit: indices in order; 4-bit: the low nibble of a byte is the first pixel, and an odd count drops the last high nibble.
    ImageMemory memory;
    ChainInterpreter interpreter(memory);
    StreamBuilder s;
    s.transfer(0x40, 2, 19, 0, 0, 4, 2).tag(1, 2, 0, 0).bytes(ramp(16));
    s.transfer(0x80, 2, 20, 0, 0, 3, 1).tag(1, 2, 0, 0).bytes({0x21, 0x43, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(interpreter.play(s.data()).ok());
    const PixelBuffer t8{0x40, 2, PixelFormat::T8};
    CHECK(memory.read(t8, 3, 0) == 4 && memory.read(t8, 0, 1) == 5 && memory.read(t8, 3, 1) == 8);
    const PixelBuffer t4{0x80, 2, PixelFormat::T4};
    CHECK(memory.read(t4, 0, 0) == 1 && memory.read(t4, 1, 0) == 2 && memory.read(t4, 2, 0) == 3 && memory.read(t4, 3, 0) == 0);
  }
  {
    // Refusals, each with its message.
    struct Case {
      std::string expect;
      StreamBuilder stream;
    };
    std::vector<Case> cases(6);
    cases[0].expect = "past the rectangle";
    cases[0].stream.transfer(0x20, 1, 0, 0, 0, 2, 2).tag(2, 2, 0, 0).bytes(ramp(32));  // 16 bytes of pixels, 16 of padding where only 0 is allowed
    cases[1].expect = "ends before";
    cases[1].stream.transfer(0x20, 1, 0, 0, 0, 8, 8).tag(1, 2, 0, 0).bytes(ramp(16));
    cases[2].expect = "direction 2";
    cases[2].stream.tag(1, 0, 1, 0xE).packed(0x53, 2);
    cases[3].expect = "not one the chains use";
    cases[3].stream.transfer(0x20, 1, 2, 0, 0, 8, 8);  // 16-bit colour
    cases[4].expect = "no transfer open";
    cases[4].stream.tag(1, 2, 0, 0).bytes(ramp(16));
    cases[5].expect = "past the width";
    cases[5].stream.transfer(0x20, 1, 0, 60, 0, 8, 1);  // a 64-pixel buffer, a rectangle from 60 to 67
    for (Case& c : cases) {
      ImageMemory memory;
      ChainInterpreter interpreter(memory);
      const core::Status status = interpreter.play(c.stream.data());
      CHECK(!status.ok() && status.error.find(c.expect) != std::string::npos);
      if (status.ok() || status.error.find(c.expect) == std::string::npos) std::printf("  expected \"%s\", got \"%s\"\n", c.expect.c_str(), status.error.c_str());
    }
  }
}

// The three modes that keep an index in the top of a Ct32 word (T8H 27, T4HL 36, T4HH 44): same places as Ct32, each touching only its own bits, and a host transfer packs them like T8 and T4.
void testHighModes() {
  CHECK(formatFromCode(27) == PixelFormat::T8H && formatFromCode(36) == PixelFormat::T4HL && formatFromCode(44) == PixelFormat::T4HH);
  const PixelBuffer ct32{0x30, 2, PixelFormat::Ct32};
  for (const PixelFormat format : {PixelFormat::T8H, PixelFormat::T4HL, PixelFormat::T4HH}) CHECK(pixelPlace(PixelBuffer{0x30, 2, format}, 77, 41) == pixelPlace(ct32, 77, 41));
  ImageMemory memory;
  memory.write(ct32, 3, 2, 0x11223344);
  const PixelBuffer t8h{0x30, 2, PixelFormat::T8H}, t4hl{0x30, 2, PixelFormat::T4HL}, t4hh{0x30, 2, PixelFormat::T4HH};
  CHECK(memory.read(t8h, 3, 2) == 0x11 && memory.read(t4hl, 3, 2) == 0x1 && memory.read(t4hh, 3, 2) == 0x1);
  memory.write(t4hh, 3, 2, 0xA);  // the top nibble only
  CHECK(memory.read(ct32, 3, 2) == 0xA1223344u);
  memory.write(t4hl, 3, 2, 0x5);  // the nibble below it only
  CHECK(memory.read(ct32, 3, 2) == 0xA5223344u);
  memory.write(t8h, 3, 2, 0x7E);  // both
  CHECK(memory.read(ct32, 3, 2) == 0x7E223344u);
  // Transfers: 8-bit indices of T8H, the low nibble of a byte first for T4HH.
  ImageMemory target;
  ChainInterpreter interpreter(target);
  StreamBuilder stream;
  stream.transfer(0x40, 2, 27, 0, 0, 4, 2).tag(1, 2, 0, 0).bytes(ramp(16));
  stream.transfer(0x80, 2, 44, 0, 0, 3, 1).tag(1, 2, 0, 0).bytes({0x21, 0x43, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  CHECK(interpreter.play(stream.data()).ok());
  const PixelBuffer a{0x40, 2, PixelFormat::T8H}, b{0x80, 2, PixelFormat::T4HH};
  CHECK(target.read(a, 3, 0) == 4 && target.read(a, 0, 1) == 5);
  CHECK(target.read(PixelBuffer{0x40, 2, PixelFormat::Ct32}, 3, 0) == 0x04000000u);  // the low 24 bits of the word are untouched
  CHECK(target.read(b, 0, 0) == 1 && target.read(b, 1, 0) == 2 && target.read(b, 2, 0) == 3);
}

void testSpriteFill() {
  {
    ImageMemory memory;
    ChainInterpreter interpreter(memory);
    StreamBuilder s;
    s.tag(6, 0, 1, 0xE).packed(0x1A, 1).packed(0x48, 0).packed(0x19, 0).packed(0x41, std::uint64_t{65} << 16 | std::uint64_t{2047} << 48).packed(0x4D, 212 | std::uint64_t{1} << 16).packed(0x00, 0x206);
    s.tag(1, 1, 3, 0x551, true).word(0x80402010).word(8 * 16 | std::uint64_t{2 * 16} << 16).word(12 * 16 | std::uint64_t{4 * 16} << 16).pad();
    CHECK(interpreter.play(s.data()).ok());
    const PixelBuffer frame{212 * 32, 1, PixelFormat::Ct32};
    CHECK(memory.read(frame, 8, 2) == 0x80402010u);   // the first covered pixel
    CHECK(memory.read(frame, 11, 3) == 0x80402010u);  // the last: the second corner's edges are excluded
    CHECK(memory.read(frame, 12, 3) == 0);
    CHECK(memory.read(frame, 11, 4) == 0);
    CHECK(memory.read(frame, 7, 2) == 0);
  }
  {
    // The scissor box (inclusive) clips the rectangle.
    ImageMemory memory;
    ChainInterpreter interpreter(memory);
    StreamBuilder s;
    s.tag(6, 0, 1, 0xE).packed(0x1A, 1).packed(0x48, 0).packed(0x19, 0).packed(0x41, std::uint64_t{9} << 16 | std::uint64_t{2047} << 48).packed(0x4D, 1 | std::uint64_t{1} << 16).packed(0x00, 0x206);
    s.tag(1, 1, 3, 0x551, true).word(0xFFFFFFFF).word(0).word(16 * 16 | std::uint64_t{2 * 16} << 16).pad();
    CHECK(interpreter.play(s.data()).ok());
    const PixelBuffer frame{32, 1, PixelFormat::Ct32};
    CHECK(memory.read(frame, 9, 1) == 0xFFFFFFFFu);
    CHECK(memory.read(frame, 10, 1) == 0);
  }
  {
    // What a rasteriser would be needed for is refused: a triangle, a texture, a test, a mask, a fractional corner.
    struct Case {
      std::string expect;
      std::uint64_t prim, test, frameMask;
      std::uint64_t corner;
    };
    const Case cases[] = {{"not a sprite", 3, 0, 0, 16}, {"texture", 0x216, 0, 0, 16}, {"blending", 0x246, 0, 0, 16}, {"TEST_2", 0x206, 0x30000, 0, 16},
                          {"masks", 0x206, 0, 1, 16}, {"pixel edge", 0x206, 0, 0, 24}};
    for (const Case& c : cases) {
      ImageMemory memory;
      ChainInterpreter interpreter(memory);
      StreamBuilder s;
      s.tag(6, 0, 1, 0xE).packed(0x1A, 1).packed(0x48, c.test).packed(0x19, 0).packed(0x41, std::uint64_t{65} << 16 | std::uint64_t{2047} << 48).packed(0x4D, 1 | std::uint64_t{1} << 16 | c.frameMask << 32).packed(0x00, c.prim);
      s.tag(1, 1, 3, 0x551, true).word(0x01020304).word(0).word(c.corner | c.corner << 16).pad();
      const core::Status status = interpreter.play(s.data());
      CHECK(!status.ok() && status.error.find(c.expect) != std::string::npos);
      if (status.ok() || status.error.find(c.expect) == std::string::npos) std::printf("  expected \"%s\", got \"%s\"\n", c.expect.c_str(), status.error.c_str());
    }
  }
}

// A TEX0 for a 512 x 512 8-bit texture at the cache's start with the palette at `paletteBlock`, or 4-bit 512 x 1024 with `offset`.
std::uint64_t tex0For(std::uint32_t formatCode, std::uint32_t paletteBlock, std::uint32_t offset = 0, std::uint32_t texelBlock = kCarCacheFirstBlock) {
  const std::uint64_t heightLog2 = formatCode == 20 ? 10 : 9;
  return texelBlock | std::uint64_t{8} << 14 | std::uint64_t{formatCode} << 20 | std::uint64_t{9} << 26 | heightLog2 << 30 | std::uint64_t{paletteBlock} << 37 | std::uint64_t{offset} << 56;
}

void testCarTexture() {
  // A context: a palette uploaded as 16 x 16 pixels in order (entry n = word 0x100 + n), 512 x 2 texels of index (x + y) & 255 at
  // the top of the cache, then a second chain that overwrites a corner of it.
  std::vector<std::uint8_t> palette(1024), texels(512 * 2), patch(8 * 4);
  for (std::uint32_t n = 0; n < 256; ++n) {
    const std::uint32_t colour = 0x100 + n;
    for (int b = 0; b < 4; ++b) palette[4 * n + b] = static_cast<std::uint8_t>(colour >> (8 * b));
  }
  for (std::uint32_t y = 0; y < 2; ++y) {
    for (std::uint32_t x = 0; x < 512; ++x) texels[y * 512 + x] = static_cast<std::uint8_t>(x + y);
  }
  std::fill(patch.begin(), patch.end(), static_cast<std::uint8_t>(0xEE));
  StreamBuilder first, second;
  first.transfer(kCarCacheEndBlock, 4, 0, 0, 0, 16, 16).tag(64, 2, 0, 0).bytes(palette);
  first.transfer(kCarCacheFirstBlock, 8, 19, 0, 0, 512, 2).tag(64, 2, 0, 0).bytes(texels);
  second.transfer(kCarCacheFirstBlock, 8, 19, 5, 1, 8, 4).tag(2, 2, 0, 0).bytes(patch);
  const std::vector<std::span<const std::uint8_t>> chains = {first.data(), second.data()};

  ImageMemory memory;
  CHECK(composeChains(chains, memory).ok());
  const core::Outcome<CpuTexture> texture = readCarTexture(memory, tex0For(19, kCarCacheEndBlock));
  CHECK(texture.ok());
  if (texture.ok()) {
    const CpuTexture& t = texture.value;
    CHECK(t.indexed && t.width == 512 && t.height == 512 && t.indices.size() == 512u * 512u);
    CHECK(t.indices[0] == 0 && t.indices[300] == static_cast<std::uint8_t>(300) && t.indices[512 + 20] == 21);
    CHECK(t.indices[512 + 5] == 0xEE && t.indices[512 + 12] == 0xEE && t.indices[512 + 13] == 14);  // the patch: x 5 to 12 of row 1
    CHECK(t.indices[3 * 512 + 5] == 0xEE);                                                       // and rows 1 to 4
    CHECK(t.indices[5 * 512 + 5] == 0);                                                          // texels nobody wrote are zero
    // The palette's entries 8 to 15 and 16 to 23 trade places between the upload (in order) and the reading by index.
    CHECK(t.palette[0] == 0x100 && t.palette[7] == 0x107 && t.palette[8] == 0x110 && t.palette[16] == 0x108 && t.palette[24] == 0x118 && t.palette[255] == 0x1FF);
    CHECK(toColours(t)[8] == t.palette[t.indices[8]]);
    const TextureDigest d = digestTexture(t);
    CHECK(d.texelHash == core::fnv1a64(t.indices.data(), t.indices.size()));
    CHECK(d.fullHash.size() == 64);
  }
  // A 4-bit texture reads 16 entries, offset by 16 per palette group.
  const core::Outcome<CpuTexture> small = readCarTexture(memory, tex0For(20, kCarCacheEndBlock, 1));
  CHECK(small.ok() && small.value.height == 1024);
  if (small.ok()) {
    CHECK(small.value.palette[0] == 0x108);  // buffer entry 16 is stored in the slot of entry 8
    CHECK(small.value.palette[8] == 0x118);
    CHECK(small.value.palette[16] == 0);     // only 16 entries are read
  }
  // Refusals.
  CHECK(!readCarTexture(memory, tex0For(19, kCarCacheEndBlock, 0, kCarCacheFirstBlock - 1)).ok());
  CHECK(!readCarTexture(memory, tex0For(19, kCarPaletteEndBlock)).ok());
  CHECK(!readCarTexture(memory, tex0For(19, kCarCacheEndBlock - 1)).ok());
  CHECK(!readCarTexture(memory, tex0For(19, kCarCacheEndBlock, 1)).ok());
  CHECK(!readCarTexture(memory, tex0For(19, kCarCacheEndBlock, 0, kCarCacheFirstBlock + 1)).ok());   // 512 x 512 from one block up ends past the cache
  CHECK(!readCarTexture(memory, tex0For(19, kCarPaletteEndBlock - 3)).ok());                       // four blocks of palette would end past the area
  CHECK(readCarTexture(memory, tex0For(20, kCarPaletteEndBlock - 1)).ok());                        // sixteen entries are one block
  CHECK(!readCarTexture(memory, tex0For(20, kCarCacheEndBlock, 16)).ok());                         // a palette offset the 16 x 16 buffer cannot have
  CHECK(readCarTexture(memory, tex0For(20, kCarCacheEndBlock, 15)).ok());
  CHECK(!readCarTexture(memory, tex0For(2, kCarCacheEndBlock)).ok());
  CHECK(!readCarTexture(memory, tex0For(19, kCarCacheEndBlock) | std::uint64_t{1} << 55).ok());  // CSM2
  // A 32-bit texture needs no palette.
  const core::Outcome<CpuTexture> colours = readCarTexture(memory, kCarCacheFirstBlock | std::uint64_t{8} << 14 | std::uint64_t{4} << 26 | std::uint64_t{4} << 30);
  CHECK(colours.ok() && !colours.value.indexed && colours.value.colours.size() == 256);

  // A chain that cannot be played fails the context with its position; the batch is the same on any number of threads.
  std::vector<CarTextureContext> contexts(5);
  for (std::size_t i = 0; i < contexts.size(); ++i) {
    contexts[i].chains = {first.data(), second.data()};
    contexts[i].tex0s = {tex0For(19, kCarCacheEndBlock), tex0For(20, kCarCacheEndBlock)};
  }
  const std::vector<std::uint8_t> bad(10, 0);
  contexts[3].chains.emplace_back(bad);
  std::vector<std::string> digests[3];
  const unsigned threadCounts[3] = {1, 2, 8};
  for (int run = 0; run < 3; ++run) {
    const std::vector<CarTextureSet> sets = buildCarTextures(contexts, threadCounts[run]);
    CHECK(sets.size() == 5);
    for (std::size_t i = 0; i < sets.size(); ++i) {
      CHECK(sets[i].textures.size() == 2);
      if (i == 3) {
        CHECK(!sets[i].composition.ok() && sets[i].composition.error.find("chain 2") != std::string::npos);
        CHECK(!sets[i].textures[0].ok());
        continue;
      }
      CHECK(sets[i].composition.ok());
      for (const auto& t : sets[i].textures) digests[run].push_back(t.ok() ? digestTexture(t.value).fullHash : t.error);
    }
  }
  CHECK(digests[0] == digests[1] && digests[0] == digests[2] && digests[0].size() == 8);
}

}  // namespace

int main() {
  testSha256();
  testPlaces();
  testMemory();
  testGifStream();
  testTransfer();
  testHighModes();
  testSpriteFill();
  testCarTexture();
  if (g_failures == 0) std::printf("assets texture tests OK\n");
  return g_failures == 0 ? 0 : 1;
}

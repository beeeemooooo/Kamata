#include "assets/cinematic_character_draw.h"

#include <string>

#include "assets/cinematic_pictures.h"
#include "assets/detail/character_mode_registers.h"
#include "assets/r5_pack.h"
#include "assets/texture/cpu_texture.h"
#include "assets/picture_run.h"

namespace kamata::assets {
namespace {

// The register numbers the blocks write (the context-2 registers: the draws' PRIM selects context 2).
constexpr std::uint8_t kRgbaq = 0x01, kTexa = 0x3B, kAlpha2 = 0x43, kTest2 = 0x48, kFba1 = 0x4A, kFba2 = 0x4B, kZbuf2 = 0x4F;

constexpr std::uint64_t kZbuf = 0x100008C;      // ZBUF_2 of modes 0 to 4: ZBP 0x8C, 24-bit depth, the mask (bit 32) clear: depth writes on
constexpr std::uint64_t kTexaWord = 0x7F0000007F;   // TA0 and TA1: the alpha of a 16-bit texel; the character's textures are 8-bit with 32-bit palettes, so unused

// The blocks of `0x232328`'s switch, one for each mode, as (value, register). The words are the immediates of that code.
constexpr std::array<CharacterRegisterWrite, 6> kBlock0 = {{{0x5350D, kTest2}, {0x7F00000064, kAlpha2}, {1, kFba2}, {0, kFba1}, {kTexaWord, kTexa}, {kZbuf, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 6> kBlock1 = {{{0x5150D, kTest2}, {0x7F00000044, kAlpha2}, {1, kFba2}, {0, kFba1}, {kTexaWord, kTexa}, {kZbuf, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 6> kBlock2 = {{{0x50003, kTest2}, {0x7F00000064, kAlpha2}, {0, kFba2}, {0, kFba1}, {kTexaWord, kTexa}, {kZbuf, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 6> kBlock3 = {{{0x50003, kTest2}, {0x0000000064, kAlpha2}, {0, kFba2}, {0, kFba1}, {kTexaWord, kTexa}, {kZbuf, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 6> kBlock4 = {{{0x5350D, kTest2}, {0x7F00000044, kAlpha2}, {0, kFba2}, {0, kFba1}, {kTexaWord, kTexa}, {kZbuf, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 4> kBlock5 = {{{0x5C003, kTest2}, {0x40000000A9, kAlpha2}, {0, kFba2}, {0x50505050, kRgbaq}}};   // the shadow's (`0x233978`): no ZBUF written

const CharacterRegisterWrite* find(std::span<const CharacterRegisterWrite> block, std::uint8_t reg) {
  for (const CharacterRegisterWrite& w : block) {
    if (w.reg == reg) return &w;
  }
  return nullptr;
}

BlendInput inputOf(std::uint32_t v) { return v == 0 ? BlendInput::Source : v == 1 ? BlendInput::Destination : BlendInput::Zero; }
BlendFactor factorOf(std::uint32_t v) { return v == 0 ? BlendFactor::SourceAlpha : v == 1 ? BlendFactor::DestinationAlpha : BlendFactor::Constant; }

// What a block says in plain terms. A register the block does not write keeps what the draws before it set: the shadow (drawn after every part, modes 0 to 4 having set them) keeps the depth buffer's ZBUF, so its depth writes
// are on.
CharacterDrawMode decodeMode(std::span<const CharacterRegisterWrite> block) {
  CharacterDrawMode m;
  const std::uint64_t test = find(block, kTest2)->value, alpha = find(block, kAlpha2)->value;
  m.blend.a = inputOf(static_cast<std::uint32_t>(alpha & 3));
  m.blend.b = inputOf(static_cast<std::uint32_t>((alpha >> 2) & 3));
  m.blend.c = factorOf(static_cast<std::uint32_t>((alpha >> 4) & 3));
  m.blend.d = inputOf(static_cast<std::uint32_t>((alpha >> 6) & 3));
  m.blend.constant = static_cast<std::uint8_t>((alpha >> 32) & 0xFF);
  m.alphaTest.enabled = (test & 1) != 0;
  m.alphaTest.function = static_cast<AlphaTestFunction>((test >> 1) & 7);
  m.alphaTest.reference = static_cast<std::uint8_t>((test >> 4) & 0xFF);
  m.alphaTest.onFail = static_cast<AlphaFailAction>((test >> 12) & 3);
  m.destinationAlpha.enabled = ((test >> 14) & 1) != 0;
  m.destinationAlpha.mustBeSet = ((test >> 15) & 1) != 0;
  m.depthTest = ((test >> 16) & 1) != 0;
  const std::uint32_t depth = static_cast<std::uint32_t>((test >> 17) & 3);
  m.depthFunction = depth == 0 ? DepthFunction::Never : depth == 1 ? DepthFunction::Always : depth == 2 ? DepthFunction::GreaterEqual : DepthFunction::Greater;
  const CharacterRegisterWrite* zbuf = find(block, kZbuf2);
  m.depthWrite = (((zbuf ? zbuf->value : kZbuf) >> 32) & 1) == 0;
  const CharacterRegisterWrite* fba = find(block, kFba2);
  m.setDestinationAlpha = fba && fba->value == 1;
  if (const CharacterRegisterWrite* rgbaq = find(block, kRgbaq)) {
    const std::uint64_t colour = rgbaq->value;
    m.constantColour = true;
    for (std::size_t i = 0; i < 4; ++i) m.colour[i] = static_cast<std::uint8_t>((colour >> (8 * i)) & 0xFF);
  }
  return m;
}

const std::array<CharacterDrawMode, kCharacterDrawModes>& modes() {
  static const std::array<CharacterDrawMode, kCharacterDrawModes> table = [] {
    std::array<CharacterDrawMode, kCharacterDrawModes> t{};
    for (std::uint32_t i = 0; i < t.size(); ++i) t[i] = decodeMode(characterModeRegisters(i));
    return t;
  }();
  return table;
}

// The records of `0x233AF0` (its immediates): the texture register first, then the registers the pass sets. Sizes are the floats at +0x104 and +0x108.
constexpr std::array<CharacterRegisterWrite, 3> kPrelude34 = {{{0x2004608665321E80, 7}, {0x55001, kTest2}, {0x7F00000048, kAlpha2}}};
constexpr std::array<CharacterRegisterWrite, 5> kReflect34 = {{{0x2004620599322280, 7}, {0x547F7, kTest2}, {0x2800000058, kAlpha2}, {0x5A404040, kRgbaq}, {0x10100008C, kZbuf2}}};
constexpr std::array<CharacterRegisterWrite, 4> kReflectA = {{{0x2004348599321EC0, 7}, {0x50003, kTest2}, {0x7F00000058, kAlpha2}, {0x7F808080, kRgbaq}}};
constexpr std::array<CharacterRegisterWrite, 4> kReflectB = {{{0x2004360599322140, 7}, {0x50003, kTest2}, {0x7F00000058, kAlpha2}, {0x7F808080, kRgbaq}}};
constexpr std::array<CharacterRegisterWrite, 4> kReflectC = {{{0x2004350599322100, 7}, {0x50003, kTest2}, {0x4000000068, kAlpha2}, {0x7F808080, kRgbaq}}};
constexpr std::array<CharacterRegisterWrite, 4> kReflectD = {{{0x2004368599321EE0, 7}, {0x50003, kTest2}, {0x7F00000058, kAlpha2}, {0x7F808080, kRgbaq}}};
constexpr std::array<CharacterRegisterWrite, 3> kPrelude25 = {{{0x200430859D3220A0, 7}, {0x54003, kTest2}, {0x7F00000048, kAlpha2}}};
constexpr std::array<CharacterRegisterWrite, 4> kReflect25 = {{{0x2004360599322140, 7}, {0x547F7, kTest2}, {0x7F00000058, kAlpha2}, {0x7F808080, kRgbaq}}};
constexpr std::array<CharacterExtraRecord, 8> kExtraRecords = {{
    {0x1DF9680, kPrelude34, 512.0f, 512.0f}, {0x1DE8350, kReflect34, 64.0f, 64.0f}, {0x1E249C0, kReflectA, 64.0f, 64.0f}, {0x1DF98B0, kReflectB, 64.0f, 64.0f},
    {0x1E24ED0, kReflectC, 64.0f, 64.0f},   {0x1DF05D0, kReflectD, 64.0f, 64.0f}, {0x1E24BF0, kPrelude25, 128.0f, 64.0f}, {0x1DF9790, kReflect25, 64.0f, 64.0f}}};

const CharacterExtraRecord* recordAt(std::uint32_t address) {
  for (const CharacterExtraRecord& r : kExtraRecords) {
    if (r.address == address) return &r;
  }
  return nullptr;
}

constexpr std::uint32_t kFirstChain = 2, kSecondChain = 3;

CharacterPartDraw describe(std::uint8_t mode, std::uint64_t tex0) {
  CharacterPartDraw d;
  d.mode = mode;
  const CharacterTexture t = decodeTexture(tex0);
  d.function = static_cast<TextureFunction>((tex0 >> 35) & 3);
  d.hasAlphaChannel = t.hasAlpha;
  d.width = 1u << t.widthLog2;
  d.height = 1u << t.heightLog2;
  return d;
}

constexpr std::uint32_t kAtlasWidth = 512, kAtlasHeight = 1024;   // the buffer the chains send to (TBW 8 blocks of 64 texels, and the largest cut a part's register names)
constexpr std::uint32_t kPsmt8 = 0x13;
constexpr std::uint32_t kAtlasBlock = 6784;   // TBP0 of every part: the pictures at other blocks (section 2's 64 by 64, at block 8832) are not part of the atlas

// One chain's pictures that the atlas's buffer receives (block 6784), laid at the corners their transfers name: the 8-bit indices of the atlas and which texels a picture covers. `pictures` keeps all of the chain's, since a
// palette is found among them.
struct Atlas {
  std::uint32_t chain = 0;
  std::vector<RunPicture> pictures;
  std::vector<std::uint8_t> indices, covered;
};

core::Status readChain(std::span<const std::uint8_t> pack, std::uint32_t section, Atlas& out) {
  out.chain = section;
  const auto bytes = r5PackSection(pack, section);
  if (!bytes.ok()) return core::failed(bytes.error);
  const auto packets = chainPackets(bytes.value);
  if (!packets.ok()) return core::failed("section " + std::to_string(section) + ": " + packets.error);
  auto pictures = readPictureStream(packets.value, "section " + std::to_string(section));
  if (!pictures.ok()) return core::failed(pictures.error);
  out.pictures = std::move(pictures.value.pictures);
  out.indices.assign(std::size_t{kAtlasWidth} * kAtlasHeight, 0);
  out.covered.assign(out.indices.size(), 0);
  for (const RunPicture& p : out.pictures) {
    if (p.block != kAtlasBlock) continue;
    if (!p.texture.indexed || p.x + p.texture.width > kAtlasWidth || p.y + p.texture.height > kAtlasHeight) return core::failed("section " + std::to_string(section) + " has a picture that is not 8-bit or leaves the atlas");
    for (std::uint32_t y = 0; y < p.texture.height; ++y) {
      for (std::uint32_t x = 0; x < p.texture.width; ++x) {
        const std::size_t at = std::size_t{p.y + y} * kAtlasWidth + p.x + x;
        out.indices[at] = p.texture.indices[std::size_t{y} * p.texture.width + x];
        out.covered[at] = 1;
      }
    }
  }
  return core::done();
}

// The atlas's `width` by `height` texels at (`x`, `y`) seen through the palette of `palette`'s picture, as a texture of `pictures` (one already made is reused).
std::int32_t cutPicture(const Atlas& atlas, const RunPicture& palette, std::uint32_t x, std::uint32_t y, std::uint32_t width, std::uint32_t height, std::vector<CharacterPicture>& pictures) {
  for (std::size_t i = 0; i < pictures.size(); ++i) {
    const CharacterPicture& q = pictures[i];
    if (q.chain == atlas.chain && q.paletteBlock == palette.paletteBlock && q.x == x && q.y == y && q.width == width && q.height == height) return static_cast<std::int32_t>(i);
  }
  CpuTexture cut;
  cut.width = width;
  cut.height = height;
  cut.indexed = true;
  cut.palette = palette.texture.palette;
  cut.indices.resize(std::size_t{width} * height);
  for (std::uint32_t row = 0; row < height; ++row) {
    for (std::uint32_t col = 0; col < width; ++col) cut.indices[std::size_t{row} * width + col] = atlas.indices[std::size_t{y + row} * kAtlasWidth + x + col];
  }
  CharacterPicture picture;
  picture.chain = atlas.chain;
  picture.paletteBlock = palette.paletteBlock;
  picture.x = x;
  picture.y = y;
  picture.width = width;
  picture.height = height;
  picture.rgba = toRgba8(cut);
  pictures.push_back(std::move(picture));
  return static_cast<std::int32_t>(pictures.size() - 1);
}

// The texture a part's register names: the atlas of the chain whose picture was sent with the register's palette block, cut to the register's size and seen through that palette. Every texture coordinate the part's strips use must
// fall (modulo the cut: the parts repeat) on a texel a picture covers.
core::Outcome<std::int32_t> textureOf(const std::array<Atlas, 2>& atlases, const CharacterPart& part, std::vector<CharacterPicture>& pictures, const std::string& what) {
  using Result = core::Outcome<std::int32_t>;
  const CharacterTexture t = decodeTexture(part.tex0);
  const std::uint32_t width = 1u << t.widthLog2, height = 1u << t.heightLog2;
  if (t.format != kPsmt8 || t.bufferWidth * 64 != kAtlasWidth || width > kAtlasWidth || height > kAtlasHeight) return Result::failure(what + ": the texture register is not an 8-bit texture of the 512-texel buffer");
  const Atlas* atlas = nullptr;
  const RunPicture* withPalette = nullptr;
  int count = 0;
  for (const Atlas& a : atlases) {
    for (const RunPicture& p : a.pictures) {
      if (p.paletteBlock != t.paletteBlock) continue;
      atlas = &a;
      withPalette = &p;
      ++count;
    }
  }
  if (count != 1) return Result::failure(what + ": the palette block " + std::to_string(t.paletteBlock) + " was sent by " + std::to_string(count) + " pictures");
  const auto covered = [&](std::uint32_t x, std::uint32_t y) { return atlas->covered[std::size_t{y} * kAtlasWidth + x] != 0; };
  for (const CharacterStrip& strip : part.strips) {
    for (const CharacterStripRecord& record : strip.records) {
      const auto& uv = part.texcoords[record.texcoord];
      const std::uint32_t u = uv[0] >> 4, v = uv[1] >> 4;
      // The repeat wrap: the coordinates may pass the cut (part 18 tiles), the texel is the coordinate modulo the cut. A coordinate on a texel border is covered when the texel before it is, in either axis.
      const std::uint32_t cu = u % width, cv = v % height;
      const std::uint32_t pu = (uv[0] & 15) == 0 ? (u + width - 1) % width : cu, pv = (uv[1] & 15) == 0 ? (v + height - 1) % height : cv;
      if (!(covered(cu, cv) || covered(pu, cv) || covered(cu, pv) || covered(pu, pv))) {
        return Result::failure(what + ": a texture coordinate (" + std::to_string(u) + ", " + std::to_string(v) + ") is on a texel no picture of section " + std::to_string(atlas->chain) + " covers");
      }
    }
  }
  return Result::success(cutPicture(*atlas, *withPalette, 0, 0, width, height, pictures));
}

// The texture of one extra pass: the picture its record's palette names, cut whole from its atlas (the record's register must be an 8-bit texture of the picture's size).
core::Outcome<std::int32_t> extraTextureOf(const std::array<Atlas, 2>& atlases, std::uint64_t tex0, std::vector<CharacterPicture>& pictures, const std::string& what) {
  using Result = core::Outcome<std::int32_t>;
  const CharacterTexture t = decodeTexture(tex0);
  const std::uint32_t width = 1u << t.widthLog2, height = 1u << t.heightLog2;
  const Atlas* atlas = nullptr;
  const RunPicture* picture = nullptr;
  int count = 0;
  for (const Atlas& a : atlases) {
    for (const RunPicture& p : a.pictures) {
      if (p.paletteBlock != t.paletteBlock) continue;
      atlas = &a;
      picture = &p;
      ++count;
    }
  }
  if (t.format != kPsmt8 || count != 1) return Result::failure(what + ": the record's register is not an 8-bit texture whose palette block " + std::to_string(t.paletteBlock) + " one picture sent");
  if (picture->texture.width != width || picture->texture.height != height) return Result::failure(what + ": the picture of palette block " + std::to_string(t.paletteBlock) + " is not the register's size");
  if (picture->block != kAtlasBlock) {
    // A picture in a buffer of its own (section 2's 64 by 64 at block 8832, the reflection of the hair): the texture is the picture.
    for (std::size_t i = 0; i < pictures.size(); ++i) {
      if (pictures[i].chain == atlas->chain && pictures[i].paletteBlock == t.paletteBlock && pictures[i].width == width && pictures[i].height == height && pictures[i].own) return Result::success(static_cast<std::int32_t>(i));
    }
    CharacterPicture own;
    own.chain = atlas->chain;
    own.paletteBlock = t.paletteBlock;
    own.own = true;
    own.width = width;
    own.height = height;
    own.rgba = toRgba8(picture->texture);
    pictures.push_back(std::move(own));
    return Result::success(static_cast<std::int32_t>(pictures.size() - 1));
  }
  return Result::success(cutPicture(*atlas, *picture, picture->x, picture->y, width, height, pictures));
}

}  // namespace

std::span<const CharacterExtraRecord> characterExtraRecords() { return kExtraRecords; }

// `0x2339C8`'s cases by part number (the switch value is the part less 11): the reflection record of each part and the prelude of the hair and of parts 25 to 28.
CharacterPartRecords characterPartRecords(std::uint32_t part) {
  CharacterPartRecords r;
  if (part == 11) {
    r.environment = 0x1DF98B0;
  } else if (part == 12 || (part >= 15 && part <= 17) || part == 33) {
    r.environment = 0x1E24ED0;
  } else if (part == 13 || part == 14) {
    r.environment = 0x1E249C0;
  } else if (part == 18) {
    r.environment = 0x1DF05D0;
  } else if (part >= 25 && part <= 28) {
    r.environment = 0x1DF9790;
    r.prelude = 0x1E24BF0;
  } else if (part >= 34 && part <= 43) {
    r.environment = 0x1DE8350;
    r.prelude = 0x1DF9680;
  }
  return r;
}

std::span<const CharacterRegisterWrite> characterModeRegisters(std::uint32_t mode) {
  switch (mode) {
    case 0: return kBlock0;
    case 1: return kBlock1;
    case 2: return kBlock2;
    case 3: return kBlock3;
    case 4: return kBlock4;
    case 5: return kBlock5;
    default: return {};
  }
}

const CharacterDrawMode& characterDrawMode(std::uint32_t mode) {
  static const CharacterDrawMode none{};
  return mode < kCharacterDrawModes ? modes()[mode] : none;
}

core::Outcome<CinematicCharacterDraw> readCinematicCharacterDraw(std::span<const std::uint8_t> pack, const CinematicCharacter& character, const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CinematicCharacterDraw>;
  if (character.parts.size() != kCharacterDrawParts || character.extraParts.size() != 1) return Result::failure("the character is not 44 parts and one shadow part");
  ImageReader reader(image);
  std::array<std::uint16_t, kCharacterDrawParts> modeOf{};
  for (std::uint32_t i = 0; i < kCharacterDrawParts; ++i) {
    modeOf[i] = reader.u16(release.cinematic.characterPartModes + 2 * i);
    if (reader.status().ok() && modeOf[i] > 4) return Result::failure("part " + std::to_string(i) + "'s mode is above 4");
  }
  if (!reader.status().ok()) return Result::failure(reader.status().error);
  CinematicCharacterDraw out;
  std::array<Atlas, 2> atlases;
  for (std::size_t i = 0; i < atlases.size(); ++i) {
    if (const core::Status st = readChain(pack, i == 0 ? kFirstChain : kSecondChain, atlases[i]); !st.ok()) return Result::failure(st.error);
  }
  for (std::uint32_t i = 0; i < kCharacterDrawParts; ++i) {
    CharacterPartDraw d = describe(static_cast<std::uint8_t>(modeOf[i]), character.parts[i].tex0);
    const auto picture = textureOf(atlases, character.parts[i], out.pictures, "part " + std::to_string(i));
    if (!picture.ok()) return Result::failure(picture.error);
    d.picture = picture.value;
    const CharacterPartRecords records = characterPartRecords(i);
    const std::array<std::pair<std::uint32_t, CharacterExtraPass*>, 2> passes = {{{records.environment, &d.environment}, {records.prelude, &d.prelude}}};
    for (const auto& [address, pass] : passes) {
      if (address == 0) continue;
      const CharacterExtraRecord* record = recordAt(address);
      const auto texture = extraTextureOf(atlases, record->entries[0].value, out.pictures, "part " + std::to_string(i) + "'s record " + std::to_string(address));
      if (!texture.ok()) return Result::failure(texture.error);
      pass->present = true;
      pass->mode = decodeMode(record->entries);
      pass->picture = texture.value;
      pass->width = record->width;
      pass->height = record->height;
    }
    out.parts[i] = d;
  }
  // The shadow's register names a 16 by 16 8-bit picture at block 9312 with a palette at block 9864; neither is in the chains of sections 2 and 3, nor in section 0x8D (a 16 by 16 32-bit image sent to block 6784: the rings',
  // D833) [data]. No texture is needed (D855): the part's `picture` stays -1 and its size is the register's.
  out.shadowPart = describe(5, character.extraParts[0].tex0);
  return Result::success(std::move(out));
}

}  // namespace kamata::assets

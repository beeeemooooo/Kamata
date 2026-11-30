#include "assets/cinematic_card_words.h"

#include <cmath>
#include <string>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kRecordBytes = 32;

// How many records of each kind a card's tables hold (the counts the picture functions of `0x244750`, `0x244A08`, `0x244D00`, `0x244FB8` and `0x2452B0` pass and draw): the coming pictures, the flying ones, the settled ones.
struct Layout {
  std::uint32_t coming, flying, settled;
};
constexpr Layout kLayouts[kCinematicCards] = {{13, 1, 2}, {15, 2, 2}, {17, 1, 2}, {16, 2, 2}, {13, 1, 3}};
constexpr std::uint32_t kGridRecords = 1;

std::uint64_t u64(ImageReader& reader, std::uint32_t address) { return std::uint64_t{reader.u32(address)} | (std::uint64_t{reader.u32(address + 4)} << 32); }
std::int16_t s16(ImageReader& reader, std::uint32_t address) { return static_cast<std::int16_t>(reader.u16(address)); }

CinematicCardPicture readPicture(ImageReader& reader, std::uint32_t at) {
  CinematicCardPicture p;
  p.texture = u64(reader, at);
  p.u = s16(reader, at + 8);
  p.v = s16(reader, at + 10);
  p.du = s16(reader, at + 12);
  p.dv = s16(reader, at + 14);
  p.left = s16(reader, at + 16);
  p.top = s16(reader, at + 18);
  p.cx = reader.u16(at + 20);
  p.cy = reader.u16(at + 22);
  p.threshold = s16(reader, at + 24);
  return p;
}

std::vector<CinematicCardPicture> readList(ImageReader& reader, std::uint32_t& at, std::uint32_t count) {
  std::vector<CinematicCardPicture> out;
  out.reserve(count);
  for (std::uint32_t i = 0; i < count; ++i, at += kRecordBytes) out.push_back(readPicture(reader, at));
  return out;
}

CinematicCardWords readWords(ImageReader& reader, const CinematicRelease& r) {
  const auto word = [&](std::uint32_t index) { return reader.f32(r.cardWords + 4 * index); };   // the words from `0x333280`, in 4-byte steps
  CinematicCardWords w;
  w.waveSlope = word(1);
  w.waveLimit = word(2);
  w.waveDamp = word(3);
  w.cosineRate = word(4);
  w.farPlane = word(5);
  w.depthMax = word(6);
  w.gridTop = word(7);
  w.columnStep = word(8);
  w.rowStep = word(9);
  w.card0ScaleRate = word(10);
  w.card0Offset = word(11);
  w.card1BlendRate = word(12);
  w.card1OffsetRate = word(13);
  w.card1Scale = word(14);
  w.card2BlendRate = word(15);
  w.card2OffsetRate = word(16);
  w.card2Scale = word(17);
  w.card3BlendRate = word(18);
  w.card3OffsetRate = word(19);
  w.card4ScaleRate = word(20);
  w.card4Offset = word(21);
  for (std::uint32_t card = 0; card < kCinematicCards; ++card) w.looks[card] = {word(22 + 3 * card), word(23 + 3 * card), word(24 + 3 * card)};
  w.waveRate = word(37);
  w.waveHeightBase = word(38);
  w.waveScaleExtra = word(39);
  w.waveHeightScale = word(40);
  for (std::uint32_t i = 0; i < w.sizeTable.size(); ++i) w.sizeTable[i] = reader.f32(r.cardScaleTable + 4 * i);
  return w;
}

bool finite(const CinematicCardWords& w) {
  const float singles[] = {w.waveSlope, w.waveLimit, w.waveDamp, w.cosineRate, w.farPlane, w.depthMax, w.gridTop, w.columnStep, w.rowStep, w.card0ScaleRate, w.card0Offset, w.card1BlendRate, w.card1OffsetRate, w.card1Scale,
                           w.card2BlendRate, w.card2OffsetRate, w.card2Scale, w.card3BlendRate, w.card3OffsetRate, w.card4ScaleRate, w.card4Offset, w.waveRate, w.waveHeightBase, w.waveScaleExtra, w.waveHeightScale};
  for (const float f : singles) {
    if (!std::isfinite(f)) return false;
  }
  for (const CinematicCardLook& look : w.looks) {
    if (!std::isfinite(look.rise) || !std::isfinite(look.fall) || !std::isfinite(look.growRate)) return false;
  }
  for (const float f : w.sizeTable) {
    if (!std::isfinite(f)) return false;
  }
  return true;
}

}  // namespace

core::Outcome<CinematicCards> readCinematicCards(const ExecutableImage& image, const ReleaseInfo& release) {
  using Result = core::Outcome<CinematicCards>;
  std::uint32_t records = 0;
  for (const Layout& l : kLayouts) records += l.coming + kGridRecords + l.flying + l.settled;
  if (release.cinematic.cardTablesBytes != records * kRecordBytes) return Result::failure("the release's card tables are not the five cards' " + std::to_string(records) + " records");
  ImageReader reader(image);
  CinematicCards out;
  out.words = readWords(reader, release.cinematic);
  std::uint32_t at = release.cinematic.cardTables;
  for (std::uint32_t card = 0; card < kCinematicCards; ++card) {
    CinematicCardTable& t = out.tables[card];
    t.coming = readList(reader, at, kLayouts[card].coming);
    t.grid = readPicture(reader, at);
    at += kRecordBytes;
    t.flying = readList(reader, at, kLayouts[card].flying);
    t.settled = readList(reader, at, kLayouts[card].settled);
  }
  if (!reader.status().ok()) return Result::failure("the cinematic's card tables: " + reader.status().error);
  if (!finite(out.words)) return Result::failure("a cinematic card word is not finite");
  return Result::success(std::move(out));
}

}  // namespace kamata::assets

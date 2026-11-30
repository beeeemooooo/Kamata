#include "assets/turntable_path.h"

#include <string>

#include "assets/geometry/file_view.h"

namespace kamata::assets {

namespace {

namespace geo = assets::geometry;

constexpr std::size_t kShotBytes = 0xF0;      // 0x3C words a shot
constexpr std::size_t kCountAt = 8;           // the shot count: word 2 of the first shot
constexpr std::size_t kFromAt = 0x10, kToAt = 0x80, kKeyScalar = 0x60;   // the two keys: six vectors, then the scalar
constexpr std::size_t kLampHeader = 4;        // the events' count and the three start values, then the events, four bytes each

core::Outcome<TurntablePath> failure(const std::string& why) { return core::Outcome<TurntablePath>::failure("a turntable path: " + why); }

TurntableKey keyAt(geo::FileReader& reader, std::size_t at) {
  TurntableKey key;
  for (std::size_t v = 0; v < key.vectors.size(); ++v) {
    const std::size_t base = at + 16 * v;
    key.vectors[v] = {reader.f32(base), reader.f32(base + 4), reader.f32(base + 8), reader.f32(base + 12)};
  }
  key.scalar = reader.f32(at + kKeyScalar);
  return key;
}

}  // namespace

core::Outcome<TurntablePath> parseTurntablePath(std::span<const std::uint8_t> file, bool lamps) {
  geo::FileReader reader(geo::FileView::stored(file));
  const std::int32_t count = static_cast<std::int32_t>(reader.u32(kCountAt));
  if (!reader.ok()) return failure(reader.error());
  if (count <= 0 || static_cast<std::size_t>(count) * kShotBytes > file.size()) return failure(std::to_string(count) + " shots in a file of " + std::to_string(file.size()) + " bytes");
  TurntablePath path;
  for (std::int32_t s = 0; s < count; ++s) {
    const std::size_t at = static_cast<std::size_t>(s) * kShotBytes;
    TurntableShot shot;
    shot.length = static_cast<std::int32_t>(reader.u32(at));
    shot.step = static_cast<std::int32_t>(reader.u32(at + 4));
    shot.from = keyAt(reader, at + kFromAt);
    shot.to = keyAt(reader, at + kToAt);
    path.shots.push_back(shot);
  }
  if (lamps) {
    const std::size_t table = static_cast<std::size_t>(count) * kShotBytes;
    const std::uint8_t events = reader.u8(table);
    for (std::size_t i = 0; i < path.lampStart.size(); ++i) path.lampStart[i] = reader.u8(table + 1 + i);
    for (std::size_t e = 0; e < events; ++e) {
      const std::size_t at = table + kLampHeader + 4 * e;
      path.lampEvents.push_back({reader.u16(at), reader.u8(at + 2), reader.u8(at + 3)});
    }
  }
  if (!reader.ok()) return failure(reader.error());
  return core::Outcome<TurntablePath>::success(std::move(path));
}

core::Outcome<TurntablePath> readTurntablePath(GameFiles& game, std::uint32_t entry, bool lamps) {
  const auto file = game.archive().readUnpacked(entry);
  if (!file.ok()) return failure("entry " + std::to_string(entry) + ": " + file.error);
  auto path = parseTurntablePath(file.value, lamps);
  if (!path.ok()) return core::Outcome<TurntablePath>::failure(path.error + " (entry " + std::to_string(entry) + ")");
  return path;
}

std::int32_t turntableCarFrames(const TurntablePath& path) {
  std::int32_t frames = 0;
  for (const TurntableShot& shot : path.shots) frames += shot.step;
  return frames;
}

std::int32_t turntableEngineFrames(const TurntablePath& path) {
  std::int32_t frames = 0;
  for (const TurntableShot& shot : path.shots) frames += shot.length;
  return frames;
}

}  // namespace kamata::assets

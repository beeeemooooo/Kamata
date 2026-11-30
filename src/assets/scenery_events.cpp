#include "assets/scenery_events.h"

#include <string>

namespace kamata::assets {
namespace {

constexpr std::uint32_t kRecordBytes = 30;   // fifteen 16-bit words

core::Outcome<std::vector<SceneryEventRecord>> fail(const std::string& what) { return core::Outcome<std::vector<SceneryEventRecord>>::failure("scenery events: " + what); }

}  // namespace

core::Outcome<std::vector<SceneryEventRecord>> readSceneryEvents(const ExecutableImage& image, const ReleaseInfo& release, std::uint32_t group, bool reverse, bool replayTable) {
  const SceneryRelease& scenery = release.scenery;
  if (group >= scenery.eventTables.size()) return fail("course group " + std::to_string(group) + ", and the release has " + std::to_string(scenery.eventTables.size()));
  const std::uint32_t table = scenery.eventTables[group][(reverse ? 2u : 0u) + (replayTable ? 1u : 0u)];
  ImageReader reader(image);
  const auto count = static_cast<std::int16_t>(reader.u16(table));
  if (!reader.status().ok()) return fail(reader.status().error);
  if (count < 0 || static_cast<std::uint32_t>(count) > kMaxSceneryEvents) return fail("the table of group " + std::to_string(group) + " holds " + std::to_string(count) + " events, and at most " + std::to_string(kMaxSceneryEvents) + " have a flag");
  std::vector<SceneryEventRecord> events;
  events.reserve(static_cast<std::size_t>(count));
  for (std::int16_t i = 0; i < count; ++i) {
    const std::uint32_t at = table + 2 + kRecordBytes * static_cast<std::uint32_t>(i);
    const auto word = [&](std::uint32_t n) { return static_cast<std::int16_t>(reader.u16(at + 2 * n)); };
    SceneryEventRecord event;
    event.courses = word(0);
    for (std::uint32_t n = 0; n < event.nodes.size(); ++n) event.nodes[n] = word(1 + n);
    event.type = word(9);
    event.animation = word(10);
    for (std::uint32_t n = 0; n < event.lightNodes.size(); ++n) event.lightNodes[n] = word(11 + n);
    event.ranged = word(14) != 0;
    if (!reader.status().ok()) return fail(reader.status().error);
    if (event.type < 0 || event.type >= kSceneryTypes) return fail("event " + std::to_string(i) + " of group " + std::to_string(group) + " has type " + std::to_string(event.type));
    events.push_back(event);
  }
  return core::Outcome<std::vector<SceneryEventRecord>>::success(std::move(events));
}

}  // namespace kamata::assets

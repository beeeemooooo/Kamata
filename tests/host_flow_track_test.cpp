// The flow's recorded controls (src/host/flow_track.h, flow_track_file.h, flow_track_session.h, lead_in.h): the changes-only writer and the lookup by tick, the file's round trip and every refusal of it, the lead-in's
// recording, replay and divergence check over a made-up flow, and the session's files (the career copy, the scratch folder, the periodic write). No disc.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "check.h"
#include "core/byte_io.h"
#include "core/hash.h"
#include "flow/flow.h"
#include "host/file_bytes.h"
#include "host/flow_track.h"
#include "host/flow_track_file.h"
#include "host/flow_track_session.h"
#include "host/lead_in.h"
#include "host/options.h"

int g_failures = 0;

using namespace kamata;

namespace {

host::ControlState held(bool start, bool right = false) {
  host::ControlState c;
  c.start = start;
  c.right = right;
  return c;
}

host::FlowTrack sample() {
  host::FlowTrackWriter writer;
  for (std::uint64_t tick = 0; tick < 400; ++tick) {
    host::ControlState c;
    if (tick >= 340 && tick < 343) c = held(true);
    if (tick >= 380 && tick < 383) c = held(true, true);
    if (tick >= 390) {
      c.throttle = 255;
      c.stickX = 0x20;
      c.l1 = true;
      c.second.connected = true;
      c.second.accelerate = true;
      c.browser.step = true;
      c.gamepad = true;
    }
    writer.sample(tick, c);
  }
  writer.checkpoint({1000, 2, 0xDEADBEEF});
  writer.checkpoint({1500, 7, 5});
  host::FlowTrack track = writer.track();
  track.version = "1.2.0";
  track.endTick = 2000;
  track.extraChaseCamera = true;
  track.hasStore = true;
  track.hasCareer = true;
  track.career = {1, 2, 3, 0, 255};
  track.refusal = "a refusal";
  return track;
}

void theWriterKeepsChangesOnly() {
  const host::FlowTrack track = sample();
  CHECK(track.changes.size() == 5);   // press, release, press, release, the held-down tail
  CHECK(track.changes[0].tick == 340 && track.changes[0].controls.start);
  CHECK(track.changes[1].tick == 343 && track.changes[1].controls == host::ControlState{});
  CHECK(host::FlowTrack{}.at(5) == host::ControlState{});   // nothing recorded: everything released
}

void theLookupGivesTheControlsInForceAtATick() {
  const host::FlowTrack track = sample();
  CHECK(track.at(0) == host::ControlState{});
  CHECK(track.at(339) == host::ControlState{});
  CHECK(track.at(340).start && track.at(342).start && !track.at(343).start);
  CHECK(track.at(380).right && track.at(380).start);
  CHECK(track.at(390).throttle == 255 && track.at(100000).throttle == 255);   // the last change holds beyond it
  CHECK(!track.at(385).l1 && track.at(399).l1);
}

void theFileRoundTrips() {
  const host::FlowTrack track = sample();
  const std::vector<std::uint8_t> bytes = host::encodeFlowTrack(track);
  CHECK(bytes.size() < 200);   // compact: changes only
  const auto back = host::decodeFlowTrack(bytes);
  CHECK(back.ok());
  CHECK(back.ok() && back.value == track);
  CHECK(back.ok() && host::encodeFlowTrack(back.value) == bytes);   // exactly: what reads back writes the same bytes
  CHECK(back.ok() && back.value.at(395).second.accelerate && back.value.at(395).browser.step && back.value.at(395).stickX == 0x20);
  const auto empty = host::decodeFlowTrack(host::encodeFlowTrack(host::FlowTrack{}));
  CHECK(empty.ok() && empty.value == host::FlowTrack{});
}

// A file with a valid sum over `payload`, as a hand-made or a damaged-and-resealed one would be.
std::vector<std::uint8_t> sealed(const std::vector<std::uint8_t>& payload) {
  core::ByteWriter out;
  const std::uint8_t magic[4] = {'K', 'F', 'L', 'W'};
  out.raw(std::span<const std::uint8_t>(magic, 4));
  out.u32(host::kFlowTrackVersion);
  out.u64(core::fnv1a64(payload.data(), payload.size()));
  out.raw(payload);
  return out.release();
}

// A track of `end` ticks with one change per delta (each delta its own bytes: a varint as given), all with the controls' flags word `flags`.
std::vector<std::uint8_t> crafted(std::uint64_t end, const std::vector<std::vector<std::uint8_t>>& deltas, std::uint32_t flags = 0) {
  core::ByteWriter w;
  w.string16("");
  w.u64(end);
  w.u8(0);
  w.u8(0);
  w.u32(0);
  w.string16("");
  w.u32(static_cast<std::uint32_t>(deltas.size()));
  for (const auto& delta : deltas) {
    w.raw(delta);
    w.u32(flags);
    w.u16(0);
    w.u8(0);
    w.u8(0);
    w.u8(0x80);
    w.u8(0x80);
    w.u16(0);
  }
  w.u32(0);
  return sealed(w.bytes());
}

void theFileRefusesWhatIsNotAnIntactTrack() {
  CHECK(host::decodeFlowTrack(crafted(100, {{5}})).ok());   // (the helper makes what the reader takes)
  const std::vector<std::uint8_t> bytes = host::encodeFlowTrack(sample());
  CHECK(!host::decodeFlowTrack({}).ok());
  std::vector<std::uint8_t> bad = bytes;
  bad[0] = 'X';
  CHECK(!host::decodeFlowTrack(bad).ok());
  bad = bytes;
  bad[4] = 9;   // a version this program does not read
  CHECK(!host::decodeFlowTrack(bad).ok());
  bad = bytes;
  bad.push_back(0);   // too long
  CHECK(!host::decodeFlowTrack(bad).ok());
  // Undefined flag bits would not come back out of `encode`.
  CHECK(!host::decodeFlowTrack(crafted(100, {{5}}, 1u << 22)).ok());
  CHECK(!host::decodeFlowTrack(crafted(100, {{5}}, 0x80000000u)).ok());
  CHECK(host::decodeFlowTrack(crafted(100, {{5}}, (1u << 22) - 1)).ok());
  // A tick past the end tick, in the controls and in the checkpoints.
  CHECK(!host::decodeFlowTrack(crafted(3, {{5}})).ok());
  host::FlowTrack past;
  past.endTick = 10;
  past.checkpoints.push_back({11, 1, 0});
  CHECK(!host::decodeFlowTrack(host::encodeFlowTrack(past)).ok());
  past.checkpoints.clear();
  past.changes.push_back({11, held(true)});
  CHECK(!host::decodeFlowTrack(host::encodeFlowTrack(past)).ok());
  // A tick that adds past 64 bits, and a varint that is longer than 64 bits can hold.
  const std::vector<std::uint8_t> huge = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01};   // 2^64 - 1
  CHECK(host::decodeFlowTrack(crafted(UINT64_MAX, {huge})).ok());
  CHECK(!host::decodeFlowTrack(crafted(UINT64_MAX, {huge, {1}})).ok());
  CHECK(!host::decodeFlowTrack(crafted(UINT64_MAX, {{0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x02}})).ok());
  // Out of order: a zero delta after the first.
  CHECK(!host::decodeFlowTrack(crafted(100, {{5}, {0}})).ok());
}

void everyCutAndEveryFlippedByteIsRefused() {
  const std::vector<std::uint8_t> bytes = host::encodeFlowTrack(sample());
  for (std::size_t length = 0; length < bytes.size(); ++length) CHECK(!host::decodeFlowTrack(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(length))).ok());
  for (std::size_t at = 0; at < bytes.size(); ++at) {
    for (const std::uint8_t mask : {std::uint8_t{0x01}, std::uint8_t{0x80}}) {
      std::vector<std::uint8_t> bad = bytes;
      bad[at] ^= mask;
      CHECK(!host::decodeFlowTrack(bad).ok());
    }
  }
}

void theFirstRefusalStays() {
  host::FlowTrackWriter writer;
  writer.refuse("first");
  writer.refuse("second");
  CHECK(writer.track().refusal == "first");
}

// --- The lead-in over a made-up flow: the logo ends after `logoTicks` ticks and leads to the title, which never ends.
class EndsAfter final : public flow::Screen {
 public:
  explicit EndsAfter(int ticks) : ticks_(ticks) {}
  flow::ScreenStatus step(const flow::ScreenInput&, flow::ScreenContext&) override { return ticks_ > 0 && ++n_ >= ticks_ ? flow::ScreenStatus::Done : flow::ScreenStatus::Running; }

 private:
  int ticks_, n_ = 0;
};

constexpr std::uint32_t kRandom = 0x1234;

// The controls the drive gives: Start for two ticks from tick 3.
host::ControlState driveAt(int tick) { return held(tick >= 3 && tick < 5); }

struct MadeFlow {
  explicit MadeFlow(int logoTicks) : logo(logoTicks), title(0) {
    auto made = flow::Flow::make(flow::Screens{.logo = logo, .title = title}, kRandom);
    machine = std::move(made.value);
  }
  EndsAfter logo, title;
  std::unique_ptr<flow::Flow> machine;
};

// Records `steps` ticks of the drive over a flow whose logo lasts `logoTicks`; the track, ended at `steps`.
host::FlowTrack recordedDrive(int logoTicks, int steps) {
  MadeFlow made(logoTicks);
  host::FlowTrackWriter writer;
  host::LeadIn lead(*made.machine, std::nullopt, {}, {}, {}, nullptr, {}, nullptr, &writer);
  for (int tick = 0; tick < steps; ++tick) lead.step(driveAt(tick));
  writer.track().endTick = static_cast<std::uint64_t>(steps);
  return writer.track();
}

// A track as a file holds it: encoded and read again (so a tampered one is a whole file, its sum right).
host::FlowTrack viaFile(const host::FlowTrack& track) {
  const auto back = host::decodeFlowTrack(host::encodeFlowTrack(track));
  CHECK(back.ok());
  return back.ok() ? back.value : host::FlowTrack{};
}

host::LeadIn replaying(MadeFlow& made, const host::FlowTrack& track) { return host::LeadIn(*made.machine, std::nullopt, {}, {}, {}, nullptr, {}, &track, nullptr); }

void theLeadInRecordsTheControlsAndTheChangesOfMode() {
  const host::FlowTrack track = recordedDrive(5, 10);
  CHECK(track.changes.size() == 2 && track.changes[0].tick == 3 && track.changes[0].controls.start && track.changes[1].tick == 5);
  CHECK(track.checkpoints.size() == 1 && track.checkpoints[0].tick == 5 && track.checkpoints[0].mode == static_cast<std::uint8_t>(flow::Mode::Title) && track.checkpoints[0].random == kRandom);
}

void aReplayFeedsTheRecordedControlsAndPasses() {
  const host::FlowTrack track = viaFile(recordedDrive(5, 10));
  MadeFlow made(5);
  host::LeadIn lead = replaying(made, track);
  for (int tick = 0; tick < 10; ++tick) {
    lead.step(std::nullopt);   // (a replay is given nothing: the recording is the controls)
    CHECK(lead.controls().has_value() && *lead.controls() == driveAt(tick));
  }
  CHECK(!lead.failed());
  CHECK(lead.replayUnfinished().empty());
  CHECK(lead.mode() == flow::Mode::Title);
}

void aReplayThatDriftsFailsAtTheTickItDrifted() {
  host::FlowTrack track = recordedDrive(5, 10);
  track.checkpoints[0].tick = 6;   // the recording says the logo ended a tick later
  {
    const host::FlowTrack tampered = viaFile(track);
    MadeFlow made(5);
    host::LeadIn lead = replaying(made, tampered);
    for (int tick = 0; tick < 5; ++tick) lead.step(std::nullopt);
    CHECK(lead.failed() && lead.failure().find("flow tick 5") != std::string::npos && lead.failure().find("diverged") != std::string::npos);
  }
  track.checkpoints[0].tick = 5;
  track.checkpoints[0].random = kRandom + 1;   // or that the library's random state was another
  {
    const host::FlowTrack tampered = viaFile(track);
    MadeFlow made(5);
    host::LeadIn lead = replaying(made, tampered);
    for (int tick = 0; tick < 5; ++tick) lead.step(std::nullopt);
    CHECK(lead.failed() && lead.failure().find("flow tick 5") != std::string::npos);
  }
  {
    const host::FlowTrack late = viaFile(recordedDrive(5, 10));
    MadeFlow made(7);   // a flow whose logo ends two ticks later than the recording's: the expected change does not come
    host::LeadIn lead = replaying(made, late);
    for (int tick = 0; tick < 6; ++tick) lead.step(std::nullopt);
    CHECK(lead.failed() && lead.failure().find("flow tick 6") != std::string::npos && lead.failure().find("has not changed mode") != std::string::npos);
  }
}

void aReplayThatRunsToItsEndMustHaveMetEveryCheckpoint() {
  host::FlowTrack track = recordedDrive(5, 10);
  track.checkpoints.push_back({10, static_cast<std::uint8_t>(flow::Mode::Title), kRandom});   // the recording changed mode at its very last tick; this flow does not
  const host::FlowTrack tampered = viaFile(track);
  MadeFlow made(5);
  host::LeadIn lead = replaying(made, tampered);
  for (int tick = 0; tick < 10; ++tick) lead.step(std::nullopt);
  CHECK(!lead.failed());   // (not failed yet: the tick has not passed)
  CHECK(lead.replayUnfinished().find("1 checkpoints not met") != std::string::npos);
  // A checkpoint at exactly the end tick that is met is no problem.
  const host::FlowTrack atEnd = viaFile(recordedDrive(10, 10));
  MadeFlow ends(10);
  host::LeadIn leadEnds = replaying(ends, atEnd);
  for (int tick = 0; tick < 10; ++tick) leadEnds.step(std::nullopt);
  CHECK(atEnd.checkpoints.size() == 1 && atEnd.checkpoints[0].tick == 10);
  CHECK(!leadEnds.failed() && leadEnds.replayUnfinished().empty());
}

// --- The session's files.
std::filesystem::path scratchRoot() {
  std::random_device entropy;
  const std::filesystem::path root = std::filesystem::temp_directory_path() / ("kamata-flow-session-test-" + std::to_string(entropy()));
  std::filesystem::create_directories(root);
  return root;
}

std::vector<std::uint8_t> bytesOf(const std::string& path) {
  const auto read = host::readFileBytes(path);
  return read.ok() ? read.value : std::vector<std::uint8_t>{};
}

void theSessionKeepsThePlayersCareerAndPlaysOnAScratchCopy() {
  const std::filesystem::path root = scratchRoot();
  const std::string career = (root / "career.kcar").string(), file = (root / "drive.kflw").string();
  const std::vector<std::uint8_t> original = {1, 2, 3, 4, 5};
  CHECK(host::writeFileBytes(career, original).ok());

  host::RaceOptions recording;
  recording.careerFile = career;
  recording.recordFlow = file;
  recording.extraChaseCamera = true;
  auto recorded = host::FlowTrackSession::open(recording);
  CHECK(recorded.ok() && recorded.value->recording() && recorded.value->careerPath() == career);
  recorded.value->writer()->sample(3, held(true));
  CHECK(recorded.value->write(9).ok());
  CHECK(recorded.value->summary().find("1 changes") != std::string::npos);
  recorded.value.reset();

  host::RaceOptions playing;
  playing.playFlow = file;
  playing.careerFile = (root / "somewhere-else.kcar").string();   // (ignored: the recording's career is the replay's)
  std::string scratchFolder;
  {
    auto played = host::FlowTrackSession::open(playing, root);
    CHECK(played.ok() && played.value->playing() && played.value->extraChaseCamera());
    if (!played.ok()) return;
    const std::string copy = played.value->careerPath();
    scratchFolder = std::filesystem::path(copy).parent_path().string();
    CHECK(copy != career && std::filesystem::path(copy).parent_path().parent_path() == root);
    CHECK(bytesOf(copy) == original);
    CHECK(played.value->played()->at(3).start && played.value->limit({}) == std::optional<std::uint64_t>(9));
    CHECK(played.value->limit({4, 7}) == std::optional<std::uint64_t>(7));
    CHECK(host::writeFileBytes(copy, {9, 9}).ok());   // the replay saves to its copy
    CHECK(bytesOf(career) == original);               // the player's own file is as it was
    CHECK(std::filesystem::exists(scratchFolder));
  }
  CHECK(!std::filesystem::exists(scratchFolder));   // the folder goes with the session
  CHECK(bytesOf(career) == original);
  std::filesystem::remove_all(root);
}

void aRecordingThatCannotBeReproducedIsRefusedWithItsReason() {
  const std::filesystem::path root = scratchRoot();
  host::RaceOptions recording;
  recording.recordFlow = (root / "drive.kflw").string();
  auto recorded = host::FlowTrackSession::open(recording);
  CHECK(recorded.ok() && !recorded.value->writer()->track().hasStore);   // a run with no career file has no store
  recorded.value->refuse("the camera changed");
  CHECK(recorded.value->write(4).ok());
  host::RaceOptions playing;
  playing.playFlow = recording.recordFlow;
  const auto refused = host::FlowTrackSession::open(playing, root);
  CHECK(!refused.ok() && refused.error.find("the camera changed") != std::string::npos);
  std::filesystem::remove_all(root);
}

void aRunWithNoStoreReplaysWithNone() {
  const std::filesystem::path root = scratchRoot();
  host::RaceOptions recording;
  recording.recordFlow = (root / "drive.kflw").string();
  auto recorded = host::FlowTrackSession::open(recording);
  CHECK(recorded.ok() && recorded.value->write(4).ok());
  host::RaceOptions playing;
  playing.playFlow = recording.recordFlow;
  playing.careerFile = (root / "career.kcar").string();
  const auto played = host::FlowTrackSession::open(playing, root);
  CHECK(played.ok() && played.value->careerPath().empty());
  std::filesystem::remove_all(root);
}

void theRecordingIsWrittenAgainWhenItsTimeComes() {
  const std::filesystem::path root = scratchRoot();
  host::RaceOptions recording;
  recording.recordFlow = (root / "drive.kflw").string();
  auto session = host::FlowTrackSession::open(recording);
  CHECK(session.ok());
  const std::string file = recording.recordFlow;
  const std::int64_t second = 1'000'000'000;
  CHECK(session.value->writeIfDue(1000 * second, 1).ok() && !std::filesystem::exists(file));        // the first reading is the baseline
  CHECK(session.value->writeIfDue(1060 * second, 2).ok() && !std::filesystem::exists(file));        // a minute: not yet
  CHECK(session.value->writeIfDue(1121 * second, 3).ok() && std::filesystem::exists(file));          // two minutes: written
  const auto written = host::decodeFlowTrack(bytesOf(file));
  CHECK(written.ok() && written.value.endTick == 3);
  std::filesystem::remove_all(root);
}

void theScratchFolderGoesWithItsOwner() {
  const std::filesystem::path root = scratchRoot();
  std::filesystem::path first, second;
  {
    auto a = host::ScratchFolder::make(root);
    auto b = host::ScratchFolder::make(root);
    CHECK(a.ok() && b.ok());
    if (!a.ok() || !b.ok()) return;
    first = a.value->path();
    second = b.value->path();
    CHECK(first != second && std::filesystem::is_directory(first) && std::filesystem::is_directory(second));
  }
  CHECK(!std::filesystem::exists(first) && !std::filesystem::exists(second));
  CHECK(!host::ScratchFolder::make(root / "no" / "such" / "parent").ok());   // making it must succeed: a clear failure, not a path that does not exist
  std::filesystem::remove_all(root);
}

}  // namespace

int main() {
  theWriterKeepsChangesOnly();
  theLookupGivesTheControlsInForceAtATick();
  theFileRoundTrips();
  theFileRefusesWhatIsNotAnIntactTrack();
  everyCutAndEveryFlippedByteIsRefused();
  theFirstRefusalStays();
  theLeadInRecordsTheControlsAndTheChangesOfMode();
  aReplayFeedsTheRecordedControlsAndPasses();
  aReplayThatDriftsFailsAtTheTickItDrifted();
  aReplayThatRunsToItsEndMustHaveMetEveryCheckpoint();
  theSessionKeepsThePlayersCareerAndPlaysOnAScratchCopy();
  aRecordingThatCannotBeReproducedIsRefusedWithItsReason();
  aRunWithNoStoreReplaysWithNone();
  theRecordingIsWrittenAgainWhenItsTimeComes();
  theScratchFolderGoesWithItsOwner();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_flow_track_unit: all checks passed\n");
  return 0;
}

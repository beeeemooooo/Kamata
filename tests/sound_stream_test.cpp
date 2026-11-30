// The streamed slots (src/sim/sound_stream.h, sound_stream_step.h): a clip's run, the silence it ends in, the disc pair's refill with its reads, the prepared and finished callbacks and the
// stage that applies a tick's callbacks. Hand-worked values and the branches; the comparison with the game's own code is `v0_sound_streams`.
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include "check.h"
#include "sim/sim_data.h"
#include "sim/sim_fault.h"
#include "sim/sim_state.h"
#include "sim/sound_channel_stage.h"
#include "sim/sound_stream.h"
#include "sim/sound_stream_callbacks.h"
#include "sim/sound_stream_flow.h"
#include "sim/sound_stream_init.h"
#include "sim/sound_stream_step.h"
#include "sim/state_sound_tables.h"

using namespace kamata::sim;

int g_failures = 0;

namespace {

constexpr std::uint32_t kToken = 0x1B44700;

// Whether `call` is refused by the simulation (a `SimFault`).
template <class Call>
bool refuses(Call&& call) {
  try {
    call();
  } catch (const SimFault&) {
    return true;
  }
  return false;
}

struct Collect {
  std::vector<SoundEvent> events;
  void operator()(const SoundEvent& e) { events.push_back(e); }
};

StreamState openStreams() {
  StreamState s{};
  for (StreamSlot& slot : s.slots) {
    slot.open = 1;
    slot.base = kToken;
    slot.length = 1;
    slot.repeat = 1;
    slot.stride = 0x100;
  }
  return s;
}

void aClipRunsItsPagesAndEndsInSilence() {
  StreamState s = openStreams();
  Collect out;
  CHECK(restartClip(s, 2, 0x1A59F00, 3, out));
  CHECK(out.events.size() == 1 && std::get<StreamClip>(out.events[0]).slot == 2 && std::get<StreamClip>(out.events[0]).clip == 0x1A59F00 && std::get<StreamClip>(out.events[0]).pages == 3);
  out.events.clear();
  const auto noRead = [](const ReadRequest&) {};
  // each refill sends the page at base + position * stride and counts the position; the end is found on the refill after the last page
  for (std::uint32_t page = 0; page < 3; ++page) {
    refillStreams(s, 0b100, kToken, out, noRead);
    CHECK(s.sent[2] == 0x1A59F00 + 0x100 * page && s.slots[2].position == static_cast<std::int16_t>(page + 1) && out.events.empty());
  }
  refillStreams(s, 0b100, kToken, out, noRead);
  CHECK(out.events.size() == 1 && std::holds_alternative<StreamStop>(out.events[0]) && s.sent[2] == kToken && s.slots[2].base == kToken && s.slots[2].repeat == 1 && s.slots[2].length == 1);
  out.events.clear();
  refillStreams(s, 0b100, kToken, out, noRead);  // the silence repeats and says nothing more
  CHECK(out.events.empty() && s.sent[2] == kToken);
  // the state byte follows where the driver was last pointed: silent once the silence block has been sent
  refillStreams(s, 0b100, kToken, out, noRead);
  CHECK(s.slots[2].state == kStreamSilent);
}

void aClosedSlotIsLeftAndStoppingGoesToSilence() {
  StreamState s = openStreams();
  s.slots[1].open = 0;
  Collect out;
  CHECK(!restartClip(s, 1, 5, 6, out) && out.events.empty() && s.slots[1].base == kToken);
  s.slots[2].base = 0x1234;
  CHECK(silenceSlot(s, 2, kToken, out) && s.slots[2].base == kToken && s.slots[2].position == 0 && out.events.size() == 1);
  CHECK(!silenceSlot(s, 1, kToken, out) && out.events.size() == 1);
}

// A clip from the game's memory (0x2986F0): the slot plays its buffer's 16 pages, the pages crossing a half set the flag the seam (0x2971F8) takes the next block for, and the last block
// makes the clip an ordinary one that ends in silence.
void aMemoryClipTakesItsBlocksAtTheSeam() {
  StreamState s = openStreams();
  s.slots[2].buffer = 0x2000;
  Collect out;
  s.slots[1].open = 0;
  CHECK(!restartMemoryClip(s, 1, 0x100000, 3, out) && out.events.empty());
  CHECK(restartMemoryClip(s, 2, 0x100000, 3, out));
  CHECK(out.events.size() == 1 && std::get<StreamMemoryClip>(out.events[0]).slot == 2 && std::get<StreamMemoryClip>(out.events[0]).place == 0x100000 &&
        std::get<StreamMemoryClip>(out.events[0]).blocks == 3);
  const StreamSlot& slot = s.slots[2];
  CHECK(slot.memoryClip == 1 && slot.base == 0x2000 && slot.length == 16 && slot.blocksLoaded == 2 && slot.blocks == 3 && slot.repeat == 0 && slot.half == 0 && slot.clipPlace == 0x100000);
  const auto noRead = [](const ReadRequest&) {};
  for (int page = 0; page < 8; ++page) refillStreams(s, 0b100, kToken, out, noRead);
  CHECK(slot.changed == 0);  // the first half is not yet played
  refillStreams(s, 0b100, kToken, out, noRead);
  CHECK(slot.changed == 1 && slot.state == kStreamPlaying);
  runMemoryClipSeam(s);  // the third and last block: the count starts over and the clip stops being a memory clip
  CHECK(slot.blocksLoaded == 0 && slot.memoryClip == 0 && slot.half == 1 && slot.changed == 0);
  CHECK(out.events.size() == 1);  // the callbacks made no event of their own: the clip is still playing
}

void theDiscPairReadsTheOtherHalfAndWraps() {
  StreamState s = openStreams();
  StreamSlot& d = s.slots[0];
  d.disc = 1;
  d.run = 1;
  d.bufferBase = 0x1A0D700;
  d.startStride = 0x200;
  d.phaseLength = 8;
  d.phase = 0;
  d.bufferPages = 4;
  d.cursor = 6;
  d.end = 8;
  d.loopTo = 1;
  d.readStart = 100;
  s.discRead = {1, 1};
  std::vector<ReadRequest> reads;
  Collect out;
  refillStreams(s, 0b001, kToken, out, [&](const ReadRequest& r) { reads.push_back(r); });
  // the half being played is 0, so the other (1) is read: 2 sectors up to the end, then the loop's start for the rest
  CHECK(reads.size() == 2 && reads[0].half == 1 && reads[0].sector == 106 && reads[0].pages == 2 && reads[0].offsetPages == 4);
  CHECK(reads[1].half == 1 && reads[1].sector == 101 && reads[1].pages == 2 && reads[1].offsetPages == 6 && d.cursor == 3);
  CHECK(s.discRead[1] == -1 && s.discRead[0] == 1);  // the half's read is under way
  CHECK(d.base == 0x1A0D700 && d.stride == 0x200 && d.repeat == 1 && d.phase == 1 && s.sent[0] == 0x1A0D700);
  // the disc's callback completes the reads that were under way, and only those
  completeDiscReads(s);
  CHECK(s.discRead[1] == 1);
  // a half that is not ready leaves the slot on the silence block
  s.discRead = {-1, 1};
  d.readHalf = 0;
  refillStreams(s, 0b001, kToken, out, [&](const ReadRequest&) { reads.push_back({}); });
  CHECK(d.base == kToken && s.sent[0] == kToken && reads.size() == 2);
}

void preparedAndFinishedCallbacks() {
  StreamState s = openStreams();
  Collect out;
  const auto noRead = [](const ReadRequest&) {};
  s.slots[0].base = 0x1111;  // a slot that points at pages is playing, one that points at silence is silent
  s.slots[0].repeat = 1;
  prepareStreams(s, 0b101, kToken, out, noRead);
  CHECK(s.slots[0].state == kStreamPlaying && s.slots[2].state == kStreamSilent);
  s.slots[1].open = 0;
  bool refused = false;
  try {
    prepareStreams(s, 0b010, kToken, out, noRead);
  } catch (const SimFault&) {
    refused = true;
  }
  CHECK(refused);
  std::vector<std::int32_t> released;
  finishStreams(s, 0b111, [&](std::int32_t voice) { released.push_back(voice); });
  CHECK(released == std::vector<std::int32_t>({45, 47}));  // the closed slot is passed over, slot 2 comes first
  CHECK(s.slots[0].open == 0 && s.slots[0].state == kStreamClosed && s.slots[2].state == kStreamClosed);
}

// The tick's report, by meaning: the slots that were prepared, the pages each consumed and the slots that finished, applied in the fixed order (prepared, pages round by round, finished).
void theStageAppliesATicksProgressInAFixedOrder() {
  auto state = std::make_unique<SimState>();
  SimData data;
  data.sound.enabled = true;
  state->sound.globals.channelToken = kToken;
  state->sound.streams = openStreams();
  restartClip(state->sound.streams, 2, 0x900, 1, [](const SoundEvent&) {});
  StreamProgress progress;
  progress.pagesPlayed = {0, 0, 2};  // slot 2 consumed two pages: the clip of one page ran out on the second
  progress.finishedMask = 0b001;
  state->sound.streams.discRead = {-1, 1};
  Events events;
  state->sound.voices[47].key = 1;
  stepSoundStreams(*state, data, progress, events);
  CHECK(events.sound.size() == 1 && std::holds_alternative<StreamStop>(events.sound[0]));
  CHECK(state->sound.streams.slots[0].open == 0 && state->sound.voices[47].key == 2 && state->sound.voices[47].updateBits == 0);
  CHECK(state->sound.streams.discRead[0] == 1);  // the stream source does not block: the read that was under way is done by the first step that reads it

  // the order: a slot prepared and finished in one tick is prepared first (the prepare refuses a closed slot, so it must come before the close)
  auto second = std::make_unique<SimState>();
  second->sound.globals.channelToken = kToken;
  second->sound.streams = openStreams();
  StreamProgress both;
  both.preparedMask = 0b010;
  both.finishedMask = 0b010;
  Events none;
  stepSoundStreams(*second, data, both, none);
  CHECK(second->sound.streams.slots[1].open == 0 && second->sound.streams.slots[1].state == kStreamClosed);
  // and the pages are taken round by round: two pages of slot 1 and one of slot 0 make the rounds {0, 1} and {1}
  auto rounds = std::make_unique<SimState>();
  rounds->sound.globals.channelToken = kToken;
  rounds->sound.streams = openStreams();
  StreamProgress pages;
  pages.pagesPlayed = {1, 2, 0};
  rounds->sound.streams.slots[0].length = 5;
  rounds->sound.streams.slots[1].length = 5;
  stepSoundStreams(*rounds, data, pages, none);
  CHECK(rounds->sound.streams.slots[0].position == 1 && rounds->sound.streams.slots[1].position == 2 && rounds->sound.streams.slots[2].position == 0);

  SimData noTable;  // no table of sounds: nothing happens
  Events silent;
  stepSoundStreams(*state, noTable, progress, silent);
  CHECK(silent.sound.empty());
  StreamProgress beyond;
  beyond.preparedMask = 0b1000;
  StreamProgress tooMany;
  tooMany.pagesPlayed = {0, 17, 0};
  for (const StreamProgress& bad : {beyond, tooMany}) {
    CHECK(refuses([&] { stepSoundStreams(*state, data, bad, silent); }));
  }
}

// The run's start (ours, D671): the slots open and silent, the voices locked, the announcer's restart and the flow's start of the music then work, and the free run's first events are made.
void aRunStartsWithTheSlotsOpenAndTheVoicesLocked() {
  auto state = std::make_unique<SimState>();
  SimData data;
  data.sound.enabled = true;
  data.sound.streams.assign(41, StreamExtent{0x100, 0x20});
  data.sound.streamOptions.cueLevel = 0x7D00;
  state->sound.ramps[1].mutes = 1;
  StateSoundTables tables(state->sound, data.sound);
  openStreams(tables, data.sound.streamOptions);
  const StreamState& streams = state->sound.streams;
  for (std::size_t s = 0; s < kStreamSlotCount; ++s) {
    CHECK(streams.slots[s].open == 1 && streams.slots[s].base == kSilenceToken && streams.slots[s].repeat == 1 && streams.sent[s] == kSilenceToken);
    const SoundVoice& v = state->sound.voices[static_cast<std::size_t>(kStreamFirstVoice) - s];
    CHECK(v.locked == 1 && v.panMode == 1 && v.slot == 0 && v.key == 0 && v.updateBits == 0);
  }
  // the left and right of the music take the ramp 2 and no level, the announcer's slot the ramp 1 (muted here: its given levels are zero) and the full level
  const SoundVoice& announcer = state->sound.voices[45];
  CHECK(state->sound.voices[47].ramp == 2 && state->sound.voices[47].targetLeft == 0 && announcer.ramp == 1 && announcer.targetLeft == 0x3FFF && announcer.givenLeft == 0);
  CHECK(state->sound.globals.currentChannel == 2 && state->sound.globals.channelToken == kSilenceToken && state->sound.reverbs[1].voicesOff == (7u << 21));
  // the announcer's clip is taken by the open slot, and the flow's start finds the buffer
  std::vector<SoundEvent> events;
  const auto sink = [&](const SoundEvent& e) { events.push_back(e); };
  applyChannelCall(tables, ChannelRestart{ChannelRestart::Source::SoundMemory, 2, 7, 12}, sink);
  CHECK(events.size() == 1 && std::get<StreamClip>(events[0]).clip == 7 && std::get<StreamClip>(events[0]).pages == 12);
  events.clear();
  startMusicStream(tables, data.sound.streams, 0x26, true, [](std::uint32_t) { return std::uint16_t{0}; }, sink);
  CHECK(events.size() == 1 && std::get<StreamDiscStart>(events[0]).entry == 0x25 && !std::get<StreamDiscStart>(events[0]).running && streams.streamId == 0x26);
}

// The stop-all of a set-up (sound_voice_stop.h): on the state a set-up starts from it keys off every voice (the masks are all ones, not zero) but there is nothing to tell the driver: no voice
// is keyed on. A voice keyed on, or a stream voice held by a handle, is refused, and a refused opening writes nothing.
void aSetUpStopsAFreshStateAndRefusesAnythingElse() {
  auto state = std::make_unique<SimState>();
  SimData data;
  data.sound.enabled = true;
  StateSoundTables tables(state->sound, data.sound);
  const SilencedVoices masks = unlockedVoiceMasks(tables);
  CHECK(masks.keyOffMasks[0] == 0xFFFFFFu && masks.keyOffMasks[1] == 0xFFFFFFu);
  for (const SoundVoice& v : state->sound.voices) CHECK(v.key == 0);  // nothing is on: the key-offs the game asks would stop nothing
  openStreams(tables, data.sound.streamOptions);
  const SilencedVoices after = unlockedVoiceMasks(tables);
  CHECK(after.keyOffMasks[0] == 0xFFFFFFu && after.keyOffMasks[1] == 0xFFFFFFu >> 3);  // the three stream voices (45 to 47) are locked now
  {
    auto keyed = std::make_unique<SimState>();
    keyed->sound.voices[3].key = kKeyOn;
    StateSoundTables keyedTables(keyed->sound, data.sound);
    CHECK(refuses([&] { openStreams(keyedTables, data.sound.streamOptions); }));
  }
  {
    auto held = std::make_unique<SimState>();
    held->sound.voices[47].owner = 1;
    StateSoundTables heldTables(held->sound, data.sound);
    CHECK(refuses([&] { static_cast<void>(openStreamSlot(heldTables, 0, 0, kMusicOpenRamp)); }));
    CHECK(held->sound.streams.slots[0].open == 0);  // the refusal came before the record was written
  }
}

}  // namespace

int main() {
  aClipRunsItsPagesAndEndsInSilence();
  aClosedSlotIsLeftAndStoppingGoesToSilence();
  aMemoryClipTakesItsBlocksAtTheSeam();
  theDiscPairReadsTheOtherHalfAndWraps();
  preparedAndFinishedCallbacks();
  theStageAppliesATicksProgressInAFixedOrder();
  aRunStartsWithTheSlotsOpenAndTheVoicesLocked();
  aSetUpStopsAFreshStateAndRefusesAnythingElse();
  std::printf(g_failures ? "%d check(s) failed\n" : "sound stream tests passed\n", g_failures);
  return g_failures ? 1 : 0;
}

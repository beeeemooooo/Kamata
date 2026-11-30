// The ring between the tick loop and the audio device (src/host/audio_ring.*, docs/behaviour/audio-host.md 5): priming, wrap-around, a read that takes part of a block, a prime above the
// capacity, an odd count of samples, the counters, and a short run with a producer thread and a consumer thread that must see every frame once and in order. No device.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

#include "check.h"
#include "host/audio_ring.h"

using namespace kamata;
using namespace kamata::host;

int g_failures = 0;

namespace {

// `frames` frames starting at the value `first`: left is the value, right its negative.
std::vector<std::int16_t> frames(std::int16_t first, int count) {
  std::vector<std::int16_t> out;
  for (int i = 0; i < count; ++i) {
    out.push_back(static_cast<std::int16_t>(first + i));
    out.push_back(static_cast<std::int16_t>(-(first + i)));
  }
  return out;
}

void theRingWaitsToBePrimedThenCountsUnderrunsAndOverruns() {
  AudioRing ring(8, 6);   // eight frames of room, the device starts at six
  std::vector<std::int16_t> out(4 * 2);
  CHECK(ring.write(frames(1, 4)));
  CHECK(ring.read(out) == 0 && ring.underruns() == 0);   // not primed: silence, and not an underrun
  CHECK(ring.queuedFrames() == 4);
  CHECK(ring.write(frames(5, 4)));                        // eight queued: primed, and full
  CHECK(!ring.write(frames(9, 4)) && ring.overruns() == 1);   // no room: the block is dropped, counted
  CHECK(ring.read(out) == 4 && out[0] == 1 && out[1] == -1 && out[6] == 4);
  CHECK(ring.read(out) == 4 && out[0] == 5);
  CHECK(ring.read(out) == 0 && ring.underruns() == 1);    // primed and empty: silence, counted
  for (const std::int16_t s : out) CHECK(s == 0);
}

void aReadThatIsLongerThanWhatIsThereGetsTheRestAsSilence() {
  AudioRing ring(8, 1);
  CHECK(ring.write(frames(1, 3)));
  std::vector<std::int16_t> out(6 * 2, 7);
  CHECK(ring.read(out) == 3 && ring.underruns() == 1);
  CHECK(out[4] == 3 && out[5] == -3 && out[6] == 0 && out[11] == 0);   // three frames, then silence
}

void theRingWrapsAround() {
  AudioRing ring(8, 1);
  std::vector<std::int16_t> out(5 * 2);
  std::int16_t next = 1, expect = 1;
  for (int round = 0; round < 6; ++round) {   // five frames in and out of a ring of eight: the indices pass the end several times
    CHECK(ring.write(frames(next, 5)));
    next = static_cast<std::int16_t>(next + 5);
    CHECK(ring.read(out) == 5);
    for (int i = 0; i < 5; ++i) CHECK(out[static_cast<std::size_t>(i) * 2] == expect + i);
    expect = static_cast<std::int16_t>(expect + 5);
  }
  CHECK(ring.overruns() == 0 && ring.underruns() == 0);
}

void aPrimeAboveTheCapacityIsTheCapacity() {
  AudioRing ring(8, 1000);
  std::vector<std::int16_t> out(2);
  CHECK(ring.write(frames(1, 8)));   // full: it is primed, or the ring would never play
  CHECK(ring.read(out) == 1 && out[0] == 1);
}

void halfAFrameIsRefused() {
  AudioRing ring(8, 1);
  const std::vector<std::int16_t> odd = {1, 2, 3};
  CHECK(!ring.write(odd) && ring.overruns() == 0 && ring.queuedFrames() == 0);
  CHECK(ring.write(frames(1, 2)));
  std::vector<std::int16_t> out(5, 9);   // two and a half frames asked: two real, the odd sample silent
  CHECK(ring.read(out) == 2 && out[4] == 0);
}

void aProducerAndAConsumerSeeEveryFrameOnceInOrder() {
  constexpr int kBlocks = 2000, kBlockFrames = 37;   // odd sizes against the ring's 256: blocks straddle the end
  AudioRing ring(256, 1);
  std::atomic<bool> producerDone{false};
  std::thread producer([&] {
    std::int32_t next = 0;
    for (int b = 0; b < kBlocks; ++b) {
      std::vector<std::int16_t> block;
      for (int i = 0; i < kBlockFrames; ++i, ++next) {
        block.push_back(static_cast<std::int16_t>(next & 0x7FFF));
        block.push_back(static_cast<std::int16_t>(~next & 0x7FFF));
      }
      while (!ring.write(block)) std::this_thread::yield();   // a full ring is waited out here, not dropped: the test is of the order
    }
    producerDone = true;
  });
  std::int32_t expected = 0;
  bool inOrder = true;
  std::vector<std::int16_t> out(50 * 2);
  while (expected < kBlocks * kBlockFrames) {
    const std::uint32_t got = ring.read(out);
    for (std::uint32_t i = 0; i < got; ++i, ++expected)
      inOrder = inOrder && out[i * 2] == (expected & 0x7FFF) && out[i * 2 + 1] == (~expected & 0x7FFF);
    if (got == 0 && producerDone.load() && ring.queuedFrames() == 0) break;
    if (got == 0) std::this_thread::yield();
  }
  producer.join();
  CHECK(inOrder);
  CHECK(expected == kBlocks * kBlockFrames);
}

}  // namespace

int main() {
  theRingWaitsToBePrimedThenCountsUnderrunsAndOverruns();
  aReadThatIsLongerThanWhatIsThereGetsTheRestAsSilence();
  theRingWrapsAround();
  aPrimeAboveTheCapacityIsTheCapacity();
  halfAFrameIsRefused();
  aProducerAndAConsumerSeeEveryFrameOnceInOrder();
  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("host_audio_ring: all checks passed\n");
  return 0;
}

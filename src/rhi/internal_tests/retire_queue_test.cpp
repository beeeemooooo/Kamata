// The retire queue on the CPU, with no device (register row D09): an object a submitted list may still use is kept until the GPU is past its fence value; a big batch
// is parked rather than released at once; parked objects are released by the budget, by waits and by clear(); retire() and stats() from other threads are safe next to
// collect(); an object is destroyed outside the lock (its destructor may retire again). The budget fields' lock has no automated detector: there is no thread sanitiser here.
// It lives under src/rhi because it includes the RHI's private header.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>
#include <chrono>
#include <vector>

#include "rhi/retire_queue.h"

// Not tests/check.h: nothing under src/ includes the test layer (cmake/CheckLayering.cmake).
int g_failures = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);   \
      ++g_failures;                                                 \
    }                                                               \
  } while (0)

namespace {

using namespace kamata::rhi;

std::atomic<int> g_alive{0};
std::atomic<std::uint64_t> g_done{0};   // the fence value the GPU is past, as the test last told the queue
std::atomic<int> g_early{0};            // objects destroyed before the GPU was past their tag

// An object that counts how many are alive, and can say that an owner outside the queue still holds its API object (`shared()`).
class Counted final : public Object {
 public:
  explicit Counted(bool sharedElsewhere = false, std::uint64_t tag = 0, Kind kind = Kind::Other) : shared_(sharedElsewhere), tag_(tag), kind_(kind) { ++g_alive; }
  ~Counted() override {
    if (tag_ > g_done) ++g_early;  // a tag above what the queue was told is a release too early (tag 0: no tag, never early)
    --g_alive;
  }
  Kind kind() const override { return kind_; }
  bool shared() const override { return shared_; }

 private:
  bool shared_;
  std::uint64_t tag_;
  Kind kind_;
};

// An object whose destructor retires a Counted into the queue: destroyed under the queue's lock, that would deadlock (or abort), so the test hangs or dies and
// ctest's timeout fails it, if a release is ever moved inside the lock.
class Reentrant final : public Object {
 public:
  explicit Reentrant(RetireQueue& queue) : queue_(queue) { ++g_alive; }
  ~Reentrant() override {
    queue_.retire(std::make_shared<Counted>(), 0);
    --g_alive;
  }
  Kind kind() const override { return Kind::Other; }

 private:
  RetireQueue& queue_;
};

// collect() told that the GPU is past `value`: the test records it first, so that an object released early is seen by its destructor.
void collectAt(RetireQueue& queue, std::uint64_t value) {
  g_done = value;
  queue.collect(value);
}
// clear() destroys whatever its tag: nothing is early then.
void clearAll(RetireQueue& queue) {
  g_done = ~std::uint64_t{0};
  queue.clear();
}

void retireMany(RetireQueue& queue, int count, std::uint64_t tag) {
  for (int i = 0; i < count; ++i) queue.retire(std::make_shared<Counted>(false, tag), tag);
}

// An object is kept until the GPU is past its tag, and then released (a small batch is released at once).
void testKeptUntilGpuPast() {
  RetireQueue queue(0.0);
  retireMany(queue, 3, 10);
  CHECK(g_alive == 3 && queue.stats().waiting == 3);
  collectAt(queue, 9);
  CHECK(g_alive == 3);
  collectAt(queue, 10);
  CHECK(g_alive == 0 && queue.stats().waiting == 0 && queue.stats().parked == 0);
}

// A buffer, a texture or a pipeline is parked even in a small batch (its release is the driver's free: a scene upload's staging is a few dozen big buffers, a scene's pipelines are dozens),
// a shared one is not, and the other kinds of a small batch are released at once.
void testKindsParkedInSmallBatch() {
  RetireQueue queue(0.0);
  std::vector<std::shared_ptr<Counted>> keptElsewhere;
  keptElsewhere.push_back(std::make_shared<Counted>(false, 1, Object::Kind::Buffer));
  queue.retire(keptElsewhere.back(), 1);   // a second owner: dropped with the batch, never parked
  queue.retire(std::make_shared<Counted>(false, 1, Object::Kind::Buffer), 1);
  queue.retire(std::make_shared<Counted>(false, 1, Object::Kind::Texture), 1);
  queue.retire(std::make_shared<Counted>(true, 1, Object::Kind::Buffer), 1);   // its API object is held by another owner: dropped
  queue.retire(std::make_shared<Counted>(false, 1, Object::Kind::Pipeline), 1);
  queue.retire(std::make_shared<Counted>(false, 1, Object::Kind::DescriptorSet), 1);
  CHECK(g_alive == 6);
  collectAt(queue, 1);
  CHECK(queue.stats().parked == 3);    // the buffer, the texture and the pipeline that nothing else holds
  CHECK(g_alive == 4);                 // them, and the first buffer its other owner holds
  queue.releaseWhile([] { return true; });
  CHECK(queue.stats().parked == 0 && g_alive == 1);
  keptElsewhere.clear();
  CHECK(g_alive == 0);
}

// Tags are released in order: what the GPU is past goes, the rest stays.
void testTagsReleasedInOrder() {
  RetireQueue queue(0.0);
  retireMany(queue, 2, 5);
  retireMany(queue, 2, 8);
  collectAt(queue, 5);
  CHECK(g_alive == 2 && queue.stats().waiting == 2);
  clearAll(queue);
  CHECK(g_alive == 0 && queue.stats().waiting == 0);
}

// A batch of 64 or more is not released at once: the last references are parked (the driver's free is the cost), the references something else shares are just
// dropped. With no budget (parkedMs 0) nothing leaves the parked set until a wait or clear().
void testBigBatchParked() {
  RetireQueue queue(0.0);
  std::vector<std::shared_ptr<Counted>> keptElsewhere;
  for (int i = 0; i < 4; ++i) {
    keptElsewhere.push_back(std::make_shared<Counted>());
    queue.retire(keptElsewhere.back(), 1);
  }
  retireMany(queue, 76, 1);
  CHECK(g_alive == 80);
  collectAt(queue, 1);
  CHECK(queue.stats().parked == 76);   // the 76 sole references
  CHECK(g_alive == 80);                // the four are held by their other owner, the 76 by the parked set
  collectAt(queue, 2);
  CHECK(queue.stats().parked == 76 && queue.stats().parkedReleased == 0);

  // A wait releases one at a time while the GPU is still short, and stops when it is not.
  int budget = 10;
  queue.releaseWhile([&] { return budget-- > 0; });
  CHECK(queue.stats().parked == 66 && queue.stats().parkedReleased == 10 && queue.stats().parkedInWaits == 10);
  CHECK(g_alive == 70);
  queue.releaseWhile([] { return true; });  // everything: the loop ends when nothing is parked
  CHECK(queue.stats().parked == 0 && g_alive == 4);
  keptElsewhere.clear();
  CHECK(g_alive == 0);
}

// An object whose API object another owner still holds (`shared()`) is never parked, even as a sole reference: it is dropped with the batch.
void testSharedNeverParked() {
  RetireQueue queue(0.0);
  for (int i = 0; i < 70; ++i) queue.retire(std::make_shared<Counted>(true), 1);
  collectAt(queue, 1);
  CHECK(queue.stats().parked == 0 && g_alive == 0);
}

// With a budget the parked objects are released by collect() as wall time accrues the budget: a generous one (a second per interval) drains the set in a few calls
// spaced by a millisecond, with a deadline so that a slow machine fails clearly instead of flaking.
void testBudgetDrainsParkedSet() {
  RetireQueue queue(1000.0);
  retireMany(queue, 70, 1);
  collectAt(queue, 1);
  CHECK(queue.stats().parked == 70);
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (queue.stats().parked > 0 && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
    collectAt(queue, 2);
  }
  CHECK(queue.stats().parked == 0 && queue.stats().parkedFallbacks > 0 && g_alive == 0);
}

// No budget (0) never releases by collect(): the set is kept however long it waits.
void testNoBudgetKeepsParkedSet() {
  RetireQueue queue(0.0);
  retireMany(queue, 70, 1);
  collectAt(queue, 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(5));
  collectAt(queue, 2);
  CHECK(queue.stats().parked == 70 && queue.stats().parkedReleased == 0);
  clearAll(queue);
}

// A destructor that retires again does not deadlock: in a small batch released by collect(), in the parked set released by a wait, and by clear().
void testReentrantDestructor() {
  RetireQueue queue(0.0);
  queue.retire(std::make_shared<Reentrant>(queue), 1);
  collectAt(queue, 1);
  CHECK(queue.stats().waiting == 1);  // the retire made by the destructor
  clearAll(queue);
  for (int i = 0; i < 70; ++i) queue.retire(std::make_shared<Reentrant>(queue), 1);
  collectAt(queue, 1);
  CHECK(queue.stats().parked == 70);
  queue.releaseWhile([] { return true; });
  CHECK(queue.stats().waiting == 70);
  queue.retire(std::make_shared<Reentrant>(queue), 9);
  clearAll(queue);
  CHECK(queue.stats().waiting == 1);  // clear() destroyed the Reentrant outside the lock: its destructor retired one more
  clearAll(queue);
  CHECK(g_alive == 0);
}

// clear() destroys everything, retired and parked, whatever its tag.
void testClearDestroysAll() {
  RetireQueue queue(0.0);
  retireMany(queue, 70, 1);
  collectAt(queue, 1);
  retireMany(queue, 5, 100);
  CHECK(g_alive == 75);
  clearAll(queue);
  CHECK(g_alive == 0 && queue.stats().waiting == 0 && queue.stats().parked == 0);
}

// retire() from other threads, and stats() from another, while the submit thread collects: nothing is lost and nothing is released twice. (This does not
// show that the budget fields are locked: they are touched by collect() alone, on this thread.)
void testThreadsRetireWhileCollecting() {
  RetireQueue queue(0.5);
  constexpr int kThreads = 4, kEach = 500;
  std::atomic<std::uint64_t> tag{1};
  std::vector<std::thread> threads;
  for (int t = 0; t < kThreads; ++t)
    threads.emplace_back([&] {
      for (int i = 0; i < kEach; ++i) {
        const std::uint64_t t = tag.load();
        queue.retire(std::make_shared<Counted>(false, t), t);
      }
    });
  std::atomic<bool> reading{true};
  std::thread reader([&] {
    while (reading) (void)queue.stats();
  });
  for (int i = 0; i < 200; ++i) collectAt(queue, tag.fetch_add(1));
  for (std::thread& thread : threads) thread.join();
  reading = false;
  reader.join();
  // Every object is either still waiting or parked: none was lost (all are sole references), and none has been destroyed before the GPU was past its tag.
  CHECK(g_alive == static_cast<int>(queue.stats().waiting + queue.stats().parked));
  CHECK(g_early == 0);
  collectAt(queue, 1'000'000);
  queue.releaseWhile([] { return true; });
  clearAll(queue);
  CHECK(g_alive == 0 && g_early == 0);
}

}  // namespace

int main() {
  testKeptUntilGpuPast();
  testKindsParkedInSmallBatch();
  testTagsReleasedInOrder();
  testBigBatchParked();
  testSharedNeverParked();
  testBudgetDrainsParkedSet();
  testNoBudgetKeepsParkedSet();
  testReentrantDestructor();
  testClearDestroysAll();
  testThreadsRetireWhileCollecting();

  if (g_failures != 0) {
    std::printf("%d check(s) failed\n", g_failures);
    return 1;
  }
  std::printf("rhi_retire_queue_unit: ok\n");
  return 0;
}

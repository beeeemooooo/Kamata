// The tick's tail worker (src/host/tail_worker.h; K10 deck pacing): a job runs on a thread of its own and `wait` returns after it, jobs run in submission order and never overlap, a job's exception is thrown
// by the next `wait` (once) or by the `submit` that waits for it, an idle `wait` costs nothing, and the destructor lets the running job end. No disc, no device.
#include <atomic>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "check.h"
#include "host/tail_worker.h"

using namespace kamata::host;

int g_failures = 0;

namespace {

void aJobRunsOnAnotherThreadAndWaitJoinsIt() {
  TailWorker worker;
  worker.wait();   // idle: nothing to wait for, no thread made
  std::thread::id ran;
  bool done = false;
  worker.submit([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    ran = std::this_thread::get_id();
    done = true;
  });
  worker.wait();
  CHECK(done && ran != std::this_thread::get_id());   // (`done` is the worker's write, read after `wait`: the hand-over orders it)
  worker.wait();
}

void jobsRunInOrderAndNeverOverlap() {
  TailWorker worker;
  std::vector<int> order;
  std::atomic<int> inside{0};
  bool overlapped = false;
  for (int i = 0; i < 50; ++i)
    worker.submit([&, i] {
      if (inside.fetch_add(1) != 0) overlapped = true;
      order.push_back(i);   // no lock: a second job at the same time would be a race the sanitiser reports
      inside.fetch_sub(1);
    });
  worker.wait();
  CHECK(!overlapped && order.size() == 50);
  for (int i = 0; i < 50 && i < static_cast<int>(order.size()); ++i) CHECK(order[static_cast<std::size_t>(i)] == i);
}

void aFailureReachesTheWaitingThreadOnce() {
  TailWorker worker;
  worker.submit([] { throw std::runtime_error("the tail failed"); });
  std::string heard;
  try {
    worker.wait();
  } catch (const std::runtime_error& error) {
    heard = error.what();
  }
  CHECK(heard == "the tail failed");
  worker.wait();   // delivered once
  bool ran = false;
  worker.submit([&] { ran = true; });   // the worker goes on after a failure
  worker.wait();
  CHECK(ran);
}

void submitThrowsThePreviousFailureAndStartsNothing() {
  TailWorker worker;
  worker.submit([] { throw std::runtime_error("first"); });
  bool second = false, thrown = false;
  try {
    worker.submit([&] { second = true; });
  } catch (const std::runtime_error&) {
    thrown = true;
  }
  worker.wait();
  CHECK(thrown && !second);
}

void theDestructorLetsTheRunningJobEnd() {
  bool done = false;
  {
    TailWorker worker;
    worker.submit([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
      done = true;
    });
  }
  CHECK(done);
  {
    TailWorker failing;   // a failure nobody waited for is dropped, not thrown from the destructor
    failing.submit([] { throw std::runtime_error("dropped"); });
  }
  CHECK(true);
}

}  // namespace

int main() {
  aJobRunsOnAnotherThreadAndWaitJoinsIt();
  jobsRunInOrderAndNeverOverlap();
  aFailureReachesTheWaitingThreadOnce();
  submitThrowsThePreviousFailureAndStartsNothing();
  theDestructorLetsTheRunningJobEnd();
  if (g_failures != 0) std::printf("%d check(s) failed\n", g_failures);
  return g_failures == 0 ? 0 : 1;
}

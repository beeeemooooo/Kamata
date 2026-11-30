#include "car_io.h"
#include "course_globals.h"
#include "search_map.h"
#include "segment_record.h"
#include "sim/segment_stage.h"

namespace kamata::v1 {

namespace {

// 0x20E8F0 on the search record the change keeps in the work record (the callee: the records in flight are stored before it and read after it,
// simstate.md 7.3). It leaves the segment found in the record; a callee that trapped (the point is in no segment) leaves the sentinel the adapter
// put there, and the stage then stops.
class SearchCallee {
 public:
  SearchCallee(Call& call, CarInFlight& car, SearchInFlight& search) : call_(call), car_(car), search_(search) {}
  std::optional<std::int32_t> operator()() {
    search_.record().found = kNotFound;
    car_.flush();
    search_.flush();
    call_.setArgument(0, search_.address());
    call_.call(0x20E8F0);
    search_.reload();
    car_.reload();
    if (search_.record().found == kNotFound) return std::nullopt;
    return call_.result();
  }

 private:
  static constexpr std::int32_t kNotFound = -1;  // a segment is a number from 0
  Call& call_;
  CarInFlight& car_;
  SearchInFlight& search_;
};

}  // namespace

// sim::stepCarSegment on the car in a0 and the search record at +0xB50 of the work record the global at gp - 0x5928 points at (the field maps:
// car_map.h, search_map.h). The globals are course_globals.h's. The original reads them after the search; the search is a leaf that writes only its
// record, so reading them first changes nothing.
void thunk_20c358(Call& call) {
  CarInFlight car(call, call.argument(0));
  SearchInFlight search(call, globals::scratchAddress(call) + search::kInWorkRecord);
  if (rangesOverlap(call.argument(0), kCarBlockBytes, search.address(), search::kBlockBytes)) {
    call.trap("the car and the search record overlap: a stage would see two copies of the same bytes");
    return;
  }
  SearchCallee runSearch(call, car, search);
  const bool done = sim::stepCarSegment(
      car.car(), search.record(), globals::segmentChangeWorld(call),
      [&](std::int32_t index) { return segmentLengthWord(call, static_cast<std::uint32_t>(index)); }, runSearch);
  if (!done) call.trap("segment change: no segment found, or the one found is not on the ring from the previous one");
  car.flush();
  search.flush();
}

}  // namespace kamata::v1

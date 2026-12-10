// rhi/metal/metal_spacings.h -- the spacing between the planned display times of consecutive pictures, as the Metal swap chain's NoSync present reads it (K13 slice 12; review of PR #626, item 3). No Apple types.
//
// The swap chain waits, between two own-clock pictures, the shortest spacing of the last few (a slot jump after a stall is one long spacing, not one to wait for). The ring must not keep spacings of another
// rate: clear() when the present mode or the display's period changes, and add() clears it by itself when the pictures settle on a rate that differs from the ring's (a ladder step, a live rate change): a spacing
// that is not within 10 % of the one before is only a candidate (kept out of the ring), and the next one within 10 % of the candidate confirms it (a stall is one long spacing and then the old rate again).
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace kamata::rhi::metal {

class Spacings
{
public:
    static constexpr size_t kSize = 16;

    void clear()
    {
        count_ = next_ = 0;
        last_ = candidate_ = 0;
    }
    void add(int64_t ns)
    {
        if (ns <= 0)
            return;
        if (last_ > 0 && !near(ns, last_))
        {
            if (candidate_ > 0 && near(ns, candidate_))
            {
                const int64_t first = candidate_;
                clear(); // two spacings in a row at a new rate: the old ones are another rate's
                push(first);
            }
            else
            {
                candidate_ = ns; // the established rate stays `last_` until it is confirmed; the ring does not see it yet (one short spacing must not lower the wait)
                return;
            }
        }
        candidate_ = 0;
        last_ = ns;
        push(ns);
    }
    bool empty() const { return count_ == 0; }
    // The shortest spacing held; 0 when there is none.
    int64_t shortest() const { return count_ == 0 ? 0 : *std::min_element(ring_.begin(), ring_.begin() + count_); }

private:
    static bool near(int64_t a, int64_t b) { return a * 10 <= b * 11 && b * 10 <= a * 11; }
    void push(int64_t ns)
    {
        ring_[next_] = ns;
        next_ = (next_ + 1) % kSize;
        count_ = std::min(count_ + 1, kSize);
    }

    std::array<int64_t, kSize> ring_{};
    size_t count_ = 0, next_ = 0;
    int64_t last_ = 0;      // the established rate: the newest spacing that was near its predecessor
    int64_t candidate_ = 0; // the newest spacing when it was not near the established rate
};

} // namespace kamata::rhi::metal
